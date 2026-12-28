#include "dsp/Compressor.h"
#include "dsp/DiodeLadderFilter.h"
#include "dsp/Envelope.h"
#include "dsp/EqBiquad.h"
#include "dsp/MoogLadderFilter.h"
#include "dsp/StateVariableFilter.h"
#include "dsp/Lfo.h"
#include "dsp/Sequencer.h"
#include "parameters/FactoryPatches.h"
#include "ui/VersionCompare.h"

#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

int main()
{
    using tew::Sequencer;
    using tew::SeqEvent;

    const auto packedRest = Sequencer::pack ({ -1, true, true });
    const auto rest = Sequencer::unpack (packedRest);
    assert (rest.note < 0);
    assert (rest.accent);
    assert (rest.slide);
    assert (! rest.superSlide);

    const auto packedNote = Sequencer::pack ({ 40, false, false });
    const auto note = Sequencer::unpack (packedNote);
    assert (note.note == 40);
    assert (! note.accent);
    assert (! note.slide);

    const auto packedSuper = Sequencer::pack ({ 36, false, false, true });
    const auto super = Sequencer::unpack (packedSuper);
    assert (super.note == 36);
    assert (super.slide);
    assert (super.superSlide);

    Sequencer::Step steps[Sequencer::maxSteps];
    for (int i = 0; i < Sequencer::maxSteps; ++i)
        steps[i] = { -1, false, false };
    steps[0] = { 36, false, true };
    steps[1] = { 40, true, false };

    Sequencer seq;
    seq.prepare (44100.0);
    seq.loadAll (steps);
    assert (seq.playhead() == -1);

    SeqEvent ev[8];
    const int n0 = seq.advance (1, 120.f, true, ev, 8);
    assert (n0 == 1);
    assert (ev[0].on);
    assert (ev[0].note == 36);
    assert (! ev[0].slide);
    assert (ev[0].offset == 0);
    assert (seq.playhead() == 0);

    // 16th at 120 BPM, 44100 Hz.
    const int stepSamples = (int) std::ceil (44100.0 * 60.0 / 120.0 / 4.0);
    const int n1 = seq.advance (stepSamples, 120.f, true, ev, 8);
    assert (n1 == 2);
    assert (ev[0].on);
    assert (ev[0].note == 40);
    assert (ev[0].slide);
    assert (ev[0].accent);
    assert (! ev[1].on);
    assert (ev[1].note == 36);
    assert (seq.playhead() == 1);

    Sequencer::Step superSteps[Sequencer::maxSteps];
    for (int i = 0; i < Sequencer::maxSteps; ++i)
        superSteps[i] = { -1, false, false, false };
    superSteps[0] = { 36, false, true, true };
    superSteps[2] = { 48, false, false, false };

    Sequencer superSeq;
    superSeq.prepare (44100.0);
    superSeq.loadAll (superSteps);
    SeqEvent sev[8];
    const int sn0 = superSeq.advance (1, 120.f, true, sev, 8);
    assert (sn0 == 1);
    assert (sev[0].on);
    assert (sev[0].note == 36);
    assert (! sev[0].slide);

    const int sn1 = superSeq.advance (stepSamples, 120.f, true, sev, 8);
    assert (sn1 == 0);
    assert (superSeq.playhead() == 1);

    const int sn2 = superSeq.advance (stepSamples, 120.f, true, sev, 8);
    assert (sn2 == 2);
    assert (sev[0].on);
    assert (sev[0].note == 48);
    assert (sev[0].slide);
    assert (! sev[1].on);
    assert (sev[1].note == 36);

    assert (tew::inScale (40, 0, false));
    assert (! tew::inScale (42, 0, false));

    Sequencer::Step lockedSteps[Sequencer::maxSteps];
    for (int i = 0; i < Sequencer::maxSteps; ++i)
        lockedSteps[i] = { -1, false, false };
    lockedSteps[0] = { 40, false, false }; // E, in C major
    lockedSteps[1] = { 42, false, false }; // F#, hidden when locked

    Sequencer lockedSeq;
    lockedSeq.prepare (44100.0);
    lockedSeq.loadAll (lockedSteps);
    lockedSeq.setKeyFilter (true, 0, false);

    SeqEvent lockEv[8];
    const int ln0 = lockedSeq.advance (1, 120.f, true, lockEv, 8);
    assert (ln0 == 1);
    assert (lockEv[0].on);
    assert (lockEv[0].note == 40);

    const int ln1 = lockedSeq.advance (stepSamples, 120.f, true, lockEv, 8);
    assert (ln1 == 1);
    assert (! lockEv[0].on);
    assert (lockEv[0].note == 40);
    assert (lockedSeq.getStep (1).note == 42);

    int bank = -1, pat = -1;
    assert (Sequencer::mapKeyToSlot (24, bank, pat) && bank == 0 && pat == 0);  // C1
    assert (Sequencer::mapKeyToSlot (28, bank, pat) && bank == 0 && pat == 4);  // E1 = bank 1 pat 5
    assert (Sequencer::mapKeyToSlot (36, bank, pat) && bank == 1 && pat == 0);  // C2
    assert (Sequencer::mapKeyToSlot (59, bank, pat) && bank == 2 && pat == 11); // B3
    assert (! Sequencer::mapKeyToSlot (23, bank, pat));
    assert (! Sequencer::mapKeyToSlot (60, bank, pat));

    Sequencer packedCopy;
    packedCopy.prepare (44100.0);
    packedCopy.loadAll (steps);
    std::atomic<uint32_t> slot[Sequencer::maxSteps];
    packedCopy.storePacked (slot);
    Sequencer loaded;
    loaded.loadPacked (slot);
    assert (loaded.getStep (0).note == 36);
    assert (loaded.getStep (0).slide);
    assert (loaded.getStep (1).note == 40);
    assert (loaded.getStep (1).accent);

    tew::Sequencer::Step a[Sequencer::maxSteps];
    tew::Sequencer::Step b[Sequencer::maxSteps];
    Sequencer::fillDefault (a);
    assert (a[0].note == 36);
    assert (a[0].accent);
    assert (a[3].slide);
    Sequencer::fillSlot (b, 0, 1);
    assert (b[0].note == 36);
    assert (b[1].note == 48);
    Sequencer::fillSlot (b, 1, 0);
    assert (b[0].note == 41);
    Sequencer::fillSlot (b, 2, 0);
    assert (b[0].note == 48);
    Sequencer::fillSlot (a, 0, 0);
    Sequencer::fillSlot (b, 0, 0);
    for (int p = 1; p < Sequencer::patternsPerBank; ++p)
    {
        Sequencer::fillSlot (b, 0, p);
        bool same = true;
        for (int i = 0; i < Sequencer::numSteps; ++i)
            if (a[i].note != b[i].note)
                same = false;
        assert (! same);
    }

    Sequencer::Step rndA[Sequencer::maxSteps];
    Sequencer::Step rndB[Sequencer::maxSteps];
    Sequencer::fillRandom (rndA, Sequencer::numSteps, 0, false, 42u);
    Sequencer::fillRandom (rndB, Sequencer::numSteps, 0, false, 99u);
    int nNotes = 0, nRests = 0;
    bool sameSeed = true;
    for (int i = 0; i < Sequencer::numSteps; ++i)
    {
        if (rndA[i].note >= 0)
        {
            ++nNotes;
            assert (tew::inScale (rndA[i].note, 0, false));
            assert (rndA[i].note >= 24 && rndA[i].note <= 60);
        }
        else
            ++nRests;
        if (rndA[i].note != rndB[i].note)
            sameSeed = false;
    }
    assert (nNotes > 0);
    assert (nRests > 0);
    assert (! sameSeed);
    for (int i = Sequencer::numSteps; i < Sequencer::maxSteps; ++i)
        assert (rndA[i].note < 0);

    Sequencer::fillRandom (rndA, Sequencer::maxSteps, 9, true, 7u); // A minor
    int n32 = 0;
    for (int i = 0; i < Sequencer::maxSteps; ++i)
    {
        if (rndA[i].note < 0)
            continue;
        ++n32;
        assert (tew::inScale (rndA[i].note, 9, true));
    }
    assert (n32 > 0);

    const int nStop = seq.advance (1, 120.f, false, ev, 8);
    assert (nStop == 1);
    assert (! ev[0].on);
    assert (ev[0].note == 40);
    assert (seq.playhead() == -1);

    Sequencer wrap16;
    wrap16.prepare (44100.0);
    wrap16.loadAll (steps);
    wrap16.advance (1, 120.f, true, ev, 8);
    for (int i = 0; i < 15; ++i)
        wrap16.advance (stepSamples, 120.f, true, ev, 8);
    assert (wrap16.playhead() == 15);
    wrap16.advance (stepSamples, 120.f, true, ev, 8);
    assert (wrap16.playhead() == 0);

    Sequencer shortSeq;
    shortSeq.prepare (44100.0);
    shortSeq.loadAll (steps);
    shortSeq.setLength (5);
    assert (shortSeq.length() == 5);
    shortSeq.advance (1, 120.f, true, ev, 8);
    for (int i = 0; i < 4; ++i)
        shortSeq.advance (stepSamples, 120.f, true, ev, 8);
    assert (shortSeq.playhead() == 4);
    shortSeq.advance (stepSamples, 120.f, true, ev, 8);
    assert (shortSeq.playhead() == 0);

    Sequencer split5;
    split5.prepare (44100.0);
    split5.loadAll (steps);
    split5.setLength (5);
    split5.reshapeTo (Sequencer::maxSteps);
    assert (split5.length() == 10);
    split5.reshapeTo (Sequencer::numSteps);
    assert (split5.length() == 5);

    Sequencer split;
    split.prepare (44100.0);
    split.loadAll (steps);
    split.reshapeTo (Sequencer::maxSteps);
    assert (split.length() == Sequencer::maxSteps);
    assert (split.getStep (0).note == 36);
    assert (split.getStep (0).slide);
    assert (split.getStep (1).note == 36);
    assert (split.getStep (1).slide);
    assert (split.getStep (2).note == 40);
    assert (split.getStep (2).slide);
    assert (split.getStep (3).note == 40);
    assert (! split.getStep (3).slide);
    split.reshapeTo (Sequencer::numSteps);
    assert (split.length() == Sequencer::numSteps);
    assert (split.getStep (0).note == 36);
    assert (split.getStep (0).slide);
    assert (split.getStep (1).note == 40);
    assert (! split.getStep (1).slide);

    Sequencer split8;
    split8.prepare (44100.0);
    split8.loadAll (steps);
    split8.reshapeTo (8);
    assert (split8.length() == 8);
    assert (split8.getStep (0).note == 36);
    assert (! split8.getStep (0).slide);
    assert (split8.getStep (1).note < 0);
    assert (split8.getStep (8).note < 0);
    split8.reshapeTo (Sequencer::numSteps);
    assert (split8.length() == Sequencer::numSteps);
    assert (split8.getStep (0).note == 36);
    assert (split8.getStep (0).slide);
    assert (split8.getStep (1).note == 36);
    assert (! split8.getStep (1).slide);

    Sequencer split4;
    split4.prepare (44100.0);
    split4.loadAll (steps);
    split4.reshapeTo (4);
    assert (split4.length() == 4);
    assert (split4.getStep (0).note == 36);
    assert (split4.getStep (1).note < 0);

    Sequencer eightToFour;
    eightToFour.prepare (44100.0);
    eightToFour.loadAll (steps);
    eightToFour.reshapeTo (8);
    eightToFour.reshapeTo (4);
    assert (eightToFour.length() == 4);
    assert (eightToFour.getStep (0).note == 36);

    Sequencer wrap32;
    wrap32.prepare (44100.0);
    wrap32.loadAll (steps);
    wrap32.reshapeTo (Sequencer::maxSteps);
    wrap32.advance (1, 120.f, true, ev, 8);
    assert (wrap32.playhead() == 0);
    const int step32 = (int) std::ceil (44100.0 * 60.0 / 120.0 / 8.0);
    for (int i = 0; i < 16; ++i)
        wrap32.advance (step32, 120.f, true, ev, 8);
    assert (wrap32.playhead() == 16);

    Sequencer ppqSeq;
    ppqSeq.prepare (44100.0);
    ppqSeq.loadAll (steps);
    const int nPpq = ppqSeq.advance (1, 120.f, true, ev, 8, 1.0);
    assert (nPpq == 0); // step 4 is a rest in this pattern
    assert (ppqSeq.playhead() == 4);

    Sequencer ppqHold;
    ppqHold.prepare (44100.0);
    ppqHold.loadAll (steps);
    ppqHold.advance (512, 120.f, true, ev, 8, 0.0);
    assert (ppqHold.playhead() == 0);
    const double ppqNext = 512.0 * 120.0 / 60.0 / 44100.0;
    ppqHold.advance (512, 120.f, true, ev, 8, ppqNext);
    assert (ppqHold.playhead() == 0);

    Sequencer ppqSeek;
    ppqSeek.prepare (44100.0);
    ppqSeek.loadAll (steps);
    ppqSeek.advance (1, 120.f, true, ev, 8, 0.0);
    assert (ppqSeek.playhead() == 0);
    ppqSeek.advance (1, 120.f, true, ev, 8, 1.0);
    assert (ppqSeek.playhead() == 4);

    std::vector<tew::PatchParam> patchIn { { "cutoff", 1234.5f },
                                           { "seqBank", 2.f },
                                           { "seqPattern", 7.f },
                                           { "drive", 0.4f } };
    const auto patchXml = tew::writePatchXml (patchIn);
    assert (patchXml.find ("TEW03PATCH") != std::string::npos);
    assert (patchXml.find ("BANKS") == std::string::npos);
    assert (patchXml.find ("seqBank") == std::string::npos);
    assert (patchXml.find ("seqPattern") == std::string::npos);
    assert (patchXml.find ("cutoff") != std::string::npos);

    std::vector<tew::PatchParam> patchOut;
    assert (tew::readPatchXml (patchXml, patchOut));
    assert (patchOut.size() == 2);
    assert (patchOut[0].id == "cutoff");
    assert (std::abs (patchOut[0].value - 1234.5f) < 0.01f);
    assert (patchOut[1].id == "drive");
    assert (std::abs (patchOut[1].value - 0.4f) < 1e-5f);
    assert (! tew::readPatchXml ("<nope/>", patchOut));

    tew::Sequencer::Step banks[Sequencer::numBanks][Sequencer::patternsPerBank][Sequencer::maxSteps] {};
    for (int b = 0; b < Sequencer::numBanks; ++b)
        for (int p = 0; p < Sequencer::patternsPerBank; ++p)
            Sequencer::fillSlot (banks[b][p], b, p);
    banks[2][11][31] = { 48, true, true, true };

    int bankLens[Sequencer::numBanks][Sequencer::patternsPerBank];
    for (int b = 0; b < Sequencer::numBanks; ++b)
        for (int p = 0; p < Sequencer::patternsPerBank; ++p)
            bankLens[b][p] = Sequencer::numSteps;
    bankLens[2][11] = 7;

    const auto bankXml = tew::writeBankXml (banks, bankLens);
    assert (bankXml.find ("TEW03BANK") != std::string::npos);
    assert (bankXml.find ("seqBank") == std::string::npos);
    assert (bankXml.find ("len=\"7\"") != std::string::npos);

    tew::Sequencer::Step bankLoaded[Sequencer::numBanks][Sequencer::patternsPerBank][Sequencer::maxSteps];
    int loadedLens[Sequencer::numBanks][Sequencer::patternsPerBank];
    assert (tew::readBankXml (bankXml, bankLoaded, loadedLens));
    assert (bankLoaded[0][0][0].note == banks[0][0][0].note);
    assert (bankLoaded[2][11][31].note == 48);
    assert (bankLoaded[2][11][31].accent);
    assert (bankLoaded[2][11][31].slide);
    assert (bankLoaded[2][11][31].superSlide);
    assert (loadedLens[2][11] == 7);
    assert (loadedLens[0][0] == Sequencer::numSteps);
    assert (! tew::readBankXml (patchXml, bankLoaded));

    tew::Sequencer::Step oldBank[Sequencer::numBanks][Sequencer::patternsPerBank][Sequencer::maxSteps];
    int oldLens[Sequencer::numBanks][Sequencer::patternsPerBank];
    const char* oldXml = "<?xml version=\"1.0\"?><TEW03BANK><STEP b=\"0\" p=\"0\" i=\"0\" note=\"40\"/></TEW03BANK>";
    assert (tew::readBankXml (oldXml, oldBank, oldLens));
    assert (oldBank[0][0][0].note == 40);
    assert (oldLens[0][0] == Sequencer::numSteps);

    tew::LfoShape tri;
    tri.setTriangle();
    assert (std::abs (tri.lookup (0.f) - 0.f) < 1e-5f);
    assert (std::abs (tri.lookup (0.5f) - 1.f) < 1e-5f);
    assert (std::abs (tri.lookup (1.f) - 0.f) < 1e-5f);
    assert (std::abs (tri.lookup (1.25f) - 0.5f) < 1e-5f);

    tew::Lfo lfo;
    lfo.shape.setTriangle();
    lfo.prepare (100.0);
    lfo.retrigger();
    assert (std::abs (lfo.peek() - 0.f) < 1e-5f);
    // 1 Hz at 100 Hz sr = 0.01 phase per sample. 50 samples -> phase 0.5.
    float y = 0.f;
    for (int i = 0; i < 50; ++i)
        y = lfo.process (1.f, 0.f);
    assert (std::abs (y - 1.f) < 0.02f);
    lfo.retrigger();
    assert (std::abs (lfo.peek() - 0.f) < 1e-5f);
    assert (lfo.phase < 1.0e-6f);

    tew::LfoShape shapes[tew::numLfos];
    tew::defaultLfoShapes (shapes);
    shapes[1].setSawUp();
    std::vector<tew::PatchParam> withLfo { { "cutoff", 800.f } };
    const auto lfoXml = tew::writePatchXml (withLfo, shapes);
    assert (lfoXml.find ("<LFO i=\"0\"") != std::string::npos);
    assert (lfoXml.find ("<LFO i=\"1\"") != std::string::npos);
    assert (lfoXml.find ("<LFO i=\"3\"") != std::string::npos);
    tew::LfoShape lfoLoaded[tew::numLfos];
    std::vector<tew::PatchParam> lfoParams;
    assert (tew::readPatchXml (lfoXml, lfoParams, lfoLoaded));
    assert (lfoLoaded[0].presetIndex() == 0);
    assert (lfoLoaded[1].presetIndex() == 2);

    int orderIn[] = { 0, 1, 2 };
    const auto packed = tew::packFxOrder (orderIn, 3);
    int orderOut[tew::fxCount];
    assert (tew::unpackFxOrder (packed, orderOut) == 3);
    assert (orderOut[0] == 0 && orderOut[1] == 1 && orderOut[2] == 2);
    char orderBuf[32];
    tew::formatFxOrder (packed, orderBuf, 32);
    const auto fxXml = tew::writePatchXml (withLfo, shapes, orderBuf);
    assert (fxXml.find ("<FX order=\"0,1,2\"") != std::string::npos);
    assert (fxXml.find ("v=\"2\"") != std::string::npos);
    std::string fxOrd;
    tew::LfoShape fxShapes[tew::numLfos];
    std::vector<tew::PatchParam> fxParams;
    assert (tew::readPatchXml (fxXml, fxParams, fxShapes, &fxOrd));
    int parsed[tew::fxCount];
    assert (tew::parseFxOrder (fxOrd.c_str(), parsed) == 3);
    assert (parsed[0] == 0 && parsed[1] == 1 && parsed[2] == 2);
    assert (tew::parseFxOrder ("", parsed) == 0);
    int partial[tew::fxCount] {};
    partial[0] = 0;
    partial[1] = 1;
    assert (tew::completeFxOrder (partial, 2) == tew::fxCount);
    assert (partial[0] == 0 && partial[1] == 1 && partial[2] == 2);

    {
        const char* oldXml =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<TEW03PATCH>\n"
            "  <FX order=\"3,0,8\"/>\n"
            "</TEW03PATCH>\n";
        std::string oldOrd;
        tew::LfoShape oldShapes[tew::numLfos];
        std::vector<tew::PatchParam> oldParams;
        assert (tew::readPatchXml (oldXml, oldParams, oldShapes, &oldOrd));
        int remapped[tew::fxCount];
        assert (tew::parseFxOrder (oldOrd.c_str(), remapped) == 1);
        assert (remapped[0] == 0);
        int v1[tew::fxCount];
        assert (tew::parseFxOrderV1 ("3,1", v1) == 2);
        assert (v1[0] == 0 && v1[1] == 1);
        int full[tew::fxCount];
        assert (tew::parseFxOrderV1 ("0,1,2,3,4,5,6,7,8", full) == 5);
        assert (full[0] == 1 && full[1] == 2 && full[2] == 0 && full[3] == 3 && full[4] == 4);
        int late[tew::fxCount];
        assert (tew::parseFxOrderV1 ("0,6,7,8,5,4,3,2,1", late) == 5);
        assert (late[0] == 4 && late[1] == 3 && late[2] == 0 && late[3] == 2 && late[4] == 1);
    }

    {
        tew::Envelope env;
        env.prepare (44100.0);
        env.noteOn();
        const float attack0 = env.process();
        assert (attack0 > 0.f && attack0 < 1.f);
        float last = attack0;
        for (int i = 0; i < 80; ++i)
            last = env.process();
        assert (last > 0.9f);
        env.noteOff();
        const float rel0 = env.process();
        assert (rel0 > 0.5f);
        for (int i = 0; i < (int) (0.012f * 44100.f); ++i)
            last = env.process();
        assert (last < 0.01f);
    }

    {
        tew::DiodeLadderFilter diode;
        tew::MoogLadderFilter moog;
        tew::StateVariableFilter svf;
        diode.prepare (44100.0);
        moog.prepare (44100.0);
        svf.prepare (44100.0);
        diode.set (800.f, 0.3f);
        moog.set (800.f, 0.3f);
        svf.set (800.f, 0.3f);
        float d = 0.f, m = 0.f, s = 0.f;
        for (int i = 0; i < 64; ++i)
        {
            const float x = (i == 0) ? 1.f : 0.f;
            d = diode.process (x);
            m = moog.process (x);
            s = svf.process (x);
        }
        assert (std::isfinite (d) && std::isfinite (m) && std::isfinite (s));
        diode.reset();
        diode.set (800.f, 0.3f);
        assert (diode.process (0.f) == 0.f);

        diode.set (1200.f, 1.f);
        moog.set (1200.f, 1.f);
        svf.set (1200.f, 1.f);
        float peakD = 0.f, peakM = 0.f, peakS = 0.f;
        for (int i = 0; i < 4096; ++i)
        {
            const float x = (i & 32) ? 0.8f : -0.8f;
            const float yd = diode.process (x);
            const float ym = moog.process (x);
            const float ys = svf.process (x);
            assert (std::isfinite (yd) && std::isfinite (ym) && std::isfinite (ys));
            peakD = std::max (peakD, std::abs (yd));
            peakM = std::max (peakM, std::abs (ym));
            peakS = std::max (peakS, std::abs (ys));
        }
        assert (peakD < 20.f && peakM < 20.f && peakS < 20.f);
    }

    {
        const auto peak = tew::eqBiquad (tew::eqTypePeak, 44100.f, 1000.f, 0.7f, 6.f);
        tew::Biquad one[1] { peak };
        assert (tew::eqMagnitude (one, 1, 44100.f, 1000.f) > 1.5f);
        const auto off = tew::eqBiquad (tew::eqTypeOff, 44100.f, 1000.f, 0.7f, 6.f);
        tew::Biquad flat[1] { off };
        const float mag = tew::eqMagnitude (flat, 1, 44100.f, 1000.f);
        assert (mag > 0.99f && mag < 1.01f);
    }

    assert (! tew::versionNewer ("0.0.4", "0.0.4"));
    assert (! tew::versionNewer ("v0.0.4", "0.0.4"));
    assert (tew::versionNewer ("0.0.5", "0.0.4"));
    assert (tew::versionNewer ("v0.1.0", "0.0.9"));
    assert (! tew::versionNewer ("0.0.3", "0.0.4"));
    assert (! tew::versionNewer ("nope", "0.0.4"));
    assert (tew::versionNewer ("0.0.4.1", "0.0.4"));
    assert (tew::newestNewerTag ({ "v0.0.3", "0.0.5", "v0.1.0" }, "0.0.4") == "v0.1.0");
    assert (tew::newestNewerTag ({ "v0.0.4", "v0.0.3" }, "0.0.4").empty());

    assert (tew::factoryPatchCount == 40);
    assert (tew::factoryLegacyNameCount == tew::factoryPatchCount);
    for (int i = 0; i < tew::factoryFxParamCount; ++i)
        assert (tew::factoryFxParams[i].id != nullptr);
    assert (std::strcmp (tew::factoryCanonicalName ("01 Squelch"), "Squelch") == 0);
    assert (std::strcmp (tew::factoryCanonicalName ("31 Phaser Diet"), "Thin Lead") == 0);
    assert (std::strcmp (tew::factoryCanonicalName ("Squelch"), "Squelch") == 0);
    assert (std::strcmp (tew::factoryCanonicalName ("My Patch"), "My Patch") == 0);
    assert (std::strcmp (tew::factoryCategoryForName ("01 Squelch"), "Acid") == 0);

    {
        const char* names[tew::factoryPatchCount];
        for (int i = 0; i < tew::factoryPatchCount; ++i)
            names[i] = tew::factoryPatches[i].name;
        for (int i = 0; i < tew::factoryPatchCount; ++i)
            for (int j = i + 1; j < tew::factoryPatchCount; ++j)
                if (std::strcmp (names[j], names[i]) < 0)
                {
                    const char* tmp = names[i];
                    names[i] = names[j];
                    names[j] = tmp;
                }
        const char* firstAcid = nullptr;
        const char* lastAcid = nullptr;
        for (int i = 0; i < tew::factoryPatchCount; ++i)
        {
            if (std::strcmp (tew::factoryCategoryForName (names[i]), "Acid") == 0)
            {
                if (firstAcid == nullptr)
                    firstAcid = names[i];
                lastAcid = names[i];
            }
        }
        assert (std::strcmp (firstAcid, "Acid Choir") == 0);
        assert (std::strcmp (lastAcid, "Tick Loop") == 0);
        assert (std::strcmp (names[tew::stepPatchInCategory ("Squelch", names, tew::factoryPatchCount, 1)],
                             "Tick Loop") == 0);
        assert (std::strcmp (names[tew::stepPatchInCategory (lastAcid, names, tew::factoryPatchCount, 1)],
                             firstAcid) == 0);
        assert (std::strcmp (names[tew::stepPatchInCategory (firstAcid, names, tew::factoryPatchCount, -1)],
                             lastAcid) == 0);
        const char* trio[] = { "Squelch", "Scream", "Rubber" };
        assert (tew::stepPatchInCategory ("Scream", trio, 3, 1) == 1);
        assert (tew::stepPatchInCategory ("Init Patch", names, tew::factoryPatchCount, 1) == 0);
        assert (tew::stepPatchInCategory ("Init Patch", names, tew::factoryPatchCount, -1)
                == tew::factoryPatchCount - 1);
    }

    for (int i = 0; i < tew::factoryPatchCount; ++i)
    {
        const auto& v = tew::factoryPatches[i];
        assert (v.name != nullptr && v.name[0] != 0);
        assert (v.name[0] < '0' || v.name[0] > '9');
        assert (v.category != nullptr && v.category[0] != 0);
        assert (v.fxMask != 0 && v.fxOrder != nullptr);
        assert (v.filterType == 0.f || v.filterType == 1.f || v.filterType == 2.f);
        assert (v.cutoff >= 20.f && v.cutoff <= 8000.f);
        assert (v.resonance >= 0.f && v.resonance <= 1.f);
        assert (v.envMod >= 0.f && v.envMod <= 1.f);
        assert (v.decay >= 0.05f && v.decay <= 2.f);
        assert (v.accent >= 0.f && v.accent <= 1.f);
        assert (v.drive >= 0.f && v.drive <= 1.f);
        assert (v.nasty >= 0.f && v.nasty <= 1.f);
        assert (v.glide >= 0.f && v.glide <= 0.5f);
        assert (v.waveform == 0.f || v.waveform == 1.f);
        assert (v.gate >= 0.1f && v.gate <= 1.f);
        assert (v.swing >= 0.f && v.swing <= 0.6f);
        for (int j = 0; j < i; ++j)
            assert (std::strcmp (v.name, tew::factoryPatches[j].name) != 0);

        const auto xml = tew::factoryPatchXml (i);
        std::vector<tew::PatchParam> loaded;
        tew::LfoShape shapes[tew::numLfos];
        std::string fxOrd, cat;
        assert (tew::readPatchXml (xml, loaded, shapes, &fxOrd, &cat));
        assert (shapes[0].presetIndex() == 0);
        assert (cat == v.category);
        auto find = [&] (const char* id) {
            for (const auto& p : loaded)
                if (p.id == id)
                    return p.value;
            return -1.f;
        };
        assert (std::abs (find ("cutoff") - v.cutoff) < 1e-3f);
        assert (std::abs (find ("filterType") - v.filterType) < 1e-4f);
        assert (std::abs (find ("waveform") - v.waveform) < 1e-4f);
        assert (std::abs (find ("seqGate") - v.gate) < 1e-4f);
        assert (std::abs (find ("seqSwing") - v.swing) < 1e-4f);
        assert (find ("fxDstOn") == ((v.fxMask & tew::fxBit (0)) ? 1.f : 0.f));
        assert (find ("cutoffLfo") == 0.f);
        bool anyOn = false;
        for (int t = 0; t < tew::fxCount; ++t)
            if (find (ParamID::fxOnIds[t]) >= 0.5f)
                anyOn = true;
        assert (anyOn == (v.fxMask != 0));
    }

    const double straight = 44100.0 * 60.0 / 120.0 / 4.0;

    Sequencer::Step gateSteps[Sequencer::maxSteps];
    for (int i = 0; i < Sequencer::maxSteps; ++i)
        gateSteps[i] = { -1, false, false };
    gateSteps[0] = { 36, false, false };
    gateSteps[1] = { 40, false, false };

    Sequencer gateSeq;
    gateSeq.prepare (44100.0);
    gateSeq.loadAll (gateSteps);
    gateSeq.setGroove (0.5f, 0.f);
    SeqEvent gev[8];
    const int gn = gateSeq.advance (6000, 120.f, true, gev, 8);
    assert (gn == 3);
    assert (gev[0].on && gev[0].note == 36 && gev[0].offset == 0);
    assert (! gev[1].on && gev[1].note == 36);
    assert (std::abs (gev[1].offset - (int) std::ceil (straight * 0.5)) <= 1);
    assert (gev[2].on && gev[2].note == 40);
    assert (std::abs (gev[2].offset - (int) std::ceil (straight)) <= 1);

    Sequencer gate8;
    gate8.prepare (44100.0);
    gate8.loadAll (gateSteps);
    gate8.setGroove (0.5f, 0.f);
    gate8.setGrid (8);
    SeqEvent gev8[8];
    const int gn8 = gate8.advance (12000, 120.f, true, gev8, 8);
    assert (gn8 == 3);
    assert (gev8[0].on && gev8[0].note == 36 && gev8[0].offset == 0);
    assert (! gev8[1].on && gev8[1].note == 36);
    assert (std::abs (gev8[1].offset - (int) std::ceil (straight * 2.0 * 0.5)) <= 1);

    Sequencer::Step slideSteps[Sequencer::maxSteps];
    for (int i = 0; i < Sequencer::maxSteps; ++i)
        slideSteps[i] = { -1, false, false };
    slideSteps[0] = { 36, false, true };
    slideSteps[1] = { 40, false, false };

    Sequencer slideSeq;
    slideSeq.prepare (44100.0);
    slideSeq.loadAll (slideSteps);
    slideSeq.setGroove (0.5f, 0.f);
    SeqEvent slev[8];
    const int sln = slideSeq.advance (6000, 120.f, true, slev, 8);
    assert (sln == 3);
    assert (slev[0].on && slev[0].offset == 0);
    assert (slev[1].offset > 5000);
    assert (slev[1].on && slev[1].slide);
    assert (! slev[2].on);

    Sequencer::Step swingSteps[Sequencer::maxSteps];
    for (int i = 0; i < Sequencer::maxSteps; ++i)
        swingSteps[i] = { 36 + i, false, false };
    Sequencer swingSeq;
    swingSeq.prepare (44100.0);
    swingSeq.loadAll (swingSteps);
    swingSeq.setGroove (1.f, 0.5f);
    SeqEvent wev[8];
    const int wn = swingSeq.advance (12000, 120.f, true, wev, 8);
    int ons[3] = { -1, -1, -1 };
    int found = 0;
    for (int i = 0; i < wn; ++i)
        if (wev[i].on && found < 3)
            ons[found++] = wev[i].offset;
    assert (found == 3);
    assert (ons[0] == 0);
    assert (std::abs (ons[1] - (int) std::ceil (straight * 1.5)) <= 1);
    assert (std::abs (ons[2] - (int) std::ceil (straight * 2.0)) <= 1);

    assert (tew::compressorGainReductionDb (-6.f, -24.f, 1.f, 0.f) == 0.f);
    assert (tew::compressorGainReductionDb (-6.f, -24.f, 4.f, 0.f) > 10.f);
    assert (tew::compressorGainReductionDb (-30.f, -24.f, 4.f, 0.f) == 0.f);
    const float knee = tew::compressorGainReductionDb (-24.f, -24.f, 4.f, 6.f);
    assert (knee > 0.f && knee < 2.f);

    std::puts ("seq_check ok");
    return 0;
}
