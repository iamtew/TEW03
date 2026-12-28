#pragma once

#include "Compressor.h"
#include "ParametricEq.h"
#include "Lfo.h"
#include "../parameters/ParameterIDs.h"

#include <JuceHeader.h>
#include <atomic>
#include <cmath>

namespace tew
{

struct FxChain
{
    void prepare (double sampleRate, int samplesPerBlock, int numChannels)
    {
        sr = sampleRate > 1.0 ? sampleRate : 44100.0;
        const int ch = juce::jmax (1, numChannels);
        const int n = juce::jmax (samplesPerBlock, 64);
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) n, (juce::uint32) ch };

        svf.prepare (spec);
        svf2.prepare (spec);
        delay.prepare (spec);
        delay.setMaximumDelayInSamples ((int) std::ceil (sr * 2.0) + 8);
        delay.reset();
        lp.prepare (spec);
        insertEq.prepare (sampleRate, samplesPerBlock, ch);
        scratch.setSize (ch, n);
        cmpGr = 0.f;
        cmpHpZ[0] = cmpHpZ[1] = 0.f;
        dlyHpZ[0] = dlyHpZ[1] = 0.f;
        dstLpZ[0] = dstLpZ[1] = 0.f;
        dstHpZ[0] = dstHpZ[1] = 0.f;
        dstDryHpZ[0] = dstDryHpZ[1] = 0.f;
        prepared = true;
    }

    float gainReductionDb() const { return grDb.load (std::memory_order_relaxed); }

    // lfoY is the block peek already advanced by the voice. Do not step it here.
    void process (juce::AudioBuffer<float>& buffer, float bpm,
                  juce::AudioProcessorValueTreeState& apvts, std::uint64_t packedOrder,
                  const float* lfoY)
    {
        if (! prepared || buffer.getNumSamples() <= 0)
            return;

        blockLfo = lfoY;

        int order[fxCount];
        int n = unpackFxOrder (packedOrder, order);
        bool used[fxCount] {};
        auto on = [&] (int t) -> bool
        {
            auto* pOn = apvts.getRawParameterValue (ParamID::fxOnIds[t]);
            return pOn != nullptr && pOn->load() >= 0.5f;
        };
        for (int i = 0; i < n; ++i)
        {
            used[order[i]] = true;
            if (on (order[i]))
                processOne (order[i], buffer, bpm, apvts);
        }
        for (int t = 0; t < fxCount; ++t)
            if (! used[t] && on (t))
                processOne (t, buffer, bpm, apvts);
        blockLfo = nullptr;
    }

