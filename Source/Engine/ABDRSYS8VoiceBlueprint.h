#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace abd::abdrsys8::plugin
{
struct Sys8VoiceParams
{
    float ampGain { 0.85f };
    float cutoffHz { 3200.0f };
    float resonance01 { 0.25f };
    float osc1Mix { 0.8f };
    float osc2Mix { 0.35f };
    float oscColor { 0.25f };
    float attackMs { 12.0f };
    float decayMs { 260.0f };
    float sustain01 { 0.7f };
    float releaseMs { 320.0f };
    float pan01 { 0.5f };
};

struct VoiceState
{
    bool active { false };
    int note { 60 };
    float vel { 0.0f };
    float phase1 { 0.0f };
    float phase2 { 0.0f };
    float inc { 0.01f };
    float env { 0.0f };
    float lp1 { 0.0f };
    float lp2 { 0.0f };
    int stage { 0 };
};

class ABDRSYS8VoiceBlueprint
{
public:
    void prepare(double sr) noexcept { sr_ = (sr > 1000.0) ? sr : 48000.0; }
    void reset() noexcept { for (auto& v : voices_) v = {}; }

    void noteOn(int note, float vel) noexcept
    {
        auto* slot = &voices_[0];
        for (auto& v : voices_)
        {
            if (!v.active) { slot = &v; break; }
        }
        const float hz = 440.0f * std::pow(2.0f, static_cast<float>(note - 69) / 12.0f);
        slot->active = true;
        slot->note = note;
        slot->vel = std::clamp(vel, 0.01f, 1.0f);
        slot->inc = static_cast<float>(hz / sr_);
        slot->phase1 = 0.0f;
        slot->phase2 = 0.0f;
        slot->lp1 = 0.0f;
        slot->lp2 = 0.0f;
        slot->stage = 1;
    }

    void noteOff(int note) noexcept
    {
        for (auto& v : voices_)
        {
            if (v.active && v.note == note) v.stage = 3;
        }
    }

    void allNotesOff() noexcept
    {
        for (auto& v : voices_) v.stage = 3;
    }

    [[nodiscard]] int activeCount() const noexcept
    {
        int n = 0;
        for (const auto& v : voices_) if (v.active) ++n;
        return n;
    }

    bool render(float* outL, float* outR, int numSamples, const Sys8VoiceParams& p) noexcept
    {
        const float srF = static_cast<float>(sr_);
        const float atk = 1.0f / std::max(1.0f, p.attackMs * 0.001f * srF);
        const float dec = 1.0f / std::max(1.0f, p.decayMs * 0.001f * srF);
        const float rel = 1.0f / std::max(1.0f, p.releaseMs * 0.001f * srF);
        const float g = std::clamp(p.cutoffHz / (srF * 0.35f), 0.002f, 0.85f);
        const float res = std::clamp(p.resonance01, 0.0f, 0.88f) * 3.2f;
        const float panR = std::clamp(p.pan01, 0.0f, 1.0f);
        const float panL = 1.0f - panR;
        const float pw = std::clamp(0.5f - p.oscColor * 0.42f, 0.08f, 0.5f);
        bool any = false;

        for (int i = 0; i < numSamples; ++i)
        {
            float sum = 0.0f;
            for (auto& v : voices_)
            {
                if (!v.active) continue;
                any = true;
                if (v.stage == 1)
                {
                    v.env += atk;
                    if (v.env >= 1.0f) { v.env = 1.0f; v.stage = 2; }
                }
                else if (v.stage == 2)
                {
                    v.env = std::max(p.sustain01, v.env - dec * (1.0f - p.sustain01 + 0.05f));
                }
                else if (v.stage == 3)
                {
                    v.env -= rel;
                    if (v.env <= 1e-4f) { v.active = false; v.env = 0.0f; continue; }
                }
                v.phase1 += v.inc;
                if (v.phase1 >= 1.0f) v.phase1 -= 1.0f;
                v.phase2 += v.inc * 1.0045f;
                if (v.phase2 >= 1.0f) v.phase2 -= 1.0f;

                const float saw = 2.0f * v.phase1 - 1.0f;
                const float sq = (v.phase2 < pw) ? 1.0f : -1.0f;
                const float osc = saw * p.osc1Mix + sq * p.osc2Mix;
                const float fb = std::clamp(osc - res * v.lp2, -2.0f, 2.0f);
                v.lp1 += g * (fb - v.lp1) + 1e-18f;
                v.lp2 += g * (v.lp1 - v.lp2) - 1e-18f;
                sum += v.lp2 * v.env * v.vel * 0.25f;
            }
            outL[i] = sum * p.ampGain * panL;
            outR[i] = sum * p.ampGain * panR;
        }
        return any;
    }

private:
    double sr_ { 48000.0 };
    std::array<VoiceState, 8> voices_ {};
};
} // namespace abd::abdrsys8::plugin
