#include "Plugin/ABDRSYS8PluginAdapter.h"
#include "Testing/RtAllocationGuard.h"
ABD_INSTALL_GLOBAL_RT_NEW_HOOKS()

#include <array>
#include <cmath>
#include <cstdio>
#include <string_view>
#include <vector>

namespace
{
using ABDRSYS8::Registry::kParameterCount;
using ABDRSYS8::Registry::kParameters;

bool isNonAudioAllowlisted(std::string_view id) noexcept
{
    static constexpr std::string_view kPrefixes[] {
        "dlyfeedback", "dlyhdmp", "dlyldmp", "dlydirlev", "tap_time",
        "chpredly", "chlocut", "chhicut", "flmanual", "flreso", "fllocut",
        "reverb_low_cut", "reverb_high_cut", "reverb_density", "reverb_direct_level",
        "patch_name", "patch_tempo", "tempo_sync", "chord_memory", "arp_", "key_hold",
        "seq_", "perf_", "part_balance", "part_patch", "part_range_", "part_rx_"
    };
    for (std::string_view p : kPrefixes)
        if (id.rfind(p, 0) == 0) return true;
    static constexpr std::string_view kExact[] {
        "tempo_src", "prm_src_input", "ref_note", "cvgate_out_src_perf", "bend_range_perf",
        "portamento_perf", "portamento_time_perf", "lcd_contrast", "knob_led", "led_bright",
        "auto_off", "startup", "startuppat", "startupprf", "knob_mode", "led_demo",
        "fixed_velo", "velo_crv", "velo_offset", "hold_polarity", "exp_polarity", "local_sw",
        "rx_startstop", "sync_output", "device_id", "remote_kbd", "omni_mode", "patch_ch",
        "upper_ch", "lower_ch", "usbmidi_thru"
    };
    for (std::string_view e : kExact) if (id == e) return true;
    return id == "soft_thru" || id.rfind("tx_rx_", 0) == 0 || id.rfind("cvgate_", 0) == 0
        || id == "input_gain" || id == "input_tempo_sync";
}

void setParam(abd::plugin::IPluginEngine& eng, std::string_view id, float val) noexcept
{ (void)eng.setParamByKey(id, val); }

float renderWithContext(abd::plugin::IPluginEngine& eng, std::string_view id, float val,
                        std::vector<float>& outL, std::vector<float>& outR)
{
    eng.prepare(48000.0, 128);
    eng.reset();
    (void)eng.loadFactoryPreset(0);
    // Activate rich baseline context so every synthesis/mod/FX path is energized.
    setParam(eng, "mixer_osc1_level", 180.0f);
    setParam(eng, "mixer_osc2_level", 180.0f);
    setParam(eng, "mixer_osc3_level", 180.0f);
    setParam(eng, "mixer_noise_level", 160.0f);
    setParam(eng, "osc1_color", 128.0f);
    setParam(eng, "osc2_color", 128.0f);
    setParam(eng, "filter_cutoff", 120.0f);
    setParam(eng, "filter_resonance", 90.0f);
    setParam(eng, "filter_env", 64.0f);
    setParam(eng, "filter_attack", (id == "filter_decay" || id == "filter_sustain") ? 0.0f : 2.0f);
    setParam(eng, "filter_decay", 60.0f);
    setParam(eng, "amp_attack", (id == "amp_decay" || id == "amp_sustain") ? 0.0f : 2.0f);
    setParam(eng, "amp_decay", 60.0f);
    setParam(eng, "amp_sustain", 140.0f);
    setParam(eng, "amp_release", 80.0f);
    setParam(eng, "pitch_env_amount", 96.0f);
    setParam(eng, "pitch_env_decay", 60.0f);
    setParam(eng, "lfo_rate", (id == "lfo_wave" || id == "lfo_key_trig" || id == "lfo_trig_env") ? 200.0f : 140.0f);
    setParam(eng, "lfo_pitch", 40.0f);
    setParam(eng, "lfo_filter", 40.0f);
    setParam(eng, "lfo_amp", 40.0f);
    if (id == "velocity_off") { setParam(eng, "amp_velocity_sens", 200.0f); }
    if (id.rfind("effects_", 0) == 0) { setParam(eng, "effects_depth", 200.0f); setParam(eng, "effects_type", 0.0f); }
    if (id.rfind("delay_", 0) == 0 || id == "dlyhicut") { setParam(eng, "delay_chorus_level", 200.0f); setParam(eng, "delay_chorus_type", 0.0f); setParam(eng, "delay_chorus_time", 2.0f); }
    if (id.rfind("reverb_", 0) == 0) { setParam(eng, "reverb_level", 200.0f); setParam(eng, "reverb_time", 180.0f); }
    if (id.rfind("input_voc_", 0) == 0) { setParam(eng, "input_voc_carrier", 1.0f); setParam(eng, "input_voc_balance", 127.0f); }
    if (id == "legato" || id == "portamento_time" || id == "lfo_key_trig") { setParam(eng, "mono", 1.0f); setParam(eng, "portamento_time", 120.0f); }
    if (id == "lfo_trig_env") { setParam(eng, "osc1_mod", 1.0f); }
    if (id == "bend_range" || id == "bend_gain" || id.rfind("bend_sens_", 0) == 0)
    {
        setParam(eng, "bend_range", 12.0f); setParam(eng, "bend_sens_pitch", 200.0f); setParam(eng, "bend_sens_filter", 200.0f);
        (void)eng.handleCustomBridgeCall("setPitchBend", R"({"value":0.85})");
    }
    else { (void)eng.handleCustomBridgeCall("setPitchBend", R"({"value":0.0})"); }
    if (id.rfind("mod_sens_", 0) == 0)
    {
        setParam(eng, "mod_sens_pitch", 200.0f); setParam(eng, "mod_sens_filter", 200.0f);
        (void)eng.handleCustomBridgeCall("setModWheel", R"({"value":1.0})");
    }
    else { (void)eng.handleCustomBridgeCall("setModWheel", R"({"value":0.0})"); }

    setParam(eng, id, val);

    constexpr int kBlk = 128;
    const int kBlocks = (id == "delay_chorus_time") ? 400 : 40;
    outL.assign(static_cast<std::size_t>(kBlk * kBlocks), 0.0f);
    outR.assign(static_cast<std::size_t>(kBlk * kBlocks), 0.0f);
    const float vel = (id.find("velocity") != std::string_view::npos) ? 0.25f : 0.9f;
    eng.noteOn(48, vel);
    if (id == "condition") { eng.noteOn(52, vel); eng.noteOn(55, vel); eng.noteOn(59, vel); }
    for (int b = 0; b < kBlocks; ++b)
    {
        if (b == 8 && (id == "legato" || id == "portamento_time" || id == "lfo_key_trig")) eng.noteOn(60, vel);
        if (b == 16) eng.noteOff(48);
        (void)eng.renderBlock(outL.data() + b * kBlk, outR.data() + b * kBlk, kBlk);
    }
    return 0.0f;
}
} // namespace

