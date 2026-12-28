#pragma once

#include "DiodeLadderFilter.h"

#include <algorithm>
#include <cassert>
#include <cmath>

namespace tew
{

// 2-pole TPT state-variable low-pass. Tighter than the 4-pole ladders.
struct StateVariableFilter
{
    void prepare (double sr)
    {
        sampleRate = (float) sr;
        reset();
    }

    void reset()
    {
        s1 = s2 = 0.f;
        g = 0.f;
        k = 2.f;
    }

    void set (float cutoffHz, float resonance)
    {
        const float maxFc = kNyquistHeadroom * sampleRate;
        assert (maxFc > 0.f);
        const float fc = std::clamp (cutoffHz, 20.f, maxFc);
        g = std::tan (3.14159265f * fc / sampleRate);
        // res 0 -> k=2 (Q=0.5). res 1 -> k≈0.08, sharp peak, still stable.
        k = 2.f - 1.92f * std::clamp (resonance, 0.f, 1.f);
    }

    float process (float x)
    {
        const float hp = (x - (k + g) * s1 - s2) / (1.f + g * (k + g));
        const float bp = g * hp + s1;
        s1 = g * hp + bp;
        const float lp = g * bp + s2;
        s2 = g * bp + lp;
        return lp;
    }

private:
    float sampleRate = 44100.f;
    float s1 = 0.f;
    float s2 = 0.f;
    float g = 0.f;
    float k = 2.f;
};

} // namespace tew
