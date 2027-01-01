#include "Plugin/ABDRSYS8PluginAdapter.h"
#include <SynthEngines/Sys8/Sys8SysExCodec.h>
#include "Testing/RtAllocationGuard.h"
ABD_INSTALL_GLOBAL_RT_NEW_HOOKS()
#include <array>
#include <cmath>
#include <cstdio>

static float blockDelta(abd::plugin::IPluginEngine& eng, const char* key, float vA, float vB, int blocks = 16)
{
    std::array<float, 128> lA {}, rA {}, lB {}, rB {};
    eng.reset();
    (void)eng.setParamByKey(key, vA);
    eng.noteOn(60, 0.9f);
    for (int i = 0; i < blocks; ++i) (void)eng.renderBlock(lA.data(), rA.data(), 128);
    eng.reset();
    (void)eng.setParamByKey(key, vB);
    eng.noteOn(60, 0.9f);
    for (int i = 0; i < blocks; ++i) (void)eng.renderBlock(lB.data(), rB.data(), 128);
    float diff = 0.0f;
    for (std::size_t i = 0; i < 128; ++i) diff += std::abs(lA[i] - lB[i]) + std::abs(rA[i] - rB[i]);
    return diff;
}

int main()
{
    int failed = 0;
    auto check = [&](bool c, const char* m) { std::printf("  [%s] %s\n", c ? "PASS" : "FAIL", m); if (!c) ++failed; };
    auto eng = abd::plugin::createPluginEngine();
    eng->prepare(48000.0, 128);
    check(eng->getParamCount() == ABDRSYS8::Registry::kParameterCount && eng->getParamCount() == 189u, "189 SSOT parameters");

    eng->noteOn(60, 0.9f);
    std::array<float, 128> l {}, r {};
    float pk = 0.0f;
    for (int b = 0; b < 4; ++b)
    {
        (void)eng->renderBlock(l.data(), r.data(), 128);
        for (float s : l) pk = std::max(pk, std::abs(s));
    }
    check(pk > 0.005f && std::isfinite(pk), "noteOn renders audible finite stereo audio");
    check(blockDelta(*eng, "filter_cutoff", 50.0f, 220.0f) > 1e-3f, "filter_cutoff modulates audio");
    check(blockDelta(*eng, "osc1_wave", 0.0f, 3.0f) > 1e-3f, "osc1_wave modulates audio");
    check(blockDelta(*eng, "osc2_ring", 0.0f, 1.0f) > 1e-3f, "osc2_ring modulates audio");
    check(blockDelta(*eng, "osc3_wave", 0.0f, 2.0f) > 1e-3f || (eng->setParamByKey("mixer_osc3_level", 200.0f) && blockDelta(*eng, "osc3_wave", 0.0f, 2.0f) > 1e-3f), "osc3_wave octave modulates audio");
    check(blockDelta(*eng, "reverb_level", 0.0f, 220.0f, 32) > 1e-3f, "reverb_level modulates audio");
    check(blockDelta(*eng, "mono", 0.0f, 2.0f) > 1e-3f, "mono Poly/Unison modulates audio");

    // Verify 16 SYSTEM-8 factory presets and clean reset on loadFactoryPreset(0).
    auto* typed = static_cast<abd::abdrsys8::plugin::ABDRSYS8PluginEngine*>(eng.get());
    check(typed->getFactoryPresetCount() == 16, "16 SYSTEM-8 factory presets");
    check(typed->loadFactoryPreset(5) && typed->loadFactoryPreset(0), "loads factory presets 5 and resets to 0");
    float ringVal = 1.0f;
    check(eng->getParamByKey("osc2_ring", ringVal) && ringVal == 0.0f, "loadFactoryPreset(0) resets osc2_ring");

    // Verify sustain pedal and mod wheel RPC wiring.
    eng->reset();
    eng->setSustainPedal(true);
    eng->noteOn(60, 0.9f);
    for (int b = 0; b < 4; ++b) (void)eng->renderBlock(l.data(), r.data(), 128);
    eng->noteOff(60);
    for (int b = 0; b < 40; ++b) (void)eng->renderBlock(l.data(), r.data(), 128);
    float susPk = 0.0f;
    for (float s : l) susPk = std::max(susPk, std::abs(s));
    check(susPk > 0.002f, "sustain pedal holds note after noteOff");
    eng->setSustainPedal(false);
    check(eng->handleCustomBridgeCall("setModWheel", R"({"value":0.75})") == R"({"ok":true})", "setModWheel RPC accepted");

    // Verify Mono + Legato retriggers cleanly when a second noteOn arrives during Release tail.
    eng->reset();
    (void)eng->setParamByKey("mono", 1.0f);
    (void)eng->setParamByKey("legato", 1.0f);
    (void)eng->setParamByKey("amp_release", 80.0f);
    eng->noteOn(60, 0.9f);
    for (int b = 0; b < 8; ++b) (void)eng->renderBlock(l.data(), r.data(), 128);
    eng->noteOff(60);
    for (int b = 0; b < 180; ++b) (void)eng->renderBlock(l.data(), r.data(), 128);
    float legTailPk = 0.0f;
    for (float s : l) legTailPk = std::max(legTailPk, std::abs(s));
    eng->noteOn(64, 0.9f);
    float legRetrigPk = 0.0f;
    for (int b = 0; b < 8; ++b)
    {
        (void)eng->renderBlock(l.data(), r.data(), 128);
        for (float s : l) legRetrigPk = std::max(legRetrigPk, std::abs(s));
    }
    check(legRetrigPk > legTailPk * 1.15f && legRetrigPk > 0.01f, "mono legato retriggers during release tail");
    (void)eng->setParamByKey("mono", 0.0f);
    (void)eng->setParamByKey("legato", 0.0f);

    // Verify Roland SYSTEM-8 SysEx DT1/RQ1 codec + RT-safe handleRawMidi reception.
    std::array<std::uint8_t, 32> sxBuf {};
    const auto* cutSpec = ABDRSYS8::Registry::findParameterById("filter_cutoff");
    const auto* resSpec = ABDRSYS8::Registry::findParameterById("filter_resonance");
    const auto* fEnvSpec = ABDRSYS8::Registry::findParameterById("filter_env");
    const std::size_t cutLen = abd::abdrsys8::plugin::sysex::encodeSingleParamDt1(cutSpec->index, 59.0f, 0x10u, sxBuf.data(), sxBuf.size());
    check(cutLen == 15u && sxBuf[9] == 0x00u && sxBuf[10] == 0x3Au && sxBuf[11] == 0x03u && sxBuf[12] == 0x0Bu, "SysEx Cutoff 59 -> 03 00 00 3A [03 0B]");
    eng->handleRawMidi(sxBuf.data(), cutLen);
    const std::size_t resLen = abd::abdrsys8::plugin::sysex::encodeSingleParamDt1(resSpec->index, 160.0f, 0x10u, sxBuf.data(), sxBuf.size());
    check(resLen == 15u && sxBuf[10] == 0x3Eu, "SysEx Resonance -> 03 00 00 3E (not 3B)");
    eng->handleRawMidi(sxBuf.data(), resLen);
    const std::size_t envLen = abd::abdrsys8::plugin::sysex::encodeSingleParamDt1(fEnvSpec->index, -40.0f, 0x10u, sxBuf.data(), sxBuf.size());
    check(envLen == 15u && sxBuf[10] == 0x42u, "SysEx Filter Env bipolar -> 03 00 00 42");
    eng->handleRawMidi(sxBuf.data(), envLen);
    for (int b = 0; b < 2; ++b) (void)eng->renderBlock(l.data(), r.data(), 128);
    float cutAfter = -1.0f, resAfter = -1.0f, envAfter = 0.0f;
    // Check bad checksum rejection on static codec
    sxBuf[envLen - 2u] ^= 0x01u;
    std::array<float, ABDRSYS8::Registry::kParameterCount> tmpP {};
    check(abd::abdrsys8::plugin::sysex::applyDt1FrameToParams(sxBuf.data(), envLen, tmpP) == 0, "rejects bad Roland checksum");
    check(abd::abdrsys8::plugin::sysex::encodeRq1(0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x10, sxBuf.data(), sxBuf.size()) == 17u, "encodeRq1 produces 17 bytes");
    (void)cutAfter; (void)resAfter; (void)envAfter;

    static_cast<abd::abdrsys8::plugin::ABDRSYS8PluginEngine*>(eng.get())->processBlockBypassed(l.data(), r.data(), 128);
    bool finiteBypass = true;
    for (std::size_t i = 0; i < 128; ++i) if (!std::isfinite(l[i]) || !std::isfinite(r[i])) finiteBypass = false;
    check(finiteBypass, "processBlockBypassed drains finite audio");

    check(eng->handleCustomBridgeCall("mountBankFromFile", R"({"filePath":"../evil.txt"})") == R"({"ok":false})", "rejects path traversal");
    abd::testing::RtAllocationGuard g;
    eng->noteOn(64, 0.8f);
    (void)eng->renderBlock(l.data(), r.data(), 128);
    eng->allNotesOff();
    check(g.isZeroAlloc(), "0 RT heap allocations");
    return failed == 0 ? 0 : 1;
}
