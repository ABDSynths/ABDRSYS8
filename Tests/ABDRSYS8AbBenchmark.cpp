#include "Plugin/ABDRSYS8PluginAdapter.h"
#include "SynthCore/MiniJsonParser.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace
{
bool loadWavFloat32Stereo(const std::string& path, std::vector<float>& outL, std::vector<float>& outR)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::vector<std::uint8_t> raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (raw.size() < 44 || std::memcmp(raw.data(), "RIFF", 4) != 0 || std::memcmp(raw.data() + 8, "WAVE", 4) != 0)
        return false;
    auto u16 = [&](std::size_t o) { return static_cast<std::uint16_t>(raw[o] | (raw[o + 1] << 8)); };
    auto u32 = [&](std::size_t o) {
        return static_cast<std::uint32_t>(raw[o] | (raw[o + 1] << 8) | (raw[o + 2] << 16) | (raw[o + 3] << 24));
    };
    std::size_t pos = 12, dataOff = 0, dataSz = 0;
    std::uint16_t ch = 2, bits = 32, fmt = 3;
    while (pos + 8 <= raw.size())
    {
        const std::uint32_t csz = u32(pos + 4);
        if (std::memcmp(raw.data() + pos, "fmt ", 4) == 0 && csz >= 16)
        { fmt = u16(pos + 8); ch = u16(pos + 10); bits = u16(pos + 22); }
        else if (std::memcmp(raw.data() + pos, "data", 4) == 0)
        { dataOff = pos + 8; dataSz = std::min<std::size_t>(csz, raw.size() - dataOff); break; }
        pos += 8 + csz + (csz & 1u);
    }
    if (dataOff == 0 || fmt != 3 || bits != 32 || ch == 0) return false;
    const std::size_t frames = dataSz / (4u * ch);
    outL.resize(frames); outR.resize(frames);
    for (std::size_t i = 0; i < frames; ++i)
    {
        float l = 0.0f, r = 0.0f;
        std::memcpy(&l, raw.data() + dataOff + i * 4u * ch, 4);
        if (ch > 1) std::memcpy(&r, raw.data() + dataOff + i * 4u * ch + 4u, 4); else r = l;
        outL[i] = l; outR[i] = r;
    }
    return true;
}

bool writeWavFloat32Stereo(const std::string& path, const std::vector<float>& L, const std::vector<float>& R, int sr)
{
    const std::size_t frames = std::min(L.size(), R.size());
    const std::uint32_t dataBytes = static_cast<std::uint32_t>(frames * 2u * 4u);
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    auto u16 = [&](std::uint16_t v) { const char b[2] = { static_cast<char>(v & 0xFF), static_cast<char>((v >> 8) & 0xFF) }; f.write(b, 2); };
    auto u32 = [&](std::uint32_t v) { const char b[4] = { static_cast<char>(v & 0xFF), static_cast<char>((v >> 8) & 0xFF), static_cast<char>((v >> 16) & 0xFF), static_cast<char>((v >> 24) & 0xFF) }; f.write(b, 4); };
    f.write("RIFF", 4); u32(36u + dataBytes); f.write("WAVE", 4);
    f.write("fmt ", 4); u32(16u); u16(3u); u16(2u); u32(static_cast<std::uint32_t>(sr));
    u32(static_cast<std::uint32_t>(sr) * 8u); u16(8u); u16(32u);
    f.write("data", 4); u32(dataBytes);
    for (std::size_t i = 0; i < frames; ++i) { f.write(reinterpret_cast<const char*>(&L[i]), 4); f.write(reinterpret_cast<const char*>(&R[i]), 4); }
    return static_cast<bool>(f);
}

struct Metrics { double rmsDb = -120.0, corr = 1.0, zcHz = 0.0; std::vector<double> env; };