private:
    float p (juce::AudioProcessorValueTreeState& apvts, const char* id) const
    {
        auto* v = apvts.getRawParameterValue (id);
        float raw = v != nullptr ? v->load() : 0.f;
        if (blockLfo == nullptr)
            return raw;

        const auto* slot = ParamID::fxModFor (id);
        if (slot == nullptr)
            return raw;
        auto* srcA = apvts.getRawParameterValue (slot->lfo);
        auto* amtA = apvts.getRawParameterValue (slot->amt);
        if (srcA == nullptr || amtA == nullptr)
            return raw;
        const int src = juce::roundToInt (srcA->load());
        if (src <= 0 || src > numLfos)
            return raw;

        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
        if (ranged == nullptr)
            return raw;
        const float bipolar = blockLfo[src - 1] * 2.f - 1.f;
        const float n = juce::jlimit (0.f, 1.f, ranged->convertTo0to1 (raw) + amtA->load() * bipolar);
        return ranged->convertFrom0to1 (n);
    }

    static float onePoleCoeff (float hz, double sampleRate)
    {
        const float ny = (float) sampleRate * 0.45f;
        hz = juce::jlimit (1.f, ny, hz);
        return 1.f - std::exp (-2.f * 3.14159265f * hz / (float) sampleRate);
    }

    static float hp1 (float x, float& z, float a)
    {
        z += a * (x - z);
        return x - z;
    }

    static float lp1 (float x, float& z, float a)
    {
        z += a * (x - z);
        return z;
    }

    static float shapeDist (float x, int type)
    {
        switch (type)
        {
            case 1: return juce::jlimit (-1.f, 1.f, x);
            case 2:
            {
                if (! std::isfinite (x))
                    return 0.f;
                // Hotter drive can fold many times. Cap so Inf/NaN cannot hang the audio thread.
                for (int n = 0; n < 32 && (x > 1.f || x < -1.f); ++n)
                {
                    if (x > 1.f)
                        x = 2.f - x;
                    if (x < -1.f)
                        x = -2.f - x;
                }
                return juce::jlimit (-1.f, 1.f, x);
            }
            case 3: return std::abs (std::tanh (x));
            case 4:
            {
                // Asymmetric diode: harder negative half, then a second tanh.
                float y = x >= 0.f ? std::tanh (x) : std::tanh (x * 1.7f);
                return std::tanh (y * 1.35f + 0.15f * y * y);
            }
            default: return std::tanh (x);
        }
    }

    static float distDrive (float d)
    {
        d = juce::jlimit (0.f, 1.f, d);
        // Top of the knob hits harder than the old 1+12d curve.
        return 1.f + d * 10.f + d * d * 22.f;
    }

    void processOne (int type, juce::AudioBuffer<float>& buffer, float bpm,
                     juce::AudioProcessorValueTreeState& apvts)
    {
        auto block = juce::dsp::AudioBlock<float> (buffer);
        juce::dsp::ProcessContextReplacing<float> ctx (block);

        switch (type)
        {
            case 0:
                processDist (buffer, apvts);
                break;
            case 1:
                processComp (buffer, apvts);
                break;
            case 2:
                processDelay (buffer, bpm, apvts);
                break;
            case 3:
            {
                EqBandParam bands[eqBandCount];
                for (int b = 0; b < eqBandCount; ++b)
                {
                    bands[b].type = juce::roundToInt (p (apvts, ParamID::fxEqType[b]));
                    bands[b].hz = p (apvts, ParamID::fxEqFreq[b]);
                    bands[b].gainDb = p (apvts, ParamID::fxEqGain[b]);
                    bands[b].q = p (apvts, ParamID::fxEqQ[b]);
                }
                insertEq.process (buffer, true, bands);
                const float trim = std::pow (10.f, p (apvts, ParamID::fxEqTrim) / 20.f);
                if (std::abs (trim - 1.f) > 1.0e-4f)
                    buffer.applyGain (trim);
                break;
            }
            case 4:
                processFilter (buffer, apvts, ctx);
                break;
            default:
                break;
        }
    }

    void processComp (juce::AudioBuffer<float>& buffer, juce::AudioProcessorValueTreeState& apvts)
    {
        const float thr = p (apvts, ParamID::fxCmpThr);
        const float ratio = juce::jmax (1.f, p (apvts, ParamID::fxCmpRat));
        const float atkMs = p (apvts, ParamID::fxCmpAtk);
        const float relMs = p (apvts, ParamID::fxCmpRel);
        const float mix = p (apvts, ParamID::fxCmpMix);
        const float makeup = std::pow (10.f, p (apvts, ParamID::fxCmpMake) / 20.f);
        const float knee = p (apvts, ParamID::fxCmpKnee);
        const float hpA = onePoleCoeff (p (apvts, ParamID::fxCmpHpf), sr);
        const float atkA = 1.f - std::exp (-1.f / juce::jmax (1.f, atkMs * 0.001f * (float) sr));
        const float relA = 1.f - std::exp (-1.f / juce::jmax (1.f, relMs * 0.001f * (float) sr));
        const int n = buffer.getNumSamples();
        const int chs = juce::jmin (2, buffer.getNumChannels());
        float peakGr = 0.f;
        for (int i = 0; i < n; ++i)
        {
            float det = 0.f;
            for (int ch = 0; ch < chs; ++ch)
            {
                const float x = buffer.getSample (ch, i);
                det = juce::jmax (det, std::abs (hp1 (x, cmpHpZ[ch], hpA)));
            }
            const float envDb = 20.f * std::log10 (det + 1.0e-8f);
            const float instant = compressorGainReductionDb (envDb, thr, ratio, knee);
            const float coeff = instant > cmpGr ? atkA : relA;
            cmpGr += coeff * (instant - cmpGr);
            peakGr = juce::jmax (peakGr, cmpGr);
            const float g = std::pow (10.f, -cmpGr / 20.f) * makeup;
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                const float dry = buffer.getSample (ch, i);
                buffer.setSample (ch, i, dry + mix * (dry * g - dry));
            }
        }
        grDb.store (peakGr, std::memory_order_relaxed);
    }

    void processDist (juce::AudioBuffer<float>& buffer, juce::AudioProcessorValueTreeState& apvts)
    {
        const float drive = distDrive (p (apvts, ParamID::fxDstDrive));
        const float mix = p (apvts, ParamID::fxDstMix);
        const int kind = juce::roundToInt (p (apvts, ParamID::fxDstType));
        const float bias = p (apvts, ParamID::fxDstBias) * 0.9f;
        const float toneHz = 400.f + p (apvts, ParamID::fxDstTone) * 11600.f;
        const float a = onePoleCoeff (toneHz, sr);
        const float hpA = onePoleCoeff (140.f, sr);
        const int n = buffer.getNumSamples();
        const int chs = buffer.getNumChannels();
        for (int i = 0; i < n; ++i)
        {
            for (int ch = 0; ch < chs; ++ch)
            {
                const int z = juce::jmin (ch, 1);
                const float dry = buffer.getSample (ch, i);
                float wet = shapeDist ((dry + bias) * drive, kind);
                // Mix against the dry highs so mix=1 still keeps the dry lows.
                wet = hp1 (wet, dstHpZ[z], hpA);
                wet = lp1 (wet, dstLpZ[z], a);
                const float dryHp = hp1 (dry, dstDryHpZ[z], hpA);
                buffer.setSample (ch, i, dry + mix * (wet - dryHp));
            }
        }
    }

    void processFilter (juce::AudioBuffer<float>& buffer, juce::AudioProcessorValueTreeState& apvts,
                        juce::dsp::ProcessContextReplacing<float>& ctx)
    {
        const int kind = juce::roundToInt (p (apvts, ParamID::fxFltType));
        const auto svType = kind == 1 ? juce::dsp::StateVariableTPTFilterType::bandpass
                          : kind == 2 ? juce::dsp::StateVariableTPTFilterType::highpass
                                      : juce::dsp::StateVariableTPTFilterType::lowpass;
        svf.setType (svType);
        svf2.setType (svType);
        const float cut = p (apvts, ParamID::fxFltCut);
        const float res = 0.1f + p (apvts, ParamID::fxFltRes) * 8.f;
        svf.setCutoffFrequency (cut);
        svf2.setCutoffFrequency (cut);
        svf.setResonance (res);
        svf2.setResonance (res);
        const float mix = p (apvts, ParamID::fxFltMix);
        const float drive = p (apvts, ParamID::fxFltDrive);
        const bool steep = juce::roundToInt (p (apvts, ParamID::fxFltSlope)) >= 1;
        if (! scratchFits (buffer))
            return;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            scratch.copyFrom (ch, 0, buffer, ch, 0, buffer.getNumSamples());
        if (drive > 0.001f)
        {
            const float amt = 1.f + drive * 14.f;
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                auto* s = buffer.getWritePointer (ch);
                for (int i = 0; i < buffer.getNumSamples(); ++i)
                    s[i] = std::tanh (s[i] * amt);
            }
        }
        svf.process (ctx);
        if (steep)
            svf2.process (ctx);
        if (mix < 0.999f)
        {
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                auto* wet = buffer.getWritePointer (ch);
                const auto* dry = scratch.getReadPointer (ch);
                for (int i = 0; i < buffer.getNumSamples(); ++i)
                    wet[i] = dry[i] + mix * (wet[i] - dry[i]);
            }
        }
    }

    void processDelay (juce::AudioBuffer<float>& buffer, float bpm,
                       juce::AudioProcessorValueTreeState& apvts)
    {
        const bool sync = p (apvts, ParamID::fxDlySync) >= 0.5f;
        float delaySec = 0.01f + p (apvts, ParamID::fxDlyTime) * 1.99f;
        if (sync)
        {
            const int div = juce::jlimit (0, 3, juce::roundToInt (p (apvts, ParamID::fxDlyDiv)));
            const float beats = div == 0 ? 0.25f : div == 1 ? 0.5f : div == 2 ? 1.f : 2.f;
            const float b = bpm > 1.f ? bpm : 120.f;
            delaySec = beats * 60.f / b;
        }
        const float delaySamp = juce::jlimit (1.f, (float) delay.getMaximumDelayInSamples() - 1,
                                              delaySec * (float) sr);
        const float spread = p (apvts, ParamID::fxDlySpread) * delaySamp * 0.25f;
        const bool ping = p (apvts, ParamID::fxDlyPing) >= 0.5f;
        delay.setDelay (delaySamp);

        const float fb = p (apvts, ParamID::fxDlyFb) * 0.92f;
        const float mix = p (apvts, ParamID::fxDlyMix);
        const float cut = 200.f + p (apvts, ParamID::fxDlyCut) * 9800.f;
        *lp.state = *juce::dsp::IIR::Coefficients<float>::makeLowPass (sr, cut, 0.7f);
        const float hpA = onePoleCoeff (20.f + p (apvts, ParamID::fxDlyHp) * 1980.f, sr);

        if (! scratchFits (buffer))
            return;
        scratch.clear();
        const int n = buffer.getNumSamples();
        const int chs = buffer.getNumChannels();
        for (int i = 0; i < n; ++i)
        {
            float d[2] {};
            for (int ch = 0; ch < chs; ++ch)
            {
                const float extra = (ch == 1) ? spread : 0.f;
                delay.setDelay (juce::jlimit (1.f, (float) delay.getMaximumDelayInSamples() - 1.f,
                                              delaySamp + extra));
                d[ch] = delay.popSample (ch);
            }
            for (int ch = 0; ch < chs; ++ch)
            {
                const float in = buffer.getSample (ch, i);
                const float back = ping && chs > 1 ? d[1 - ch] : d[ch];
                const float fbIn = hp1 (back, dlyHpZ[ch], hpA);
                scratch.setSample (ch, i, back);
                delay.pushSample (ch, in + fbIn * fb);
            }
        }
        auto wetBlock = juce::dsp::AudioBlock<float> (scratch).getSubBlock (0, (size_t) n);
        juce::dsp::ProcessContextReplacing<float> wetCtx (wetBlock);
        lp.process (wetCtx);
        for (int ch = 0; ch < chs; ++ch)
        {
            auto* dry = buffer.getWritePointer (ch);
            const auto* wet = scratch.getReadPointer (ch);
            for (int i = 0; i < n; ++i)
                dry[i] += mix * (wet[i] - dry[i]);
        }
    }

    bool scratchFits (const juce::AudioBuffer<float>& buffer) const
    {
        return scratch.getNumSamples() >= buffer.getNumSamples()
            && scratch.getNumChannels() >= buffer.getNumChannels();
    }

    using DupIIR = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>,
                                                  juce::dsp::IIR::Coefficients<float>>;

    juce::dsp::StateVariableTPTFilter<float> svf;
    juce::dsp::StateVariableTPTFilter<float> svf2;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> delay { 192000 };
    DupIIR lp;
    ParametricEq insertEq;
    juce::AudioBuffer<float> scratch;
    double sr = 44100.0;
    bool prepared = false;
    const float* blockLfo = nullptr;
    float cmpGr = 0.f;
    float cmpHpZ[2] {};
    float dlyHpZ[2] {};
    float dstLpZ[2] {};
    float dstHpZ[2] {};
    float dstDryHpZ[2] {};
    std::atomic<float> grDb { 0.f };
};

} // namespace tew
