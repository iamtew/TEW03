#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace tew
{

inline bool inScale (int note, int root, bool minor)
{
    const int pc = ((note % 12) - root + 12) % 12;
    if (minor)
        return pc == 0 || pc == 2 || pc == 3 || pc == 5 || pc == 7 || pc == 8 || pc == 10;
    return pc == 0 || pc == 2 || pc == 4 || pc == 5 || pc == 7 || pc == 9 || pc == 11;
}

struct SeqEvent
{
    int offset = 0;
    int note = 36;
    bool on = false;
    bool accent = false;
    bool slide = false;
};

// 16th-note grid. Slide on a step ties into the next (no gap, pitch ramps).
// Rest is note < 0. packed[] is the audio-thread copy; UI writes via setStep.
struct Sequencer
{
    static constexpr int numSteps = 16;  // default loop length (16ths)
    static constexpr int maxSteps = 32;  // 32nd grid splits each 16th into two cells
    static constexpr int restCode = 255; // packed note byte for a rest
    static constexpr int numBanks = 3;
    static constexpr int patternsPerBank = 12;
    static constexpr int keyMapBase = 24; // C1; E1 = bank 1 pattern 5

    static bool mapKeyToSlot (int note, int& bank, int& pat)
    {
        const int idx = note - keyMapBase;
        if (idx < 0 || idx >= numBanks * patternsPerBank)
            return false;
        bank = idx / patternsPerBank;
        pat = idx % patternsPerBank;
        return true;
    }

    struct Step
    {
        int note = 36; // < 0 is a rest
        bool accent = false;
        bool slide = false;
        bool superSlide = false; // slide that holds through rests
    };

    static uint32_t pack (Step s)
    {
        if (s.superSlide)
            s.slide = true;
        const uint32_t note = s.note < 0 ? (uint32_t) restCode
                                         : (uint32_t) std::clamp (s.note, 0, 127);
        return note
             | (s.accent     ? 0x100u : 0u)
             | (s.slide      ? 0x200u : 0u)
             | (s.superSlide ? 0x400u : 0u);
    }

    static Step unpack (uint32_t bits)
    {
        const int noteByte = (int) (bits & 0xffu);
        const bool super = (bits & 0x400u) != 0;
        return { noteByte == restCode ? -1 : noteByte,
                 (bits & 0x100u) != 0,
                 (bits & 0x200u) != 0 || super,
                 super };
    }

    static void fillDefault (Step out[maxSteps]) { fillSlot (out, 0, 0); }

    // 12 motifs × 3 roots (C2 / F2 / C3). Offsets from the bank root; -1 is a rest.
    static void fillSlot (Step out[maxSteps], int bank, int pat)
    {
        bank = std::clamp (bank, 0, numBanks - 1);
        pat = std::clamp (pat, 0, patternsPerBank - 1);

        static constexpr int8_t kMotif[patternsPerBank][numSteps] = {
            {  0,  0,  3,  0,  7, -1,  5,  3,  0, 12, 10,  7,  5, -1,  3,  0 },
            {  0, 12,  0, 12,  0, -1,  7, 12,  0, 12, 10,  7, -1,  5,  3,  0 },
            {  0, -1,  0, -1,  7, -1,  5, -1,  0, -1, 12, -1,  7, -1,  3,  0 },
            {  0,  1,  2,  3,  5,  7,  8, 10, 12, 10,  8,  7,  5,  3,  2,  0 },
            { 12, 10,  7,  5,  3,  0, -1,  0, 12,  7,  5,  3,  0, -1,  7,  0 },
            {  0,  7,  0,  7, 12,  7,  0, -1,  0,  7, 12,  7,  5,  7,  3,  0 },
            {  0,  0,  3,  3,  7,  7, 12, 12, 10, 10,  7,  7,  5,  5,  0,  0 },
            {  0,  3,  5,  7,  3, -1,  8,  7,  0, 12,  8,  7,  5, -1,  3,  0 },
            {  0,  7, -1, 12,  0,  7, -1, 12,  3,  7, -1, 10,  5,  7, -1,  0 },
            {  0,  0,  0,  3,  0,  0,  7,  0,  0,  0, 12,  0,  5,  0,  3,  0 },
            { 12,  7, 12, 10, 12, -1, 10,  7, 12,  7, 10,  5,  7, -1,  3, 12 },
            {  0, -1, -1,  7,  0, -1, 12, 10,  7, -1,  5,  3,  0, -1, -1,  0 },
        };
        static constexpr uint16_t kAccent[patternsPerBank] = {
            0x0101, 0x1111, 0x0055, 0x0001, 0x0101, 0x0145,
            0x1111, 0x0081, 0x00aa, 0x0041, 0x0111, 0x0049
        };
        static constexpr uint16_t kSlide[patternsPerBank] = {
            0x0408, 0x0002, 0x0000, 0x1554, 0x0004, 0x0022,
            0x5555, 0x0408, 0x0000, 0x0008, 0x0444, 0x00c0
        };
        static constexpr int kRoot[numBanks] = { 36, 41, 48 }; // C2, F2, C3

        const int root = kRoot[bank];
        const uint16_t acc = kAccent[pat];
        const uint16_t sld = kSlide[pat];
        for (int i = 0; i < numSteps; ++i)
        {
            const int off = kMotif[pat][i];
            out[i] = { off < 0 ? -1 : std::clamp (root + off, 24, 60),
                       (acc & (1u << i)) != 0,
                       (sld & (1u << i)) != 0 };
        }
        for (int i = numSteps; i < maxSteps; ++i)
            out[i] = { -1, false, false };
    }

    // Choice index 0..3 → 32 / 16 / 8 / 4. Anything else is 16ths.
    static int gridFromChoice (int index)
    {
        switch (index)
        {
            case 0:  return 32;
            case 2:  return 8;
            case 3:  return 4;
            default: return 16;
        }
    }

    static int clampGrid (int n)
    {
        return n == 32 || n == 8 || n == 4 ? n : 16;
    }

    static int clampLength (int n, int grid)
    {
        const int max = clampGrid (grid);
        return n < 1 ? 1 : (n > max ? max : n);
    }

    // Acid-biased random fill. Notes stay in key/scale, MIDI 24-60. Tail past `length` is rests.
    static void fillRandom (Step out[maxSteps], int length, int keyPc, bool minor, uint32_t seed)
    {
        const int len = clampLength (length, length > numSteps ? maxSteps : numSteps);
        keyPc = ((keyPc % 12) + 12) % 12;

        int pool[40];
        int nPool = 0;
        for (int note = 24; note <= 60; ++note)
            if (inScale (note, keyPc, minor))
                pool[nPool++] = note;

        for (int i = 0; i < maxSteps; ++i)
            out[i] = { -1, false, false, false };
        if (nPool == 0)
            return;

        uint32_t s = seed == 0 ? 1u : seed;
        auto next = [&] () { s = s * 1664525u + 1013904223u; return s; };
        auto dice = [&] (int n) { return n <= 0 ? 0 : (int) (next() % (uint32_t) n); };

        int rootIdx = 0;
        int best = 99;
        const int want = 36 + keyPc;
        for (int i = 0; i < nPool; ++i)
        {
            const int d = std::abs (pool[i] - want);
            if (d < best) { best = d; rootIdx = i; }
        }

        const int feel = dice (4); // 0 dense, 1 classic, 2 sparse, 3 ostinato
        const int hitPct = feel == 0 ? 75 : (feel == 2 ? 45 : 60);
        const bool ostinato = feel == 3;
        const bool sparse = feel == 2;
        bool cell[4];
        for (int i = 0; i < 4; ++i)
            cell[i] = dice (100) < (i == 0 ? 90 : hitPct);

        int pitchIdx = rootIdx;
        for (int i = 0; i < len; ++i)
        {
            bool hit = ostinato ? (cell[i % 4] && (i < len / 2 || dice (100) < 80))
                                : dice (100) < (len >= maxSteps ? hitPct - 10 : hitPct);
            if (! hit)
                continue;

            const int roll = dice (100);
            if (roll < 45)
                pitchIdx += dice (3) - 1;
            else if (roll < 65)
                pitchIdx += dice (2) == 0 ? -2 : 2;
            else if (roll < 80)
                pitchIdx += dice (2) == 0 ? -4 : 4; // ~fifth in scale degrees
            else
                pitchIdx += dice (2) == 0 ? -7 : 7; // octave hop
            pitchIdx = std::clamp (pitchIdx, 0, nPool - 1);

            const bool accent = (i % 4 == 0 && dice (100) < 55) || dice (100) < 12;
            out[i] = { pool[pitchIdx], accent, false, false };
        }

        int nNotes = 0;
        for (int i = 0; i < len; ++i)
            if (out[i].note >= 0)
                ++nNotes;
        if (nNotes == 0)
            out[0] = { pool[rootIdx], true, false, false };
        if (nNotes >= len)
            out[len / 2] = { -1, false, false, false };

        for (int i = 0; i < len; ++i)
        {
            const int nxt = (i + 1) % len;
            if (out[i].note < 0 || out[nxt].note < 0)
                continue;
            if (out[i].note != out[nxt].note && dice (100) < (sparse ? 55 : 30))
                out[i].slide = true;
            else if (out[i].note == out[nxt].note && dice (100) < 8)
                out[i].slide = true;
        }

        if (sparse && dice (100) < 40)
        {
            for (int i = 0; i < len - 2; ++i)
            {
                if (out[i].note >= 0 && out[i + 1].note < 0)
                {
                    out[i].slide = true;
                    out[i].superSlide = true;
                    break;
                }
            }
        }
    }

    Sequencer()
    {
        Step baked[maxSteps];
        fillDefault (baked);
        loadAll (baked);
    }

    void prepare (double sr) { sampleRate = sr; }

    void setStep (int i, Step s)
    {
        if (i < 0 || i >= maxSteps)
            return;
        packed[i].store (pack (s), std::memory_order_relaxed);
    }

    Step getStep (int i) const
    {
        if (i < 0 || i >= maxSteps)
            return {};
        return unpack (packed[i].load (std::memory_order_relaxed));
    }

    void loadAll (const Step in[maxSteps])
    {
        for (int i = 0; i < maxSteps; ++i)
            packed[i].store (pack (in[i]), std::memory_order_relaxed);
    }

    void loadPacked (const std::atomic<uint32_t>* src)
    {
        for (int i = 0; i < maxSteps; ++i)
            packed[i].store (src[i].load (std::memory_order_relaxed), std::memory_order_relaxed);
    }

    void storePacked (std::atomic<uint32_t>* dest) const
    {
        for (int i = 0; i < maxSteps; ++i)
            dest[i].store (packed[i].load (std::memory_order_relaxed), std::memory_order_relaxed);
    }

    void setKeyFilter (bool lock, int root, bool minor)
    {
        keyLock.store (lock, std::memory_order_relaxed);
        keyRoot.store (root, std::memory_order_relaxed);
        keyMinor.store (minor, std::memory_order_relaxed);
    }

    // Audio thread only. Gate is the hold fraction of a non-slide step (1 = full).
    // Swing delays offbeats: downbeats (even index) last (1+swing), odd steps (1-swing).
    // 32nd grid uses that same index pairing, so swing lands on 32nds.
    void setGroove (float gate01, float swing01)
    {
        gateHold = std::clamp (gate01, 0.1f, 1.f);
        swingAmt = std::clamp (swing01, 0.f, 0.6f);
    }

    // Step duration: 32 / 16 / 8 / 4. Does not change the note grid; reshapeTo does that.
    void setGrid (int noteLen)
    {
        gridNote.store (clampGrid (noteLen), std::memory_order_relaxed);
        setLength (lengthSteps.load (std::memory_order_relaxed));
    }

    // Loop length only. Clamped to the current grid (1–32 / 16 / 8 / 4).
    void setLength (int n)
    {
        const int len = clampLength (n, gridNote.load (std::memory_order_relaxed));
        lengthSteps.store (len, std::memory_order_relaxed);
        if (step >= len)
            step %= len;
    }

    // Split or merge cells so one column is one note of the target grid.
    // Refine: copy each cell k times and tie all but the last. Coarsen: take the
    // first of each group; slide/super-slide from the last. Last step scales with k.
    void reshapeTo (int n)
    {
        const int want = clampGrid (n);
        int haveGrid = gridNote.load (std::memory_order_relaxed);
        const int have = clampGrid (haveGrid);
        if (want == have)
            return;
        if (! gridNote.compare_exchange_strong (haveGrid, want, std::memory_order_relaxed))
            return;

        const int oldLen = lengthSteps.load (std::memory_order_relaxed);

        Step cur[maxSteps];
        for (int i = 0; i < maxSteps; ++i)
            cur[i] = unpack (packed[i].load (std::memory_order_relaxed));

        Step out[maxSteps];
        for (int i = 0; i < maxSteps; ++i)
            out[i] = { -1, false, false, false };

        int newLen;
        if (want > have)
        {
            const int k = want / have;
            for (int i = 0; i < have; ++i)
            {
                for (int j = 0; j < k; ++j)
                    out[i * k + j] = cur[i];
                if (out[i * k].note >= 0)
                    for (int j = 0; j < k - 1; ++j)
                        out[i * k + j].slide = true;
            }
            newLen = clampLength (oldLen * k, want);
        }
        else
        {
            const int k = have / want;
            for (int i = 0; i < want; ++i)
            {
                out[i] = cur[i * k];
                if (out[i].note >= 0)
                {
                    const Step last = cur[i * k + k - 1];
                    out[i].slide = last.slide;
                    out[i].superSlide = last.superSlide;
                    if (out[i].superSlide)
                        out[i].slide = true;
                }
            }
            newLen = clampLength ((oldLen + k - 1) / k, want);
        }

        loadAll (out);
        lengthSteps.store (newLen, std::memory_order_relaxed);
        if (step >= newLen)
            step %= newLen;
    }

    int length() const { return lengthSteps.load (std::memory_order_relaxed); }
    int playhead() const { return playheadIndex.load (std::memory_order_relaxed); }

    // Fills out[] with note edges inside this block. Returns how many.
    // hostPpq < 0: free-run from step 0. Else lock to that quarter-note position
    // (loop/locate). 0.2 beats of PPQ jump counts as a seek.
    int advance (int numSamples, float bpm, bool playing, SeqEvent* out, int maxEvents,
                 double hostPpq = -1.0)
    {
        if (! playing)
        {
            haveHostPpq = false;
            return stop (out, maxEvents);
        }

        // Knob range is 40-300. Host tempos can sit outside that, so only reject nonsense.
        bpm = std::clamp (bpm, 1.f, 999.f);
        const int len = std::max (1, lengthSteps.load (std::memory_order_relaxed));
        // Steps per quarter: noteLen / 4 (8, 4, 2, 1). Floor of 1 sample so a bad rate cannot spin.
        const double perBeat = (double) clampGrid (gridNote.load (std::memory_order_relaxed)) / 4.0;
        double stepSamples = sampleRate * 60.0 / (double) bpm / perBeat;
        if (stepSamples < 1.0)
            stepSamples = 1.0;

        const bool lock = hostPpq >= 0.0;
        bool snap = ! running;
        if (lock && haveHostPpq)
        {
            const double expected = lastHostPpq
                + (double) lastAdvanceSamples * (double) bpm / 60.0 / sampleRate;
            if (std::abs (hostPpq - expected) > 0.2)
                snap = true;
        }

        int produced = 0;
        if (snap)
        {
            if (gate && maxEvents > 0)
            {
                out[produced++] = { 0, lastNote, false, false, false };
                gate = false;
            }

            running = true;
            offPending = false;
            pendingSlide = false;
            pendingSuper = false;
            if (lock)
                snapToPpq (hostPpq, stepSamples, len, perBeat);
            else
            {
                step = 0;
                clock = 0.0;
                nextEdge = 0.0;
            }
        }
        else
            running = true;

        if (lock)
        {
            lastHostPpq = hostPpq;
            lastAdvanceSamples = numSamples;
            haveHostPpq = true;
        }
        else
            haveHostPpq = false;

        int consumed = 0;

        while (consumed < numSamples)
        {
            if (offPending && offEdge <= clock)
            {
                if (produced + 1 > maxEvents)
                {
                    clock += (double) (numSamples - consumed);
                    break;
                }

                if (gate)
                    out[produced++] = { consumed, lastNote, false, false, false };
                gate = false;
                offPending = false;
                continue;
            }

            if (nextEdge <= clock)
            {
                const Step s = unpack (packed[step].load (std::memory_order_relaxed));
                const bool rest = s.note < 0
                    || (keyLock.load (std::memory_order_relaxed)
                        && ! inScale (s.note,
                                      keyRoot.load (std::memory_order_relaxed),
                                      keyMinor.load (std::memory_order_relaxed)));
                const bool slideIn = pendingSlide && gate;
                const bool holdRest = rest && pendingSuper && gate;
                const int need = rest ? (holdRest ? 0 : (gate ? 1 : 0))
                                      : (gate ? 2 : 1);

                if (produced + need > maxEvents)
                {
                    clock += (double) (numSamples - consumed);
                    break;
                }

                playheadIndex.store (step, std::memory_order_relaxed);

                const double dur = stepDur (step, stepSamples);

                if (rest)
                {
                    if (! holdRest)
                    {
                        if (gate)
                            out[produced++] = { consumed, lastNote, false, false, false };
                        gate = false;
                        pendingSlide = false;
                        pendingSuper = false;
                    }
                    offPending = false;
                }
                else
                {
                    if (gate && ! slideIn)
                        out[produced++] = { consumed, lastNote, false, false, false };

                    out[produced++] = { consumed, s.note, true, s.accent, slideIn };

                    // Overlap: new note-on first, then old note-off. Voice ignores the off.
                    if (slideIn)
                        out[produced++] = { consumed, lastNote, false, false, false };

                    lastNote = s.note;
                    gate = true;
                    pendingSlide = s.slide;
                    pendingSuper = s.superSlide;

                    // Slide holds the whole step. A short gate releases inside this one.
                    offPending = false;
                    if (! s.slide && gateHold < 0.999f)
                    {
                        offPending = true;
                        offEdge = nextEdge + dur * (double) gateHold;
                    }
                }

                step = (step + 1) % len;
                nextEdge += dur;
                continue;
            }

            double edge = nextEdge;
            if (offPending && offEdge < edge)
                edge = offEdge;

            const int room = numSamples - consumed;
            int chunk = (int) std::ceil (edge - clock);
            if (chunk < 1)
                chunk = 1;
            chunk = std::min (chunk, room);

            clock += chunk;
            consumed += chunk;
        }

        return produced;
    }

private:
    int stop (SeqEvent* out, int maxEvents)
    {
        running = false;
        clock = 0.0;
        nextEdge = 0.0;
        offPending = false;
        pendingSlide = false;
        pendingSuper = false;
        playheadIndex.store (-1, std::memory_order_relaxed);

        if (! gate || maxEvents < 1)
        {
            gate = false;
            return 0;
        }

        gate = false;
        out[0] = { 0, lastNote, false, false, false };
        return 1;
    }

    void snapToPpq (double ppq, double stepSamples, int len, double perBeat)
    {
        double loopBeats = (double) len / perBeat;
        if (loopBeats < 1.0e-9)
            loopBeats = 1.0;
        double phase = std::fmod (ppq, loopBeats);
        if (phase < 0.0)
            phase += loopBeats;

        const double absStep = phase * perBeat;
        int idx = (int) std::floor (absStep + 1.0e-9);
        const double frac = absStep - std::floor (absStep);
        if (idx < 0)
            idx = 0;
        idx %= len;

        clock = 0.0;
        if (frac < 0.02)
        {
            step = idx;
            nextEdge = 0.0;
        }
        else
        {
            step = (idx + 1) % len;
            playheadIndex.store (idx, std::memory_order_relaxed);
            nextEdge = (1.0 - frac) * stepDur (idx, stepSamples);
        }
    }

    double stepDur (int index, double straight) const
    {
        const double scale = (index % 2) == 0 ? (1.0 + (double) swingAmt)
                                               : (1.0 - (double) swingAmt);
        const double dur = straight * scale;
        return dur < 1.0 ? 1.0 : dur;
    }

    std::atomic<uint32_t> packed[maxSteps] {};
    std::atomic<int> lengthSteps { numSteps };
    std::atomic<int> gridNote { 16 };
    std::atomic<int> playheadIndex { -1 };
    std::atomic<bool> keyLock { false };
    std::atomic<int> keyRoot { 0 };
    std::atomic<bool> keyMinor { false };
    double sampleRate = 44100.0;
    double clock = 0.0;
    double nextEdge = 0.0;
    double offEdge = 0.0;
    float gateHold = 1.f;
    float swingAmt = 0.f;
    int step = 0;
    int lastNote = 36;
    bool running = false;
    bool gate = false;
    bool offPending = false;
    bool pendingSlide = false;
    bool pendingSuper = false;
    bool haveHostPpq = false;
    double lastHostPpq = 0.0;
    int lastAdvanceSamples = 0;
};

} // namespace tew
