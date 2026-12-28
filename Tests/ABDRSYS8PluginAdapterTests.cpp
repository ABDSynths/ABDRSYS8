#include "Plugin/ABDRSYS8PluginAdapter.h"
#include "Testing/RtAllocationGuard.h"
ABD_INSTALL_GLOBAL_RT_NEW_HOOKS()
#include <array>
#include <cmath>
#include <cstdio>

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

    float cutVal = -1.0f;
    check(eng->setParamByKey("filter_cutoff", 60.0f) && eng->getParamByKey("filter_cutoff", cutVal) && cutVal == 60.0f, "set/get filter_cutoff=60");
    std::array<float, 128> lLow {}, rLow {}, lHigh {}, rHigh {};
    (void)eng->renderBlock(lLow.data(), rLow.data(), 128);
    (void)eng->setParamByKey("filter_cutoff", 220.0f);
    (void)eng->renderBlock(lHigh.data(), rHigh.data(), 128);
    float diff = 0.0f;
    for (std::size_t i = 0; i < 128; ++i) diff += std::abs(lLow[i] - lHigh[i]);
    check(diff > 1e-4f, "filter_cutoff modulates rendered audio");

    check(eng->handleCustomBridgeCall("mountBankFromFile", R"({"filePath":"../evil.txt"})") == R"({"ok":false})", "rejects path traversal");
    abd::testing::RtAllocationGuard g;
    eng->noteOn(64, 0.8f);
    (void)eng->renderBlock(l.data(), r.data(), 128);
    eng->allNotesOff();
    check(g.isZeroAlloc(), "0 RT heap allocations");
    return failed == 0 ? 0 : 1;
}
