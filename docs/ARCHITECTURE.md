# Architecture

PluginProcessor owns:
- APVTS
- SynthEngine
- Sequencer
- MidiHandler (incoming pitch bend + keyboard notes)

Voice contains:
- Oscillator(s)
- Resonant filter
- One envelope (amp and filter share it)
- Accent + Glide state

Data flow (audio thread):

1. Host MIDI in  →  MidiHandler (pitch bend; Keyboard mode also notes)
2. Sequencer (if running) generates note / accent / slide events
3. Events → Voice (Standalone/Pattern) **and** → MIDI Output buffer. Keyboard+Run: seq MIDI out only; keys play the voice.
4. Voice: Osc → Drive gain → Filter (diode / Moog / SVF, env + accent) → Nasty mix → Amp Env → Output
5. Pre-FX parametric EQ (optional, default off) → FX chain (insert, user order) → Post-FX parametric EQ (optional, default off) → soft clip → master out

FX chain (Effects page):
- One instance each of distortion, compressor, delay, EQ, filter.
- Enable from the left rail; drag rows to reorder. Bypass is APVTS; order is `FX_ORDER` on `apvts.state` (also in `.tew3p`).
- Default all off. DSP is `juce::dsp` in `src/dsp/FxChain.h`, allocation-free after `prepareToPlay`.
- The insert Equalizer is the same 5-band parametric (`ParametricEq`) as Pre/Post, still reorderable in the chain. Pre/Post sit around the chain and are not reorderable.
- EQ page draws a post-FX FFT behind the response curve (`src/dsp/EqAnalyser.h`). Hop is 2048, lock-free double buffer.

Play modes (`playMode`):
- Keyboard: host MIDI notes play the voice. Run still clocks the sequencer for MIDI out and the playhead (in a DAW, host must also be playing).
- Standalone: loops the selected bank/pattern when Run is on. Follows host transport in a DAW. Hidden from the Play combo in a DAW (index still 1).
- Pattern: MIDI C1–B3 (24–59) maps chromatically onto the 3×12 bank. Hold plays that slot while Run is on; note-off of the current key stops. Unmapped notes are ignored. Uses host BPM when present, does not require host `isPlaying`.
- Grid Sync on + host playing: sequencer snaps to host PPQ (loop/locate). Off (default): BPM only, start at step 0. Pattern with the transport stopped still free-runs.
- Factory defaults: standalone app = Standalone + Run off; DAW = Pattern + Run on. Both LFO Sync on.

Pattern bank:
- 3 banks × 12 patterns stored as packed atomics (audio-thread safe) and in APVTS `BANKS` state.
- Live sequencer is the current slot. Edits dual-write. Slot switch copies packed steps only.

Patch vs bank files (message thread only):
- Patch (`.tew3p`) = APVTS knobs / play settings / LFO shapes / FX params + order. Never includes `BANKS`, `seqBank`, or `seqPattern`.
- Bank (`.tew3b`) = all 36 patterns. Never includes patch knobs.
- Library folder: `%APPDATA%/Stupid Audio/TEW03/Patches` and `.../Banks`.
- Factory patches (`Squelch`, `Scream`, … `Factory Floor`) are rewritten into Patches on startup. Defined in `FactoryPatches.h`. They set the voice knobs, filter Type, gate, swing, a category, and an effects chain. Old numbered factory files are deleted. A session that still stores `01 Squelch` remaps to `Squelch`. User-named files are left alone.
- Current names live as `PATCH_NAME` / `BANK_NAME` on `apvts.state` for DAW recall.
- Loading one library does not overwrite the other. `Init Patch` / `Init Bank` restore defaults / factory fills.

Four LFOs stack on the right of the editor. Shapes are editable breakpoints stored in `LFOS` on APVTS state (and in `.tew3p`). Rate / sync / mode / smooth / routing amounts are APVTS params. Each rotary (except BPM) can take one LFO plus a bipolar amount. Audio thread copies the published shape bank and runs the LFO per sample onto cutoff / resonance / envMod / drive / nasty / volume. Decay / accent / glide take the LFO at block rate.

Key design points:
- Sequencer is the primary performance engine (303-style).
- MIDI Output always mirrors what the sequencer (and/or incoming notes) is playing so the user can record the pattern into the DAW.
- Everything on the audio thread must be allocation-free and lock-free.