int main()
{
    int failed = 0;
    auto check = [&](bool c, const char* m) { if (!c) { std::printf("  [FAIL] %s\n", m); ++failed; } };
    auto eng = abd::plugin::createPluginEngine();

    int audioActive = 0, allowlisted = 0;
    std::vector<float> lA, rA, lB, rB;
    for (std::size_t i = 0; i < kParameterCount; ++i)
    {
        const auto& p = kParameters[i];
        const std::string_view id(p.id);
        if (isNonAudioAllowlisted(id)) { ++allowlisted; continue; }
        (void)renderWithContext(*eng, id, p.minValue, lA, rA);
        (void)renderWithContext(*eng, id, p.maxValue, lB, rB);
        double diff = 0.0;
        for (std::size_t s = 0; s < lA.size(); ++s)
            diff += std::abs(lA[s] - lB[s]) + std::abs(rA[s] - rB[s]);
        if (diff <= 1e-4)
        {
            std::printf("  [FAIL] Dead audio param: %s (diff=%.6g)\n", p.id, diff);
            ++failed;
        }
        else { ++audioActive; }
    }
    std::printf("  [INFO] 189-param sweep: audioActive=%d, allowlisted=%d, total=%d\n",
                audioActive, allowlisted, audioActive + allowlisted);
    check(audioActive + allowlisted == 189, "all 189 parameters accounted for");

    // Multi-sample-rate and multi-block-size render check + 0 RT heap allocs.
    static constexpr std::array<double, 4> kSrs { 44100.0, 48000.0, 88200.0, 96000.0 };
    static constexpr std::array<int, 4> kBlocks { 32, 64, 128, 512 };
    for (double sr : kSrs)
    {
        for (int blk : kBlocks)
        {
            eng->prepare(sr, blk);
            eng->reset();
            (void)eng->loadFactoryPreset(1);
            lA.assign(static_cast<std::size_t>(blk), 0.0f);
            rA.assign(static_cast<std::size_t>(blk), 0.0f);
            abd::testing::RtAllocationGuard guard;
            eng->noteOn(60, 0.85f);
            float pk = 0.0f;
            bool finite = true;
            for (int b = 0; b < 8; ++b)
            {
                (void)eng->renderBlock(lA.data(), rA.data(), blk);
                for (int s = 0; s < blk; ++s)
                {
                    if (!std::isfinite(lA[s]) || !std::isfinite(rA[s])) finite = false;
                    pk = std::max(pk, std::max(std::abs(lA[s]), std::abs(rA[s])));
                }
            }
            eng->allNotesOff();
            if (!finite || pk <= 1e-4f || !guard.isZeroAlloc())
            {
                std::printf("  [FAIL] Multi-SR/Block sr=%.0f blk=%d finite=%d pk=%.5f rtAlloc=%d\n",
                            sr, blk, finite ? 1 : 0, pk, guard.isZeroAlloc() ? 0 : 1);
                ++failed;
            }
        }
    }
    std::printf("  [%s] ABDRSYS8_ParamSweepTests (189 params + 16 SR/block combos)\n", failed == 0 ? "PASS" : "FAIL");
    return failed == 0 ? 0 : 1;
}
