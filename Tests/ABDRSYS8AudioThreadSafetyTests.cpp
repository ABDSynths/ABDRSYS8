#include "Plugin/ABDRSYS8PluginAdapter.h"
#include <array>
#include <atomic>
#include <cmath>
#include <thread>

int main()
{
    auto eng = abd::plugin::createPluginEngine();
    eng->prepare(48000.0, 128);
    std::atomic<bool> stop { false };
    std::atomic<int> bad { 0 };
    std::thread ctrl([&]() {
        for (int i = 0; i < 150; ++i)
        {
            (void)eng->setParamByKey("filter_cutoff", 20.0f + static_cast<float>(i % 220));
            if ((i % 20) == 0) (void)eng->loadFactoryPreset(i % 8);
            (void)eng->getTelemetryJson();
        }
        stop.store(true);
    });
    std::array<float, 128> l {}, r {};
    while (!stop.load())
    {
        eng->noteOn(60, 0.8f);
        (void)eng->renderBlock(l.data(), r.data(), 128);
        for (int i = 0; i < 128; ++i)
        {
            if (!std::isfinite(l[i]) || !std::isfinite(r[i])) bad.fetch_add(1);
        }
    }
    ctrl.join();
    return bad.load() == 0 ? 0 : 1;
}
