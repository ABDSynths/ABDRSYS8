#include "ABDRSYS8PluginAdapter.h"
#include "PluginWrapper/PluginBridgeJson.h"
#include "PluginWrapper/StandaloneSynthRpc.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

namespace abd::abdrsys8::plugin
{
namespace
{
struct InitPreset
{
    const char* name;
    float osc1Lvl, osc2Lvl, osc1Color, cutoff, res, level, atk, dec, sus, rel;
};

constexpr std::array<InitPreset, 8> kPresets {{
    { "Init SYS-8",      200.0f,  90.0f,  64.0f, 180.0f,  40.0f, 210.0f,  8.0f,  90.0f, 180.0f,  70.0f },
    { "Super Saw Pad",   220.0f, 150.0f, 128.0f, 135.0f,  55.0f, 200.0f, 75.0f, 140.0f, 205.0f, 130.0f },
    { "Bright ACB Lead", 230.0f, 110.0f,  96.0f, 220.0f,  70.0f, 220.0f,  4.0f,  65.0f, 195.0f,  55.0f },
    { "Sub Punch Bass",  225.0f, 160.0f,  40.0f,  95.0f,  85.0f, 225.0f,  2.0f,  80.0f, 120.0f,  45.0f },
    { "Reso Pluck",      210.0f, 100.0f, 150.0f, 150.0f, 115.0f, 210.0f,  2.0f,  55.0f,  90.0f,  60.0f },
    { "Hollow Square",   180.0f, 140.0f, 175.0f, 165.0f,  45.0f, 205.0f, 15.0f, 110.0f, 175.0f,  85.0f },
    { "Ambient Wash",    195.0f, 130.0f, 110.0f, 115.0f,  60.0f, 195.0f, 90.0f, 160.0f, 210.0f, 140.0f },
    { "Deep Poly Brass", 215.0f, 135.0f,  80.0f, 175.0f,  50.0f, 215.0f, 24.0f, 100.0f, 185.0f,  75.0f },
}};

int findParamIndex(std::string_view key) noexcept
{
    const auto* p = ABDRSYS8::Registry::findParameterById(key);
    if (p != nullptr) return static_cast<int>(p->index);
    return ABDRSYS8::Registry::resolveAliasIndex(key);
}

void setIfValid(ABDRSYS8Snapshot& snap, int idx, float val) noexcept
{
    if (idx >= 0 && static_cast<std::size_t>(idx) < snap.params.size())
    {
        const auto& spec = ABDRSYS8::Registry::kParameters[static_cast<std::size_t>(idx)];
        snap.params[static_cast<std::size_t>(idx)] = std::clamp(val, spec.minValue, spec.maxValue);
    }
}

float getOr(const ABDRSYS8Snapshot& snap, int idx, float fallback) noexcept
{
    if (idx >= 0 && static_cast<std::size_t>(idx) < snap.params.size())
        return snap.params[static_cast<std::size_t>(idx)];
    return fallback;
}
} // namespace

ABDRSYS8PluginEngine::ABDRSYS8PluginEngine()
{
    for (std::size_t i = 0; i < kParamCount; ++i)
    {
        const auto& s = ABDRSYS8::Registry::kParameters[i];
        descriptors_[i] = { s.index, s.id, s.name, s.group, s.minValue, s.maxValue, s.defaultValue, abd::plugin::kParamAutomatable };
        controlSnap_.params[i] = s.defaultValue;
    }
    initCachedIndices();
    (void)loadFactoryPreset(0);
    audioSnap_ = controlSnap_;
    prepare(48000.0, 512);
}

void ABDRSYS8PluginEngine::initCachedIndices() noexcept
{
    idxOsc1Color_    = findParamIndex("osc1_color");
    idxOsc1Level_    = findParamIndex("mixer_osc1_level");
    idxOsc2Level_    = findParamIndex("mixer_osc2_level");
    idxFilterCutoff_ = findParamIndex("filter_cutoff");
    idxFilterRes_    = findParamIndex("filter_resonance");
    idxAmpLevel_     = findParamIndex("amp_level");
    idxAmpAttack_    = findParamIndex("amp_attack");
    idxAmpDecay_     = findParamIndex("amp_decay");
    idxAmpSustain_   = findParamIndex("amp_sustain");
    idxAmpRelease_   = findParamIndex("amp_release");
    idxPartPan_      = findParamIndex("part_pan");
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
    return (index >= 0 && index < 8) ? kPresets[static_cast<std::size_t>(index)].name : kPresets[0].name;
}

bool ABDRSYS8PluginEngine::loadFactoryPreset(int index) noexcept
{
    if (index < 0 || index >= 8) return false;
    const auto& p = kPresets[static_cast<std::size_t>(index)];
    std::lock_guard<std::mutex> lk(controlMutex_);
    controlSnap_.presetIndex = index;
    setIfValid(controlSnap_, idxOsc1Level_, p.osc1Lvl);
    setIfValid(controlSnap_, idxOsc2Level_, p.osc2Lvl);
    setIfValid(controlSnap_, idxOsc1Color_, p.osc1Color);
    setIfValid(controlSnap_, idxFilterCutoff_, p.cutoff);
    setIfValid(controlSnap_, idxFilterRes_, p.res);
    setIfValid(controlSnap_, idxAmpLevel_, p.level);
    setIfValid(controlSnap_, idxAmpAttack_, p.atk);
    setIfValid(controlSnap_, idxAmpDecay_, p.dec);
    setIfValid(controlSnap_, idxAmpSustain_, p.sus);
    setIfValid(controlSnap_, idxAmpRelease_, p.rel);
    setIfValid(controlSnap_, idxPartPan_, 5.0f);
    abd::plugin::copyFixedSynthName(controlSnap_.presetName.data(), controlSnap_.presetName.size(), p.name);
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
{ return abd::plugin::deserializeEngineStateJson(*this, jsonText); }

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

Sys8VoiceParams ABDRSYS8PluginEngine::buildVoiceParams(const ABDRSYS8Snapshot& snap) const noexcept
{
    constexpr float kInv255 = 1.0f / 255.0f;
    const float cutNorm = std::clamp(getOr(snap, idxFilterCutoff_, 180.0f) * kInv255, 0.0f, 1.0f);
    Sys8VoiceParams vp {};
    vp.ampGain     = std::clamp(getOr(snap, idxAmpLevel_, 210.0f) * kInv255 * 1.15f, 0.0f, 1.2f);
    vp.cutoffHz    = 40.0f * std::pow(450.0f, cutNorm);
    vp.resonance01 = std::clamp(getOr(snap, idxFilterRes_, 40.0f) * kInv255 * 0.9f, 0.0f, 0.9f);
    vp.osc1Mix     = std::clamp(getOr(snap, idxOsc1Level_, 200.0f) * kInv255, 0.0f, 1.0f);
    vp.osc2Mix     = std::clamp(getOr(snap, idxOsc2Level_, 90.0f) * kInv255, 0.0f, 1.0f);
    vp.oscColor    = std::clamp(getOr(snap, idxOsc1Color_, 64.0f) * kInv255, 0.0f, 1.0f);
    const float atk01 = std::clamp(getOr(snap, idxAmpAttack_, 8.0f) * kInv255, 0.0f, 1.0f);
    const float dec01 = std::clamp(getOr(snap, idxAmpDecay_, 90.0f) * kInv255, 0.0f, 1.0f);
    const float rel01 = std::clamp(getOr(snap, idxAmpRelease_, 70.0f) * kInv255, 0.0f, 1.0f);
    vp.attackMs    = 1.0f + atk01 * atk01 * 1999.0f;
    vp.decayMs     = 10.0f + dec01 * dec01 * 3990.0f;
    vp.sustain01   = std::clamp(getOr(snap, idxAmpSustain_, 180.0f) * kInv255, 0.0f, 1.0f);
    vp.releaseMs   = 10.0f + rel01 * rel01 * 5990.0f;
    vp.pan01       = std::clamp(getOr(snap, idxPartPan_, 5.0f) * 0.1f, 0.0f, 1.0f);
    return vp;
}

bool ABDRSYS8PluginEngine::renderBlock(float* outL, float* outR, int numSamples) noexcept
{
    if (!outL || !outR || numSamples <= 0) return false;
    (void)mailbox_.tryConsumeForAudio(audioSnap_);
    abd::plugin::SynthUiCommand cmd {};
    while (uiQueue_.pop(cmd))
    {
        if (cmd.type == abd::plugin::SynthUiCommand::Type::NoteOn) audioVoice_.noteOn(cmd.a, cmd.b);
        else if (cmd.type == abd::plugin::SynthUiCommand::Type::NoteOff) audioVoice_.noteOff(cmd.a);
        else if (cmd.type == abd::plugin::SynthUiCommand::Type::AllNotesOff) audioVoice_.allNotesOff();
    }
    abd::plugin::SynthRawMidiChunk chunk {};
    while (rawMidiQueue_.pop(chunk))
    {
        const std::uint8_t st = chunk.bytes[0] & 0xF0u;
        if (st == 0x90u && chunk.size >= 3u) audioVoice_.noteOn(chunk.bytes[1] & 0x7Fu, (chunk.bytes[2] & 0x7Fu) / 127.0f);
        else if (st == 0x80u && chunk.size >= 2u) audioVoice_.noteOff(chunk.bytes[1] & 0x7Fu);
    }
    const bool active = audioVoice_.render(outL, outR, numSamples, buildVoiceParams(audioSnap_));
    return telemetry_.processOutputAndCapture(outL, outR, numSamples, probe_, audioVoice_.activeCount(), active);
}

void ABDRSYS8PluginEngine::processBlockBypassed(float* outL, float* outR, int numSamples) noexcept
{ audioVoice_.allNotesOff(); telemetry_.clearOnBypass(outL, outR ? outR : outL, numSamples); }

std::string ABDRSYS8PluginEngine::getTelemetryJson() const
{ return telemetry_.buildTelemetryJson(true, 0u, getCurrentPresetName()); }

std::string ABDRSYS8PluginEngine::handleCustomBridgeCall(std::string_view method, std::string_view argsJson)
{
    abd::plugin::CanonicalSynthRpcHooks hooks {};
    hooks.isBankMounted = []() { return true; };
    hooks.mountedWaveCount = []() { return 0u; };
    return abd::plugin::handleCanonicalSynthRpc(*this, probe_, hooks, method, argsJson);
}
} // namespace abd::abdrsys8::plugin

namespace abd::plugin
{
const PluginDescriptor& getPluginDescriptor()
{
    static const PluginDescriptor kDesc {
        "com.abdsynths.abdrsys8", "ABDRSYS8", "ABD Synths", "https://github.com/ajabadia/ABDRSYS8",
        "0.1.0", "Roland SYSTEM-8 PLUG-OUT ACB Synthesizer", 0x41424453u, 1024, 768, true, true, 0u
    };
    return kDesc;
}
std::unique_ptr<IPluginEngine> createPluginEngine() { return std::make_unique<abd::abdrsys8::plugin::ABDRSYS8PluginEngine>(); }
} // namespace abd::plugin