Metrics computeMetrics(const std::vector<float>& L, const std::vector<float>& R, int sr)
{
    Metrics m;
    const std::size_t n = std::min(L.size(), R.size());
    if (n == 0) return m;
    double sumSq = 0.0, sumL2 = 0.0, sumR2 = 0.0, sumLR = 0.0;
    std::size_t zc = 0;
    const std::size_t win = static_cast<std::size_t>(std::max(64, sr / 50));
    double wSq = 0.0;
    for (std::size_t i = 0; i < n; ++i)
    {
        const double l = L[i], r = R[i], mono = 0.5 * (l + r);
        sumSq += mono * mono; sumL2 += l * l; sumR2 += r * r; sumLR += l * r;
        if (i > 0 && ((0.5 * (L[i - 1] + R[i - 1]) < 0.0) != (mono < 0.0))) ++zc;
        wSq += mono * mono;
        if ((i + 1) % win == 0 || i + 1 == n) { m.env.push_back(std::sqrt(wSq / static_cast<double>(win))); wSq = 0.0; }
    }
    m.rmsDb = 10.0 * std::log10(std::max(1e-12, sumSq / static_cast<double>(n)));
    const double den = std::sqrt(sumL2 * sumR2);
    m.corr = (den > 1e-12) ? (sumLR / den) : 1.0;
    m.zcHz = (static_cast<double>(zc) * 0.5) * static_cast<double>(sr) / static_cast<double>(n);
    return m;
}

double envCorrelation(const std::vector<double>& a, const std::vector<double>& b)
{
    const std::size_t n = std::min(a.size(), b.size());
    if (n < 2) return 1.0;
    double ma = 0.0, mb = 0.0;
    for (std::size_t i = 0; i < n; ++i) { ma += a[i]; mb += b[i]; }
    ma /= static_cast<double>(n); mb /= static_cast<double>(n);
    double num = 0.0, da = 0.0, db = 0.0;
    for (std::size_t i = 0; i < n; ++i)
    { const double x = a[i] - ma, y = b[i] - mb; num += x * y; da += x * x; db += y * y; }
    const double d = std::sqrt(da * db);
    return (d > 1e-15) ? (num / d) : 1.0;
}

void sendEvent(abd::plugin::IPluginEngine& eng, const abd::synth::json::JsonValue& ev)
{
    const std::string tp = ev.getString("type");
    std::array<std::uint8_t, 3> msg { 0, 0, 0 };
    if (tp == "cc")
        msg = { 0xB0u, static_cast<std::uint8_t>(ev.getInt("cc") & 0x7F), static_cast<std::uint8_t>(ev.getInt("value") & 0x7F) };
    else if (tp == "noteOn")
        msg = { 0x90u, static_cast<std::uint8_t>(ev.getInt("note") & 0x7F), static_cast<std::uint8_t>(ev.getInt("velocity", 100) & 0x7F) };
    else if (tp == "noteOff")
        msg = { 0x80u, static_cast<std::uint8_t>(ev.getInt("note") & 0x7F), 0u };
    else if (tp == "pitchBend")
    {
        const int v = std::clamp(ev.getInt("value", 8192), 0, 16383);
        msg = { 0xE0u, static_cast<std::uint8_t>(v & 0x7F), static_cast<std::uint8_t>((v >> 7) & 0x7F) };
    }
    else return;
    eng.handleRawMidi(msg.data(), msg.size());
}

struct GroupAgg { int n = 0; double absRms = 0.0, envCorr = 0.0; };
} // namespace

