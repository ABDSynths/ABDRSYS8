#pragma once
#include "DiagnosticProbe/DiagnosticSignalProbe.h"
#include "PluginWrapper/AudioPatchMailbox.h"
#include "PluginWrapper/IPluginEngine.h"
#include "PluginWrapper/PluginEngineBase.h"
#include "PluginWrapper/SpscQueue.h"
#include "PluginWrapper/StandaloneSynthCommands.h"
#include "PluginWrapper/StandaloneSynthTelemetry.h"
#include <SynthEngines/Sys8/ABDRSYS8VoiceBlueprint.h>
#include <SynthEngines/Sys8/Sys8FactoryPresets.h>
#include <SynthEngines/Sys8/Sys8Patch.h>
#include <SynthEngines/Sys8/Sys8Registry.gen.h>

#include <array>
#include <atomic>
#include <mutex>
#include <string>
#include <string_view>

namespace abd::abdrsys8::plugin
{
struct ABDRSYS8Snapshot
{
    std::array<float, ABDRSYS8::Registry::kParameterCount> params {};
    int presetIndex { 0 };
    std::array<char, 64> presetName {};
};

class ABDRSYS8PluginEngine final : public abd::plugin::PluginEngineBase
{
public:
    static constexpr std::size_t kParamCount = ABDRSYS8::Registry::kParameterCount;
    ABDRSYS8PluginEngine();
    ~ABDRSYS8PluginEngine() override = default;

    void prepare(double sampleRate, int maxBlockSize) noexcept override;
    void reset() noexcept override;
    [[nodiscard]] const char* getEngineTypeId() const noexcept override { return "sys8_synth"; }
    [[nodiscard]] const char* getEngineDisplayName() const noexcept override { return "ABDRSYS8"; }
    [[nodiscard]] bool supportsDrumMode() const noexcept override { return false; }
    [[nodiscard]] abd::engines::EngineDescriptor getDescriptor() const noexcept override
    { return { "sys8_synth", "ABDRSYS8", false, true, kSys8FactoryPresetCount }; }
    [[nodiscard]] int getFactoryPresetCount() const noexcept override { return kSys8FactoryPresetCount; }
    [[nodiscard]] const char* getFactoryPresetName(int index) const noexcept override;
    [[nodiscard]] int getFactoryPresetCategory(int) const noexcept override { return 0; }
    bool loadFactoryPreset(int index) noexcept override;
    [[nodiscard]] const char* getCurrentPresetName() const noexcept override { return currentPresetName_.data(); }

    bool setParamByKey(std::string_view key, float value) noexcept override;
    bool getParamByKey(std::string_view key, float& outValue) const noexcept override;
    [[nodiscard]] std::string serializeStateJson() const override;
    bool deserializeStateJson(std::string_view jsonText) override;

    void noteOn(int midiNote, float velocity01, float = 0.0f) noexcept override;
    void noteOff(int midiNote) noexcept override;
    void allNotesOff() noexcept override;
    void setSustainPedal(bool down) noexcept override;
    bool renderBlock(float* outL, float* outR, int numSamples) noexcept override;
    void processBlockBypassed(float* outL, float* outR, int numSamples) noexcept;
    [[nodiscard]] std::size_t getParamCount() const noexcept override { return kParamCount; }
    [[nodiscard]] const abd::plugin::ParamDescriptor* getParamDescriptors() const noexcept override { return descriptors_.data(); }
    void setParamByIndex(std::uint32_t i, float plainValue) noexcept override;
    [[nodiscard]] float getParamByIndex(std::uint32_t i) const noexcept override;
    void handleRawMidi(const std::uint8_t* data, std::size_t size) noexcept override;
    [[nodiscard]] std::uint32_t getTailSamples() const noexcept override { return static_cast<std::uint32_t>(sampleRate_ * 0.5); }
    [[nodiscard]] std::string getTelemetryJson() const override;
    std::string handleCustomBridgeCall(std::string_view method, std::string_view argsJson) override;

private:
    mutable std::mutex controlMutex_;
    ABDRSYS8Snapshot controlSnap_ {};
    std::array<char, 64> currentPresetName_ {};
    abd::plugin::AudioPatchMailbox<ABDRSYS8Snapshot> mailbox_ {};
    abd::plugin::SpscQueue<abd::plugin::SynthUiCommand, 256> uiQueue_ {};
    abd::plugin::SpscQueue<abd::plugin::SynthRawMidiChunk, 512> rawMidiQueue_ {};
    std::atomic<float> rpcPitchBend_ { 0.0f };
    std::atomic<float> rpcModWheel_ { 0.0f };
    std::atomic<bool> rpcPitchBendDirty_ { false };
    std::atomic<bool> rpcModWheelDirty_ { false };
    ABDRSYS8VoiceBlueprint audioVoice_ {};
    ABDRSYS8Snapshot audioSnap_ {};
    Sys8ParamIndices indices_ {};
    std::array<int, 128> ccToParamIdx_ {};
    abd::synth::DiagnosticSignalProbe probe_ {};
    abd::plugin::StandaloneSynthTelemetry<128> telemetry_ {};
    std::array<abd::plugin::ParamDescriptor, kParamCount> descriptors_ {};
    double sampleRate_ { 48000.0 };
};
} // namespace abd::abdrsys8::plugin
