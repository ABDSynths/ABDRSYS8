#include "ABDRSYS8PluginAdapter.h"
#include <SynthEngines/Sys8/Sys8SysExCodec.h>
#include "DspCore/DspCore.h"
#include "PluginWrapper/PluginBridgeJson.h"
#include "PluginWrapper/StandaloneSynthRpc.h"
#include "SynthCore/MiniJsonParser.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

namespace abd::abdrsys8::plugin
{
namespace
{
int findParamIndex(std::string_view key) noexcept
{
    const auto* p = ABDRSYS8::Registry::findParameterById(key);
    if (p != nullptr) return static_cast<int>(p->index);
    return ABDRSYS8::Registry::resolveAliasIndex(key);
}
} // namespace

ABDRSYS8PluginEngine::ABDRSYS8PluginEngine()
{
    ccToParamIdx_.fill(-1);
    for (std::size_t i = 0; i < kParamCount; ++i)
    {
        const auto& s = ABDRSYS8::Registry::kParameters[i];
        descriptors_[i] = { s.index, s.id, s.name, s.group, s.minValue, s.maxValue, s.defaultValue, abd::plugin::kParamAutomatable };
        controlSnap_.params[i] = s.defaultValue;
        if (s.cc >= 0 && s.cc < 128 && s.cc != 1 && s.cc != 64 && s.cc != 120 && s.cc != 121 && s.cc != 123)
            ccToParamIdx_[static_cast<std::size_t>(s.cc)] = static_cast<int>(i);
    }
    indices_ = resolveSys8Indices();
    (void)loadFactoryPreset(0);
    audioSnap_ = controlSnap_;
    prepare(48000.0, 512);
}

void ABDRSYS8PluginEngine::prepare(double sr, int) noexcept
{
    std::lock_guard<std::mutex> lk(controlMutex_);
    sampleRate_ = (sr > 1000.0) ? sr : 48000.0;
    audioVoice_.prepare(sampleRate_);
    probe_.prepare(sampleRate_);
    telemetry_.reset();
}

void ABDRSYS8PluginEngine::reset() noexcept
{
    std::lock_guard<std::mutex> lk(controlMutex_);
    audioVoice_.reset();
    probe_.reset();
    telemetry_.reset();
}

const char* ABDRSYS8PluginEngine::getFactoryPresetName(int index) const noexcept
{
    return (index >= 0 && index < kSys8FactoryPresetCount)
        ? kSys8Presets[static_cast<std::size_t>(index)].name : kSys8Presets[0].name;
}

bool ABDRSYS8PluginEngine::loadFactoryPreset(int index) noexcept
{
    if (index < 0 || index >= kSys8FactoryPresetCount) return false;
    std::lock_guard<std::mutex> lk(controlMutex_);
    controlSnap_.presetIndex = index;
    applySys8FactoryPreset(controlSnap_.params, index, indices_);
    abd::plugin::copyFixedSynthName(controlSnap_.presetName.data(), controlSnap_.presetName.size(),
                                    kSys8Presets[static_cast<std::size_t>(index)].name);
    currentPresetName_ = controlSnap_.presetName;
    mailbox_.publishFromControl(controlSnap_);
    return true;
}

bool ABDRSYS8PluginEngine::setParamByKey(std::string_view key, float value) noexcept
{
    if (!std::isfinite(value)) return false;
    const int idx = findParamIndex(key);
    if (idx < 0) return false;
    const auto& d = descriptors_[static_cast<std::size_t>(idx)];
    std::lock_guard<std::mutex> lk(controlMutex_);
    controlSnap_.params[static_cast<std::size_t>(idx)] = std::clamp(value, d.minValue, d.maxValue);
    mailbox_.publishFromControl(controlSnap_);
    return true;
}

bool ABDRSYS8PluginEngine::getParamByKey(std::string_view key, float& outValue) const noexcept
{
    const int idx = findParamIndex(key);
    if (idx < 0) return false;
    std::lock_guard<std::mutex> lk(controlMutex_);
    outValue = controlSnap_.params[static_cast<std::size_t>(idx)];
    return true;
}

std::string ABDRSYS8PluginEngine::serializeStateJson() const
{ return abd::plugin::serializeEngineStateJson(*this); }

bool ABDRSYS8PluginEngine::deserializeStateJson(std::string_view jsonText)
{
    if (!abd::plugin::deserializeEngineStateJson(*this, jsonText)) return false;
    abd::synth::json::JsonValue root;
    if (abd::synth::json::parseJson(jsonText, root) && root.isObject())
    {
        if (const auto* pn = root.find("presetName"); pn && pn->isString() && !pn->strVal.empty())
        {
            std::lock_guard<std::mutex> lk(controlMutex_);
            abd::plugin::copyFixedSynthName(controlSnap_.presetName.data(), controlSnap_.presetName.size(), pn->strVal.c_str());
            currentPresetName_ = controlSnap_.presetName;
        }
    }
    return true;
}

void ABDRSYS8PluginEngine::setParamByIndex(std::uint32_t i, float v) noexcept
{ if (i < kParamCount) (void)setParamByKey(ABDRSYS8::Registry::kParameters[i].id, v); }

float ABDRSYS8PluginEngine::getParamByIndex(std::uint32_t i) const noexcept
{ float v = 0.0f; return (i < kParamCount && getParamByKey(ABDRSYS8::Registry::kParameters[i].id, v)) ? v : 0.0f; }

void ABDRSYS8PluginEngine::noteOn(int n, float v, float) noexcept
{ (void)uiQueue_.push({ abd::plugin::SynthUiCommand::Type::NoteOn, std::clamp(n, 0, 127), std::clamp(v, 0.0f, 1.0f), 0.0f }); }

void ABDRSYS8PluginEngine::noteOff(int n) noexcept
{ (void)uiQueue_.push({ abd::plugin::SynthUiCommand::Type::NoteOff, std::clamp(n, 0, 127), 0.0f, 0.0f }); }

void ABDRSYS8PluginEngine::allNotesOff() noexcept
{ (void)uiQueue_.push({ abd::plugin::SynthUiCommand::Type::AllNotesOff, 0, 0.0f, 0.0f }); }

void ABDRSYS8PluginEngine::setSustainPedal(bool down) noexcept
{ (void)uiQueue_.push({ abd::plugin::SynthUiCommand::Type::Sustain, down ? 1 : 0, 0.0f, 0.0f }); }

void ABDRSYS8PluginEngine::handleRawMidi(const std::uint8_t* data, std::size_t size) noexcept
{
    if (!data || size == 0u) return;
    abd::plugin::SynthRawMidiChunk c {};
    c.size = static_cast<std::uint16_t>(std::min(size, sizeof(c.bytes)));
    std::memcpy(c.bytes, data, c.size);
    (void)rawMidiQueue_.push(c);
}

bool ABDRSYS8PluginEngine::renderBlock(float* outL, float* outR, int numSamples) noexcept
{
    if (!outL || !outR || numSamples <= 0) return false;
    const abd::dsp::ScopedNoDenormals noDenormals;
    (void)mailbox_.tryConsumeForAudio(audioSnap_);
    if (rpcPitchBendDirty_.exchange(false, std::memory_order_acquire))
        audioVoice_.setPitchBendNormalized(rpcPitchBend_.load(std::memory_order_relaxed));
    if (rpcModWheelDirty_.exchange(false, std::memory_order_acquire))
        audioVoice_.setModWheel(rpcModWheel_.load(std::memory_order_relaxed));

    abd::plugin::SynthUiCommand cmd {};
    while (uiQueue_.pop(cmd))
    {
        const Sys8Patch patchNow = decodeSys8Patch(audioSnap_.params, indices_);
        if (cmd.type == abd::plugin::SynthUiCommand::Type::NoteOn) audioVoice_.noteOn(cmd.a, cmd.b, patchNow);
        else if (cmd.type == abd::plugin::SynthUiCommand::Type::NoteOff) audioVoice_.noteOff(cmd.a);
        else if (cmd.type == abd::plugin::SynthUiCommand::Type::AllNotesOff) audioVoice_.allNotesOff();
        else if (cmd.type == abd::plugin::SynthUiCommand::Type::Sustain) audioVoice_.setSustainPedal(cmd.a != 0);
    }
    abd::plugin::SynthRawMidiChunk chunk {};
    while (rawMidiQueue_.pop(chunk))
    {
        const std::uint8_t st = chunk.bytes[0] & 0xF0u;
        if (st == 0x90u && chunk.size >= 3u)
        {
            const Sys8Patch patchNow = decodeSys8Patch(audioSnap_.params, indices_);
            if (chunk.bytes[2] == 0u) audioVoice_.noteOff(chunk.bytes[1] & 0x7Fu);
            else audioVoice_.noteOn(chunk.bytes[1] & 0x7Fu, (chunk.bytes[2] & 0x7Fu) / 127.0f, patchNow);
        }
        else if (st == 0x80u && chunk.size >= 2u) audioVoice_.noteOff(chunk.bytes[1] & 0x7Fu);
        else if (st == 0xE0u && chunk.size >= 3u)
        {
            const int pb14 = (chunk.bytes[1] & 0x7Fu) | ((chunk.bytes[2] & 0x7Fu) << 7);
            audioVoice_.setPitchBendNormalized((pb14 - 8192) / 8192.0f);
        }
        else if (st == 0xB0u && chunk.size >= 3u)
        {
            const std::uint8_t cc = chunk.bytes[1] & 0x7Fu, val = chunk.bytes[2] & 0x7Fu;
            if (cc == 1u) audioVoice_.setModWheel(val / 127.0f);
            else if (cc == 64u) audioVoice_.setSustainPedal(val >= 64u);
            else if (cc == 120u || cc == 123u) audioVoice_.allNotesOff();
            else if (cc == 121u)
            {
                audioVoice_.setPitchBendNormalized(0.0f);
                audioVoice_.setModWheel(0.0f);
                audioVoice_.setSustainPedal(false);
            }
            else if (const int pIdx = ccToParamIdx_[cc]; pIdx >= 0)
            {
                const auto& spec = ABDRSYS8::Registry::kParameters[static_cast<std::size_t>(pIdx)];
                float mapped = spec.defaultValue;
                if (cc == 103u || cc == 104u) // [M] §3.3 & §4.2.1 (f6): 0..7->1, 8..23->2 (Ley A), 24..39->3 (Ley B), 40..127->4 (Ley C)
                    mapped = (val <= 7u) ? 1.0f : ((val <= 23u) ? 2.0f : ((val <= 39u) ? 3.0f : 4.0f));
                else if (spec.isDiscrete)
                    mapped = spec.minValue + std::round((val / 127.0f) * (spec.maxValue - spec.minValue));
                else if (spec.valueType == 4u && val == 64u)
                    mapped = 0.0f;
                else
                    mapped = spec.minValue + (val / 127.0f) * (spec.maxValue - spec.minValue);
                audioSnap_.params[static_cast<std::size_t>(pIdx)] = std::clamp(mapped, spec.minValue, spec.maxValue);
            }
        }
        else if (st == 0xC0u && chunk.size >= 2u)
        {
            const int prog = static_cast<int>(chunk.bytes[1] & 0x7Fu);
            if (prog < kSys8FactoryPresetCount) applySys8FactoryPreset(audioSnap_.params, prog, indices_);
        }
        else if (chunk.bytes[0] == 0xF0u && chunk.size >= 14u)
        {
            (void)sysex::applyDt1FrameToParams(chunk.bytes, chunk.size, audioSnap_.params);
        }
    }
    const Sys8Patch patch = decodeSys8Patch(audioSnap_.params, indices_);
    const bool active = audioVoice_.render(outL, outR, numSamples, patch);
    return telemetry_.processOutputAndCapture(outL, outR, numSamples, probe_, audioVoice_.activeCount(), active);
}

void ABDRSYS8PluginEngine::processBlockBypassed(float* outL, float* outR, int numSamples) noexcept
{
    if (!outL || numSamples <= 0) return;
    const abd::dsp::ScopedNoDenormals noDenormals;
    float* right = outR ? outR : outL;
    audioVoice_.allNotesOff();
    const Sys8Patch patch = decodeSys8Patch(audioSnap_.params, indices_);
    audioVoice_.renderBypassed(outL, right, numSamples, patch);
}

std::string ABDRSYS8PluginEngine::getTelemetryJson() const
{ return telemetry_.buildTelemetryJson(true, 0u, getCurrentPresetName()); }

std::string ABDRSYS8PluginEngine::handleCustomBridgeCall(std::string_view method, std::string_view argsJson)
{
    abd::plugin::CanonicalSynthRpcHooks hooks {};
    hooks.isBankMounted = []() { return true; };
    hooks.mountedWaveCount = []() { return 0u; };
    hooks.setPitchBend = [this](float norm) {
        rpcPitchBend_.store(std::clamp(norm, -1.0f, 1.0f), std::memory_order_relaxed);
        rpcPitchBendDirty_.store(true, std::memory_order_release);
    };
    hooks.setModWheel = [this](float mod01) {
        rpcModWheel_.store(std::clamp(mod01, 0.0f, 1.0f), std::memory_order_relaxed);
        rpcModWheelDirty_.store(true, std::memory_order_release);
    };
    hooks.customMethod = [this](std::string_view m, const choc::value::Value& a, bool ok, std::string_view) -> std::string {
        if (m != "applySysexDump" || !ok || !a.isObject() || !a["bytes"].isArray()) return {};
        const auto& arr = a["bytes"];
        std::vector<std::uint8_t> raw;
        raw.reserve(arr.size());
        for (std::uint32_t i = 0; i < arr.size(); ++i) raw.push_back(static_cast<std::uint8_t>(arr[i].getWithDefault<int>(0) & 0xFF));
        int applied = 0;
        char nameBuf[17] {};
        {
            std::lock_guard<std::mutex> lk(controlMutex_);
            for (std::size_t i = 0; i < raw.size(); ++i)
            {
                if (raw[i] != 0xF0u) continue;
                std::size_t j = i + 1u;
                while (j < raw.size() && raw[j] != 0xF7u) ++j;
                if (j < raw.size())
                {
                    applied += sysex::applyDt1FrameToParams(raw.data() + i, j - i + 1u, controlSnap_.params, nameBuf);
                    i = j;
                }
            }
            if (nameBuf[0] != '\0')
            {
                abd::plugin::copyFixedSynthName(controlSnap_.presetName.data(), controlSnap_.presetName.size(), nameBuf);
                currentPresetName_ = controlSnap_.presetName;
            }
            mailbox_.publishFromControl(controlSnap_);
        }
        return applied > 0 ? serializeStateJson() : "{\"ok\":false}";
    };
    return abd::plugin::handleCanonicalSynthRpc(*this, probe_, hooks, method, argsJson);
}
} // namespace abd::abdrsys8::plugin

namespace abd::plugin
{
const PluginDescriptor& getPluginDescriptor()
{
    static const PluginDescriptor kDesc {
        "com.abdsynths.abdrsys8", "ABDRSYS8", "ABD Synths", "https://github.com/ABDSynths/ABDRSYS8",
        "0.1.0", "Roland SYSTEM-8 PLUG-OUT ACB Synthesizer", 0x41424453u, 1024, 768, true, true, 0u
    };
    return kDesc;
}
std::unique_ptr<IPluginEngine> createPluginEngine() { return std::make_unique<abd::abdrsys8::plugin::ABDRSYS8PluginEngine>(); }
} // namespace abd::plugin