int main(int argc, char** argv)
{
    std::string manifestPath, capturesDir, phaseFilter = "06_baseline_4take", dumpDutDir;
    int limit = 10000;
    bool summaryOnly = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--manifest" && i + 1 < argc) manifestPath = argv[++i];
        else if (a == "--captures-dir" && i + 1 < argc) capturesDir = argv[++i];
        else if (a == "--phase" && i + 1 < argc) phaseFilter = argv[++i];
        else if (a == "--limit" && i + 1 < argc) limit = std::max(1, std::atoi(argv[++i]));
        else if (a == "--dump-dut" && i + 1 < argc) dumpDutDir = argv[++i];
        else if (a == "--summary-only") summaryOnly = true;
    }
    if (manifestPath.empty() || capturesDir.empty())
    {
        std::printf("Usage: ABDRSYS8_AbBenchmark --manifest <path> --captures-dir <dir> [--phase <name|all>] [--limit N] [--summary-only]\n");
        return 1;
    }
    std::ifstream mf(manifestPath);
    if (!mf) { std::printf("Cannot open manifest: %s\n", manifestPath.c_str()); return 2; }
    std::string jsonStr((std::istreambuf_iterator<char>(mf)), std::istreambuf_iterator<char>());
    abd::synth::json::JsonValue root;
    if (!abd::synth::json::parseJson(jsonStr, root) || !root.isObject()) { std::printf("Invalid manifest JSON\n"); return 3; }
    const auto* takes = root.find("takes");
    if (!takes || !takes->isArray()) { std::printf("No takes array\n"); return 4; }

    auto eng = abd::plugin::createPluginEngine();
    int count = 0;
    double sumAbsDeltaRms = 0.0, sumEnvCorr = 0.0;
    std::map<std::string, GroupAgg> byPreset, byVar;
    if (!summaryOnly)
    {
        std::printf("%-31s | %7s | %7s | %7s | %7s | %6s | %6s\n",
                    "Take", "RefRMS", "DutRMS", "dRMS", "EnvCorr", "RefC", "DutC");
        std::printf("---------------------------------------------------------------------------------------\n");
    }
    for (const auto& t : takes->arrVal)
    {
        if (count >= limit) break;
        const std::string phase = t.getString("phase");
        if (phaseFilter != "all" && phase != phaseFilter) continue;
        const int sr = t.getInt("sr", 48000), frames = t.getInt("frames", sr);
        const std::string id = t.getString("id"), wavRel = t.getString("wav");
        std::vector<float> refL, refR;
        if (!loadWavFloat32Stereo(capturesDir + "/" + wavRel, refL, refR)) continue;

        eng->prepare(static_cast<double>(sr), 64);
        eng->reset();
        const auto* evs = t.find("midiEvents");
        std::vector<const abd::synth::json::JsonValue*> preEvs, activeEvs;
        if (evs && evs->isArray())
            for (const auto& e : evs->arrVal) (e.getInt("sample", 0) < 0 ? preEvs : activeEvs).push_back(&e);
        std::array<float, 64> tmpL {}, tmpR {};
        for (std::size_t k = 0; k < preEvs.size(); ++k)
        {
            sendEvent(*eng, *preEvs[k]);
            if ((k + 1u) % 32u == 0u) (void)eng->renderBlock(tmpL.data(), tmpR.data(), 64);
        }
        for (int b = 0; b < 4; ++b) (void)eng->renderBlock(tmpL.data(), tmpR.data(), 64);

        std::vector<float> dutL(static_cast<std::size_t>(frames), 0.0f), dutR(static_cast<std::size_t>(frames), 0.0f);
        std::size_t evIdx = 0;
        for (int s = 0; s < frames; s += 64)
        {
            const int blk = std::min(64, frames - s);
            while (evIdx < activeEvs.size() && activeEvs[evIdx]->getInt("sample", 0) < s + blk)
                sendEvent(*eng, *activeEvs[evIdx++]);
            (void)eng->renderBlock(dutL.data() + s, dutR.data() + s, blk);
        }

        if (!dumpDutDir.empty())
            (void)writeWavFloat32Stereo(dumpDutDir + "/" + id + ".wav", dutL, dutR, sr);
        const Metrics rm = computeMetrics(refL, refR, sr);
        const Metrics dm = computeMetrics(dutL, dutR, sr);
        const double dRms = dm.rmsDb - rm.rmsDb, ec = envCorrelation(rm.env, dm.env);
        sumAbsDeltaRms += std::abs(dRms); sumEnvCorr += ec; ++count;
        if (id.size() >= 3 && id[0] == 'P')
        {
            const std::string pKey = id.substr(0, 3);
            byPreset[pKey].n++; byPreset[pKey].absRms += std::abs(dRms); byPreset[pKey].envCorr += ec;
            const std::size_t vPos = id.find("_V");
            if (vPos != std::string::npos)
            {
                const std::string vKey = id.substr(vPos + 1);
                byVar[vKey].n++; byVar[vKey].absRms += std::abs(dRms); byVar[vKey].envCorr += ec;
            }
        }
        if (!summaryOnly)
            std::printf("%-31s | %7.2f | %7.2f | %+7.2f | %7.4f | %6.2f | %6.2f\n",
                        id.c_str(), rm.rmsDb, dm.rmsDb, dRms, ec, rm.corr, dm.corr);
    }
    if (count > 0)
    {
        std::printf("---------------------------------------------------------------------------------------\n");
        std::printf("Summary (%d takes): mean |dRMS| = %.2f dB | mean EnvCorr = %.4f\n",
                    count, sumAbsDeltaRms / count, sumEnvCorr / count);
        for (const auto& [k, a] : byPreset)
            std::printf("  Preset %-4s (%2d): mean |dRMS| = %5.2f dB | mean EnvCorr = %.4f\n",
                        k.c_str(), a.n, a.absRms / a.n, a.envCorr / a.n);
        for (const auto& [k, a] : byVar)
            std::printf("  Var %-16s (%2d): mean |dRMS| = %5.2f dB | mean EnvCorr = %.4f\n",
                        k.c_str(), a.n, a.absRms / a.n, a.envCorr / a.n);
    }
    return 0;
}
