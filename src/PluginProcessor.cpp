#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "midi/MidiHandler.h"
#include "parameters/FactoryPatches.h"

#include <cmath>
#include <cstring>

static_assert (tew::destCount == ParamID::destCount);

namespace
{
constexpr int kMaxEvents = 32;
constexpr int kPlayKeyboard = 0;
constexpr int kPlayStandalone = 1;
constexpr int kPlayPattern = 2;

const juce::Identifier kBanks { "BANKS" };
const juce::Identifier kBank { "BANK" };
const juce::Identifier kPattern { "PATTERN" };
const juce::Identifier kStep { "STEP" };
const juce::Identifier kIndex { "index" };
const juce::Identifier kNote { "note" };
const juce::Identifier kAccent { "accent" };
const juce::Identifier kSlide { "slide" };
const juce::Identifier kSuperSlide { "superSlide" };
const juce::Identifier kLength { "length" };
const juce::Identifier kPatchName { "PATCH_NAME" };
const juce::Identifier kBankName { "BANK_NAME" };
const juce::Identifier kLfos { "LFOS" };
const juce::Identifier kLfo { "LFO" };
const juce::Identifier kPt { "PT" };
const juce::Identifier kX { "x" };
const juce::Identifier kY { "y" };
const juce::Identifier kFxOrder { "FX_ORDER" };
const juce::Identifier kFxOrderVer { "FX_ORDER_VER" };
const juce::Identifier kPatchCat { "PATCH_CAT" };
constexpr const char* kInitPatch = "Init Patch";
constexpr const char* kInitBank = "Init Bank";
constexpr const char* kPatchExt = ".tew3p";
constexpr const char* kBankExt = ".tew3b";

juce::File libraryRoot()
{
    const auto appData = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
    auto neu = appData.getChildFile ("Stupid Audio").getChildFile ("TEW03");
    const auto old = appData.getChildFile ("Stupid Systems LLC").getChildFile ("TEW03");
    if (! neu.isDirectory() && old.isDirectory())
        old.copyDirectoryTo (neu);
    return neu;
}

juce::File ensureDir (juce::File dir)
{
    dir.createDirectory();
    return dir;
}

juce::StringArray listStemNames (const juce::File& dir, const char* wildcard)
{
    juce::StringArray names;
    if (! dir.isDirectory())
        return names;

    for (const auto& entry : juce::RangedDirectoryIterator (dir, false, wildcard))
        names.add (entry.getFile().getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

juce::String legalStem (const juce::String& name)
{
    auto stem = juce::File::createLegalFileName (name.trim());
    if (stem.endsWithIgnoreCase (kPatchExt))
        stem = stem.dropLastCharacters ((int) std::strlen (kPatchExt));
    if (stem.endsWithIgnoreCase (kBankExt))
        stem = stem.dropLastCharacters ((int) std::strlen (kBankExt));
    return stem;
}

bool writeText (const juce::File& dest, const std::string& text)
{
    dest.getParentDirectory().createDirectory();
    return dest.replaceWithText (text);
}

std::string readText (const juce::File& src)
{
    return src.loadFileAsString().toStdString();
}

std::string fxOrderXml (std::uint64_t packed)
{
    char buf[32];
    tew::formatFxOrder (packed, buf, (int) sizeof (buf));
    return buf;
}

tew::Sequencer::Step stepFromTree (const juce::ValueTree& t)
{
    return { (int) t.getProperty (kNote, 36),
             (bool) t.getProperty (kAccent, false),
             (bool) t.getProperty (kSlide, false),
             (bool) t.getProperty (kSuperSlide, false) };
}

juce::ValueTree makeStepTree (int index, tew::Sequencer::Step s)
{
    juce::ValueTree t (kStep);
    t.setProperty (kIndex, index, nullptr);
    t.setProperty (kNote, s.note, nullptr);
    t.setProperty (kAccent, s.accent, nullptr);
    t.setProperty (kSlide, s.slide, nullptr);
    t.setProperty (kSuperSlide, s.superSlide, nullptr);
    return t;
}

juce::ValueTree findChildByIndex (juce::ValueTree parent, const juce::Identifier& type, int index)
{
    for (int i = 0; i < parent.getNumChildren(); ++i)
    {
        auto child = parent.getChild (i);
        if (child.hasType (type) && (int) child.getProperty (kIndex, -1) == index)
            return child;
    }
    return {};
}

juce::ValueTree findStepChild (juce::ValueTree pattern, int index)
{
    return findChildByIndex (pattern, kStep, index);
}

bool slotHasNote (juce::ValueTree pattern)
{
    for (int i = 0; i < tew::Sequencer::maxSteps; ++i)
    {
        auto child = findStepChild (pattern, i);
        if (child.isValid() && (int) child.getProperty (kNote, -1) >= 0)
            return true;
    }
    return false;
}
} // namespace

void seedFactoryPatches();

TEW03AudioProcessor::TEW03AudioProcessor()
    : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    for (int b = 0; b < tew::Sequencer::numBanks; ++b)
        for (int p = 0; p < tew::Sequencer::patternsPerBank; ++p)
        {
            tew::Sequencer::Step slot[tew::Sequencer::maxSteps];
            tew::Sequencer::fillSlot (slot, b, p);
            for (int s = 0; s < tew::Sequencer::maxSteps; ++s)
                patterns[b][p][s].store (tew::Sequencer::pack (slot[s]), std::memory_order_relaxed);
            patternLen[b][p].store (tew::Sequencer::numSteps, std::memory_order_relaxed);
        }

    apvts.addParameterListener (ParamID::seqBank, this);
    apvts.addParameterListener (ParamID::seqPattern, this);
    loadBanksFromState();

    if (! apvts.state.hasProperty (kPatchName))
        apvts.state.setProperty (kPatchName, kInitPatch, nullptr);
    if (! apvts.state.hasProperty (kBankName))
        apvts.state.setProperty (kBankName, kInitBank, nullptr);

    resetLfoShapes();
    loadLfosFromState();
    loadFxOrderFromState();
    seedFactoryPatches();
    {
        const auto cur = apvts.state.getProperty (kPatchName, kInitPatch).toString();
        const auto canon = juce::String (tew::factoryCanonicalName (cur.toRawUTF8()));
        if (canon != cur)
            apvts.state.setProperty (kPatchName, canon, nullptr);
    }
}

TEW03AudioProcessor::~TEW03AudioProcessor()
{
    cancelPendingUpdate();
    apvts.removeParameterListener (ParamID::seqBank, this);
    apvts.removeParameterListener (ParamID::seqPattern, this);
}

float TEW03AudioProcessor::raw (const char* id) const
{
    return apvts.getRawParameterValue (id)->load();
}

float TEW03AudioProcessor::hostTempoBpm() const
{
    if (wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        return 0.f;

    if (auto* head = getPlayHead())
    {
        if (const auto pos = head->getPosition())
        {
            if (const auto bpm = pos->getBpm())
            {
                if (*bpm > 0.0)
                    return (float) *bpm;
            }
        }
    }

    return 0.f;
}

bool TEW03AudioProcessor::usesHostTempo() const
{
    return hostTempoBpm() > 0.f;
}

float TEW03AudioProcessor::tempoBpm() const
{
    // Standalone has no DAW clock. The Seq Tempo knob drives it.
    // A plugin follows the host BPM, and falls back to the knob if the host omits it.
    const float host = hostTempoBpm();
    return host > 0.f ? host : raw (ParamID::seqTempo);
}

int TEW03AudioProcessor::seqNoteLen() const
{
    return tew::Sequencer::gridFromChoice (juce::roundToInt (raw (ParamID::seqNoteLen)));
}

double TEW03AudioProcessor::hostPpqIfPlaying() const
{
    if (wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        return -1.0;

    if (auto* head = getPlayHead())
    {
        if (const auto pos = head->getPosition())
        {
            if (! pos->getIsPlaying())
                return -1.0;
            if (const auto ppq = pos->getPpqPosition())
                return *ppq;
        }
    }

    return -1.0;
}

bool TEW03AudioProcessor::patternShouldRun() const
{
    if (raw (ParamID::seqPlay) < 0.5f)
        return false;

    // Standalone, or a host that never handed us a playhead: Run is the clock.
    if (wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        return true;

    if (auto* head = getPlayHead())
    {
        if (const auto pos = head->getPosition())
            return pos->getIsPlaying();
    }

    return true;
}

std::atomic<uint32_t>* TEW03AudioProcessor::slotPacked (int bank, int pat)
{
    return patterns[bank][pat];
}

void TEW03AudioProcessor::loadLiveFromSlot()
{
    const int bank = currentBank();
    const int pat = currentPattern();
    const int grid = seqNoteLen();
    sequencer.loadPacked (slotPacked (bank, pat));
    sequencer.setGrid (grid);
    const int len = tew::Sequencer::clampLength (
        patternLen[bank][pat].load (std::memory_order_relaxed), grid);
    patternLen[bank][pat].store (len, std::memory_order_relaxed);
    sequencer.setLength (len);
}

void TEW03AudioProcessor::storeLiveToSlot()
{
    sequencer.storePacked (slotPacked (currentBank(), currentPattern()));
}

void TEW03AudioProcessor::selectSlot (int bank, int pat)
{
    bank = juce::jlimit (0, tew::Sequencer::numBanks - 1, bank);
    pat = juce::jlimit (0, tew::Sequencer::patternsPerBank - 1, pat);
    if (bank == currentBank() && pat == currentPattern())
        return;

    storeLiveToSlot();
    curBank.store (bank, std::memory_order_relaxed);
    curPattern.store (pat, std::memory_order_relaxed);
    loadLiveFromSlot();
    triggerAsyncUpdate();
}

void TEW03AudioProcessor::writeSlotToParams()
{
    auto setInt = [this] (const char* id, int shown)
    {
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
        if (param == nullptr)
            return;
        const int cur = juce::roundToInt (param->convertFrom0to1 (param->getValue()));
        if (cur == shown)
            return;
        param->setValueNotifyingHost (param->convertTo0to1 ((float) shown));
    };
    setInt (ParamID::seqBank, currentBank());
    setInt (ParamID::seqPattern, currentPattern());
}

void TEW03AudioProcessor::handleAsyncUpdate()
{
    writeSlotToParams();
}

void TEW03AudioProcessor::parameterChanged (const juce::String& parameterID, float)
{
    if (parameterID != ParamID::seqBank && parameterID != ParamID::seqPattern)
        return;

    selectSlot ((int) raw (ParamID::seqBank),
                (int) raw (ParamID::seqPattern));
}

void TEW03AudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    sequencer.prepare (sampleRate);
    for (int i = 0; i < tew::numLfos; ++i)
        lfo[i].prepare (sampleRate);
    const int ch = getTotalNumOutputChannels();
    preEq.prepare (sampleRate, samplesPerBlock, ch);
    fx.prepare (sampleRate, samplesPerBlock, ch);
    postEq.prepare (sampleRate, samplesPerBlock, ch);
    eqScope.prepare (sampleRate);
    outMeter.prepare (sampleRate);
}

void TEW03AudioProcessor::releaseResources() {}

bool TEW03AudioProcessor::handleKeyTriggers (const juce::MidiBuffer& midi)
{
    int held = heldKey.load (std::memory_order_relaxed);

    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn() && msg.getFloatVelocity() > 0.f)
        {
            int bank = 0, pat = 0;
            if (! tew::Sequencer::mapKeyToSlot (msg.getNoteNumber(), bank, pat))
                continue;
            held = msg.getNoteNumber();
            selectSlot (bank, pat);
        }
        else if (msg.isNoteOff() || (msg.isNoteOn() && msg.getFloatVelocity() <= 0.f))
        {
            if (msg.getNoteNumber() == held)
                held = -1;
        }
    }

    heldKey.store (held, std::memory_order_relaxed);
    return held >= 0;
}

void TEW03AudioProcessor::applyKeyboardNotes (const juce::MidiBuffer& midi)
{
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())
        {
            retriggerLfos();
            keyboardSounding.store (true, std::memory_order_relaxed);
        }
        else if (msg.isNoteOff())
            keyboardSounding.store (false, std::memory_order_relaxed);
    }

    tew::MidiHandler::applyNotes (midi, engine.getVoice());
}

void TEW03AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    tew::VoiceMod mod;
    fillVoiceMod (mod);

    float peekY[tew::numLfos];
    for (int i = 0; i < tew::numLfos; ++i)
        peekY[i] = lfo[i].peek();

    const float decayNow = tew::destFrom01 (tew::destDecay, mod.sample01 (tew::destDecay, peekY));
    const float accentNow = tew::destFrom01 (tew::destAccent, mod.sample01 (tew::destAccent, peekY));
    const float glideNow = tew::destFrom01 (tew::destGlide, mod.sample01 (tew::destGlide, peekY));

    engine.setTone (decayNow,
                    accentNow,
                    glideNow,
                    raw (ParamID::volume),
                    raw (ParamID::waveform) >= 0.5f);
    engine.setFilter (raw (ParamID::cutoff),
                      raw (ParamID::resonance),
                      raw (ParamID::drive),
                      raw (ParamID::envMod),
                      raw (ParamID::nasty),
                      juce::roundToInt (raw (ParamID::filterType)));

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    // Wheel still works while the sequencer owns the notes.
    tew::MidiHandler::applyPitchBend (midi, engine.getVoice());

    sequencer.setGrid (seqNoteLen());
    sequencer.setGroove (raw (ParamID::seqGate), raw (ParamID::seqSwing));
    sequencer.setKeyFilter (raw (ParamID::seqKeyLock) >= 0.5f,
                            juce::roundToInt (raw (ParamID::seqKey)),
                            juce::roundToInt (raw (ParamID::seqScale)) == 1);

    const int mode = juce::roundToInt (raw (ParamID::playMode));
    const float bpm = tempoBpm();

    if (mode != kPlayPattern)
        heldKey.store (-1, std::memory_order_relaxed);
    if (mode != kPlayKeyboard)
        keyboardSounding.store (false, std::memory_order_relaxed);

    bool playing = false;
    if (mode == kPlayStandalone || mode == kPlayKeyboard)
        playing = patternShouldRun();
    else if (mode == kPlayPattern)
        playing = handleKeyTriggers (midi) && raw (ParamID::seqPlay) >= 0.5f;

    if (mode != kPlayKeyboard)
        midi.clear();
    else if (playing)
        applyKeyboardNotes (midi);

    auto render = [this, &buffer, &mod] (int start, int n)
    {
        engine.render (buffer, start, n, &mod);
        for (int i = 0; i < tew::numLfos; ++i)
        {
            lfoPhaseUi[i].store (lfo[i].phase, std::memory_order_relaxed);
            lfoOutUi[i].store (lfo[i].peek(), std::memory_order_relaxed);
        }
    };

    const float* lfoPeek = peekY;
    auto processInserts = [this, &buffer, bpm, lfoPeek] ()
    {
        tew::EqBandParam bands[tew::eqBandCount];
        tew::readEqBands (apvts, false, bands);
        preEq.process (buffer, tew::eqEnabled (apvts, false), bands);
        fx.process (buffer, bpm, apvts, fxOrder.load (std::memory_order_relaxed), lfoPeek);
        tew::readEqBands (apvts, true, bands);
        postEq.process (buffer, tew::eqEnabled (apvts, true), bands);
        // Catch overs only. Voice tanh stays inside ±1, so clean patches pass.
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            auto* s = buffer.getWritePointer (ch);
            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                const float x = s[i];
                const float a = std::abs (x);
                if (a <= 1.f)
                    continue;
                const float knee = 1.f + 0.05f * std::tanh ((a - 1.f) / 0.05f);
                s[i] = x < 0.f ? -knee : knee;
            }
        }
        eqScope.push (buffer);
        outMeter.push (buffer);
    };

    if (! playing)
    {
        tew::SeqEvent stopped[1];
        const int nStop = sequencer.advance (numSamples, bpm, false, stopped, 1, -1.0);
        for (int i = 0; i < nStop; ++i)
        {
            midi.addEvent (juce::MidiMessage::noteOff (1, stopped[i].note), stopped[i].offset);
            engine.getVoice().noteOff (stopped[i].note);
        }

        if (mode == kPlayKeyboard)
            applyKeyboardNotes (midi);
        render (0, numSamples);
        processInserts();
        return;
    }

    tew::SeqEvent events[kMaxEvents];
    const double hostPpq = raw (ParamID::seqGridSync) >= 0.5f ? hostPpqIfPlaying() : -1.0;
    const int nEvents = sequencer.advance (numSamples, bpm, true, events, kMaxEvents,
                                           hostPpq);

    int rendered = 0;
    for (int i = 0; i < nEvents; ++i)
    {
        const int at = events[i].offset;
        if (at > rendered)
        {
            render (rendered, at - rendered);
            rendered = at;
        }

        if (events[i].on)
        {
            const auto velocity = events[i].accent ? (juce::uint8) 127 : (juce::uint8) 100;
            midi.addEvent (juce::MidiMessage::noteOn (1, events[i].note, velocity), at);
            if (mode != kPlayKeyboard)
            {
                retriggerLfos();
                engine.getVoice().noteOn (events[i].note, events[i].accent, events[i].slide);
            }
        }
        else
        {
            midi.addEvent (juce::MidiMessage::noteOff (1, events[i].note), at);
            if (mode != kPlayKeyboard)
                engine.getVoice().noteOff (events[i].note);
        }
    }

    if (rendered < numSamples)
        render (rendered, numSamples - rendered);

    processInserts();
}

juce::AudioProcessorEditor* TEW03AudioProcessor::createEditor()
{
    return new TEW03AudioProcessorEditor (*this);
}

void TEW03AudioProcessor::resetLfoShapes()
{
    for (int i = 0; i < tew::numLfos; ++i)
        uiLfo[i].setTriangle();
    publishLfoShapes();
}

void TEW03AudioProcessor::publishLfoShapes()
{
    const int cur = lfoPublished.load (std::memory_order_relaxed);
    const int w = 1 - juce::jlimit (0, 1, cur);
    for (int i = 0; i < tew::numLfos; ++i)
        lfoBank[w][i] = uiLfo[i];
    lfoPublished.store (w, std::memory_order_release);
}

void TEW03AudioProcessor::setLfoShape (int index, const tew::LfoShape& shape)
{
    if (index < 0 || index >= tew::numLfos)
        return;
    uiLfo[index] = shape;
    if (uiLfo[index].n < 2)
        uiLfo[index].setTriangle();
    publishLfoShapes();
}

tew::LfoShape TEW03AudioProcessor::getLfoShape (int index) const
{
    if (index < 0 || index >= tew::numLfos)
        return {};
    return uiLfo[index];
}

float TEW03AudioProcessor::lfoPhase (int index) const
{
    if (index < 0 || index >= tew::numLfos)
        return 0.f;
    return lfoPhaseUi[index].load (std::memory_order_relaxed);
}

float TEW03AudioProcessor::lfoOut (int index) const
{
    if (index < 0 || index >= tew::numLfos)
        return 0.5f;
    return lfoOutUi[index].load (std::memory_order_relaxed);
}

bool TEW03AudioProcessor::lfoPlayheadOn() const
{
    const int mode = juce::roundToInt (raw (ParamID::playMode));
    if (mode == kPlayStandalone)
        return patternShouldRun();
    if (mode == kPlayPattern)
        return raw (ParamID::seqPlay) >= 0.5f && heldKey.load (std::memory_order_relaxed) >= 0;
    return keyboardSounding.load (std::memory_order_relaxed);
}

float TEW03AudioProcessor::lfoRateHz (int index) const
{
    if (raw (ParamID::lfoSyncIds[index]) >= 0.5f)
        return tew::syncedHz (tempoBpm(), juce::roundToInt (raw (ParamID::lfoDivIds[index])));
    return raw (ParamID::lfoRateIds[index]);
}

void TEW03AudioProcessor::retriggerLfos()
{
    for (int i = 0; i < tew::numLfos; ++i)
        if (raw (ParamID::lfoModeIds[i]) >= 0.5f)
            lfo[i].retrigger();
}

void TEW03AudioProcessor::fillVoiceMod (tew::VoiceMod& mod)
{
    const int pub = lfoPublished.load (std::memory_order_acquire);
    if (pub != lfoSeen && pub >= 0 && pub < 2)
    {
        for (int i = 0; i < tew::numLfos; ++i)
            lfo[i].shape = lfoBank[pub][i];
        lfoSeen = pub;
    }

    for (int i = 0; i < tew::numLfos; ++i)
    {
        mod.lfo[i] = &lfo[i];
        mod.rateHz[i] = lfoRateHz (i);
        mod.smooth[i] = raw (ParamID::lfoSmoothIds[i]);
    }

    for (int d = 0; d < tew::destCount; ++d)
    {
        mod.src[d] = juce::roundToInt (raw (ParamID::destLfoIds[d]));
        mod.amt[d] = raw (ParamID::destAmtIds[d]);
        mod.base01[d] = tew::destTo01 (d, raw (ParamID::destIds[d]));
    }
}

void TEW03AudioProcessor::writeLfosToState()
{
    auto root = apvts.state;
    auto lfos = root.getChildWithName (kLfos);
    if (! lfos.isValid())
    {
        lfos = juce::ValueTree (kLfos);
        root.appendChild (lfos, nullptr);
    }

    for (int i = lfos.getNumChildren(); --i >= 0;)
        lfos.removeChild (i, nullptr);

    for (int i = 0; i < tew::numLfos; ++i)
    {
        juce::ValueTree t (kLfo);
        t.setProperty (kIndex, i, nullptr);
        const auto& s = uiLfo[i];
        for (int p = 0; p < s.n; ++p)
        {
            juce::ValueTree pt (kPt);
            pt.setProperty (kX, s.x[p], nullptr);
            pt.setProperty (kY, s.y[p], nullptr);
            t.appendChild (pt, nullptr);
        }
        lfos.appendChild (t, nullptr);
    }
}

void TEW03AudioProcessor::loadLfosFromState()
{
    tew::defaultLfoShapes (uiLfo);
    auto lfos = apvts.state.getChildWithName (kLfos);
    if (lfos.isValid())
    {
        for (int c = 0; c < lfos.getNumChildren(); ++c)
        {
            auto t = lfos.getChild (c);
            if (! t.hasType (kLfo))
                continue;
            const int i = (int) t.getProperty (kIndex, -1);
            if (i < 0 || i >= tew::numLfos)
                continue;
            uiLfo[i].clear();
            for (int p = 0; p < t.getNumChildren() && uiLfo[i].n < tew::lfoMaxPoints; ++p)
            {
                auto pt = t.getChild (p);
                if (! pt.hasType (kPt))
                    continue;
                uiLfo[i].add ((float) pt.getProperty (kX, 0.f),
                              (float) pt.getProperty (kY, 0.f));
            }
            if (uiLfo[i].n < 2)
                uiLfo[i].setTriangle();
        }
    }
    publishLfoShapes();
}

void TEW03AudioProcessor::publishFxOrder (const int* types, int n)
{
    int buf[tew::fxCount];
    int m = 0;
    if (types == nullptr || n <= 0)
        m = tew::fillDefaultFxOrder (buf);
    else
    {
        m = n > tew::fxCount ? tew::fxCount : n;
        for (int i = 0; i < m; ++i)
            buf[i] = types[i];
        m = tew::completeFxOrder (buf, m);
    }
    const auto packed = tew::packFxOrder (buf, m);
    fxOrder.store (packed, std::memory_order_relaxed);
    char str[32];
    tew::formatFxOrder (packed, str, (int) sizeof (str));
    apvts.state.setProperty (kFxOrder, juce::String (str), nullptr);
    apvts.state.setProperty (kFxOrderVer, ParamID::fxOrderVer, nullptr);
}

void TEW03AudioProcessor::writeFxOrderToState()
{
    char buf[32];
    tew::formatFxOrder (fxOrder.load (std::memory_order_relaxed), buf, (int) sizeof (buf));
    apvts.state.setProperty (kFxOrder, juce::String (buf), nullptr);
    apvts.state.setProperty (kFxOrderVer, ParamID::fxOrderVer, nullptr);
}

void TEW03AudioProcessor::loadFxOrderFromState()
{
    const auto s = apvts.state.getProperty (kFxOrder, "").toString();
    const int ver = (int) apvts.state.getProperty (kFxOrderVer, 1);
    int types[tew::fxCount];
    int n = tew::parseLoadedFxOrder (s.toRawUTF8(), ver, types);
    n = tew::completeFxOrder (types, n);
    fxOrder.store (tew::packFxOrder (types, n), std::memory_order_relaxed);
    if (ver < ParamID::fxOrderVer)
        writeFxOrderToState();
}

void TEW03AudioProcessor::getFxOrder (int* types, int& n) const
{
    n = tew::unpackFxOrder (fxOrder.load (std::memory_order_relaxed), types);
    n = tew::completeFxOrder (types, n);
}

void TEW03AudioProcessor::setFxEnabled (int type, bool on)
{
    if (type < 0 || type >= tew::fxCount)
        return;
    if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamID::fxOnIds[type])))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (on ? 1.f : 0.f);
        param->endChangeGesture();
    }
}

void TEW03AudioProcessor::moveFx (int fromType, int beforeType)
{
    if (fromType < 0 || fromType >= tew::fxCount || fromType == beforeType)
        return;
    int types[tew::fxCount];
    int n = 0;
    getFxOrder (types, n);
    int tmp[tew::fxCount];
    int m = 0;
    bool inserted = false;
    for (int i = 0; i < n; ++i)
    {
        if (types[i] == fromType)
            continue;
        if (types[i] == beforeType && ! inserted)
        {
            tmp[m++] = fromType;
            inserted = true;
        }
        tmp[m++] = types[i];
    }
    if (! inserted)
        tmp[m++] = fromType;
    publishFxOrder (tmp, m);
}

double TEW03AudioProcessor::getTailLengthSeconds() const
{
    if (raw (ParamID::fxOnIds[8]) >= 0.5f)
        return 4.0;
    if (raw (ParamID::fxOnIds[2]) >= 0.5f)
        return 2.0;
    return 0.0;
}

void TEW03AudioProcessor::loadBanksFromState()
{
    auto root = apvts.state;
    auto banks = root.getChildWithName (kBanks);
    const auto oldPattern = root.getChildWithName (kPattern);

    if (! banks.isValid())
    {
        banks = juce::ValueTree (kBanks);
        root.appendChild (banks, nullptr);
    }

    tew::Sequencer::Step factory[tew::Sequencer::maxSteps];

    for (int b = 0; b < tew::Sequencer::numBanks; ++b)
    {
        auto bankTree = findChildByIndex (banks, kBank, b);
        if (! bankTree.isValid())
        {
            bankTree = juce::ValueTree (kBank);
            bankTree.setProperty (kIndex, b, nullptr);
            banks.appendChild (bankTree, nullptr);
        }

        for (int p = 0; p < tew::Sequencer::patternsPerBank; ++p)
        {
            auto patTree = findChildByIndex (bankTree, kPattern, p);
            if (! patTree.isValid())
            {
                patTree = juce::ValueTree (kPattern);
                patTree.setProperty (kIndex, p, nullptr);
                bankTree.appendChild (patTree, nullptr);
            }

            tew::Sequencer::fillSlot (factory, b, p);
            const bool migrate = (b == 0 && p == 0 && oldPattern.isValid());
            const bool useFactory = ! migrate && ! slotHasNote (patTree);
            const auto src = migrate ? oldPattern : patTree;

            for (int i = 0; i < tew::Sequencer::maxSteps; ++i)
            {
                auto child = findStepChild (src, i);
                const auto step = (! useFactory && child.isValid()) ? stepFromTree (child) : factory[i];
                auto dest = findStepChild (patTree, i);
                if (! dest.isValid())
                    patTree.appendChild (makeStepTree (i, step), nullptr);
                else if (migrate || useFactory)
                {
                    dest.setProperty (kNote, step.note, nullptr);
                    dest.setProperty (kAccent, step.accent, nullptr);
                    dest.setProperty (kSlide, step.slide, nullptr);
                    dest.setProperty (kSuperSlide, step.superSlide, nullptr);
                }
                patterns[b][p][i].store (tew::Sequencer::pack (step), std::memory_order_relaxed);
            }

            const int len = tew::Sequencer::clampLength (
                (int) patTree.getProperty (kLength, tew::Sequencer::numSteps),
                tew::Sequencer::maxSteps);
            patternLen[b][p].store (len, std::memory_order_relaxed);
            if (! patTree.hasProperty (kLength))
                patTree.setProperty (kLength, tew::Sequencer::numSteps, nullptr);
        }
    }

    if (oldPattern.isValid())
        root.removeChild (oldPattern, nullptr);

    curBank.store (juce::jlimit (0, tew::Sequencer::numBanks - 1,
                                 (int) raw (ParamID::seqBank)),
                   std::memory_order_relaxed);
    curPattern.store (juce::jlimit (0, tew::Sequencer::patternsPerBank - 1,
                                    (int) raw (ParamID::seqPattern)),
                     std::memory_order_relaxed);
    loadLiveFromSlot();
}

void TEW03AudioProcessor::writeBanksToState()
{
    storeLiveToSlot();

    auto banks = apvts.state.getChildWithName (kBanks);
    if (! banks.isValid())
    {
        banks = juce::ValueTree (kBanks);
        apvts.state.appendChild (banks, nullptr);
    }

    for (int b = 0; b < tew::Sequencer::numBanks; ++b)
    {
        auto bankTree = findChildByIndex (banks, kBank, b);
        if (! bankTree.isValid())
        {
            bankTree = juce::ValueTree (kBank);
            bankTree.setProperty (kIndex, b, nullptr);
            banks.appendChild (bankTree, nullptr);
        }

        for (int p = 0; p < tew::Sequencer::patternsPerBank; ++p)
        {
            auto patTree = findChildByIndex (bankTree, kPattern, p);
            if (! patTree.isValid())
            {
                patTree = juce::ValueTree (kPattern);
                patTree.setProperty (kIndex, p, nullptr);
                bankTree.appendChild (patTree, nullptr);
            }

            for (int i = 0; i < tew::Sequencer::maxSteps; ++i)
            {
                const auto step = tew::Sequencer::unpack (
                    patterns[b][p][i].load (std::memory_order_relaxed));
                auto child = findStepChild (patTree, i);
                if (! child.isValid())
                    patTree.appendChild (makeStepTree (i, step), nullptr);
                else
                {
                    child.setProperty (kNote, step.note, nullptr);
                    child.setProperty (kAccent, step.accent, nullptr);
                    child.setProperty (kSlide, step.slide, nullptr);
                    child.setProperty (kSuperSlide, step.superSlide, nullptr);
                }
            }
            patTree.setProperty (kLength,
                                 patternLen[b][p].load (std::memory_order_relaxed),
                                 nullptr);
        }
    }
}

void TEW03AudioProcessor::writeStepToState (int bank, int pat, int index, tew::Sequencer::Step step)
{
    auto banks = apvts.state.getChildWithName (kBanks);
    if (! banks.isValid())
    {
        writeBanksToState();
        banks = apvts.state.getChildWithName (kBanks);
    }

    auto bankTree = findChildByIndex (banks, kBank, bank);
    auto patTree = bankTree.isValid() ? findChildByIndex (bankTree, kPattern, pat) : juce::ValueTree();
    if (! patTree.isValid())
    {
        writeBanksToState();
        return;
    }

    auto child = findStepChild (patTree, index);
    if (! child.isValid())
    {
        patTree.appendChild (makeStepTree (index, step), nullptr);
        return;
    }

    child.setProperty (kNote, step.note, nullptr);
    child.setProperty (kAccent, step.accent, nullptr);
    child.setProperty (kSlide, step.slide, nullptr);
    child.setProperty (kSuperSlide, step.superSlide, nullptr);
}

void TEW03AudioProcessor::writeLengthToState (int bank, int pat, int len)
{
    auto banks = apvts.state.getChildWithName (kBanks);
    auto bankTree = banks.isValid() ? findChildByIndex (banks, kBank, bank) : juce::ValueTree();
    auto patTree = bankTree.isValid() ? findChildByIndex (bankTree, kPattern, pat) : juce::ValueTree();
    if (! patTree.isValid())
        return;
    patTree.setProperty (kLength, len, nullptr);
}

void TEW03AudioProcessor::setPatternStep (int index, tew::Sequencer::Step step)
{
    sequencer.setStep (index, step);
    const int bank = currentBank();
    const int pat = currentPattern();
    patterns[bank][pat][index].store (tew::Sequencer::pack (step), std::memory_order_relaxed);
    writeStepToState (bank, pat, index, step);
    if (index >= sequencer.length())
        setCurrentLength (index + 1);
}

void TEW03AudioProcessor::setCurrentLength (int n)
{
    sequencer.setGrid (seqNoteLen());
    sequencer.setLength (n);
    const int len = sequencer.length();
    const int bank = currentBank();
    const int pat = currentPattern();
    patternLen[bank][pat].store (len, std::memory_order_relaxed);
    writeLengthToState (bank, pat, len);
}

int TEW03AudioProcessor::currentLength() const
{
    return sequencer.length();
}

void TEW03AudioProcessor::applyCurrentPattern (const tew::Sequencer::Step src[tew::Sequencer::maxSteps])
{
    const int bank = currentBank();
    const int pat = currentPattern();
    for (int i = 0; i < tew::Sequencer::maxSteps; ++i)
        patterns[bank][pat][i].store (tew::Sequencer::pack (src[i]), std::memory_order_relaxed);
    loadLiveFromSlot();
    writeBanksToState();
}

void TEW03AudioProcessor::copyCurrentPattern()
{
    storeLiveToSlot();
    const int bank = currentBank();
    const int pat = currentPattern();
    for (int i = 0; i < tew::Sequencer::maxSteps; ++i)
        patternClip[i] = tew::Sequencer::unpack (patterns[bank][pat][i].load (std::memory_order_relaxed));
    patternClipLen = patternLen[bank][pat].load (std::memory_order_relaxed);
    patternClipValid = true;
}

void TEW03AudioProcessor::pasteCurrentPattern()
{
    if (! patternClipValid)
        return;
    applyCurrentPattern (patternClip);
    setCurrentLength (patternClipLen);
}

void TEW03AudioProcessor::clearCurrentPattern()
{
    tew::Sequencer::Step empty[tew::Sequencer::maxSteps];
    for (int i = 0; i < tew::Sequencer::maxSteps; ++i)
        empty[i] = { -1, false, false };
    applyCurrentPattern (empty);
}

void TEW03AudioProcessor::randomizeCurrentPattern()
{
    tew::Sequencer::Step out[tew::Sequencer::maxSteps];
    const int len = sequencer.length();
    tew::Sequencer::fillRandom (out, len,
                                juce::roundToInt (raw (ParamID::seqKey)),
                                juce::roundToInt (raw (ParamID::seqScale)) == 1,
                                (uint32_t) juce::Random::getSystemRandom().nextInt());
    applyCurrentPattern (out);
}

void TEW03AudioProcessor::syncSeqLength()
{
    const int grid = seqNoteLen();
    sequencer.reshapeTo (grid);
    sequencer.setGrid (grid);
    storeLiveToSlot();
    const int bank = currentBank();
    const int pat = currentPattern();
    const int len = sequencer.length();
    patternLen[bank][pat].store (len, std::memory_order_relaxed);
    writeLengthToState (bank, pat, len);
    for (int i = 0; i < tew::Sequencer::maxSteps; ++i)
        writeStepToState (bank, pat, i, sequencer.getStep (i));
}

juce::File TEW03AudioProcessor::patchesDir() const
{
    return ensureDir (libraryRoot().getChildFile ("Patches"));
}

void seedFactoryPatches()
{
    const auto dir = ensureDir (libraryRoot().getChildFile ("Patches"));
    for (int i = 0; i < tew::factoryPatchCount; ++i)
    {
        const auto file = dir.getChildFile (juce::String (tew::factoryPatches[i].name) + kPatchExt);
        writeText (file, tew::factoryPatchXml (i));
        const auto legacy = dir.getChildFile (juce::String (tew::factoryLegacyNames[i]) + kPatchExt);
        if (legacy.existsAsFile())
            legacy.deleteFile();
    }
}

juce::File TEW03AudioProcessor::banksDir() const
{
    return ensureDir (libraryRoot().getChildFile ("Banks"));
}

juce::StringArray TEW03AudioProcessor::patchNames() const
{
    return listStemNames (patchesDir(), "*.tew3p");
}

juce::StringArray TEW03AudioProcessor::bankNames() const
{
    return listStemNames (banksDir(), "*.tew3b");
}

juce::String TEW03AudioProcessor::patchName() const
{
    return apvts.state.getProperty (kPatchName, kInitPatch).toString();
}

juce::String TEW03AudioProcessor::patchCategory() const
{
    const auto cat = apvts.state.getProperty (kPatchCat, "").toString();
    if (cat.isNotEmpty())
        return cat;
    return tew::factoryCategoryForName (patchName().toRawUTF8());
}

juce::String TEW03AudioProcessor::bankName() const
{
    return apvts.state.getProperty (kBankName, kInitBank).toString();
}

void TEW03AudioProcessor::copyLiveBanks (tew::Sequencer::Step dest[tew::Sequencer::numBanks]
                                                               [tew::Sequencer::patternsPerBank]
                                                               [tew::Sequencer::maxSteps],
                                        int destLen[tew::Sequencer::numBanks][tew::Sequencer::patternsPerBank])
{
    storeLiveToSlot();
    for (int b = 0; b < tew::Sequencer::numBanks; ++b)
        for (int p = 0; p < tew::Sequencer::patternsPerBank; ++p)
        {
            destLen[b][p] = patternLen[b][p].load (std::memory_order_relaxed);
            for (int i = 0; i < tew::Sequencer::maxSteps; ++i)
                dest[b][p][i] = tew::Sequencer::unpack (
                    patterns[b][p][i].load (std::memory_order_relaxed));
        }
}

void TEW03AudioProcessor::applyBankSteps (const tew::Sequencer::Step src[tew::Sequencer::numBanks]
                                                                      [tew::Sequencer::patternsPerBank]
                                                                      [tew::Sequencer::maxSteps],
                                         const int srcLen[tew::Sequencer::numBanks][tew::Sequencer::patternsPerBank])
{
    const int grid = seqNoteLen();
    for (int b = 0; b < tew::Sequencer::numBanks; ++b)
        for (int p = 0; p < tew::Sequencer::patternsPerBank; ++p)
        {
            const int len = tew::Sequencer::clampLength (
                srcLen != nullptr ? srcLen[b][p] : tew::Sequencer::numSteps, grid);
            patternLen[b][p].store (len, std::memory_order_relaxed);
            for (int i = 0; i < tew::Sequencer::maxSteps; ++i)
                patterns[b][p][i].store (tew::Sequencer::pack (src[b][p][i]), std::memory_order_relaxed);
        }
    writeBanksToState();
    loadLiveFromSlot();
}

void TEW03AudioProcessor::applyPatchParams (const std::vector<tew::PatchParam>& params)
{
    for (auto* base : getParameters())
    {
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (base);
        if (param == nullptr || ! tew::storeInPatch (param->getParameterID().toStdString().c_str()))
            continue;
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->getDefaultValue());
        param->endChangeGesture();
    }
    bool sawNoteLen = false;
    bool old2x = false;
    for (const auto& p : params)
    {
        if (p.id == "seqNoteLen")
            sawNoteLen = true;
        if (p.id == "seq2x")
            old2x = p.value >= 0.5f;
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (p.id));
        if (param == nullptr || ! tew::storeInPatch (p.id.c_str()))
            continue;
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (p.value));
        param->endChangeGesture();
    }
    if (! sawNoteLen && old2x)
        if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ParamID::seqNoteLen)))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (0.f));
            param->endChangeGesture();
        }
    syncSeqLength();
}

std::vector<tew::PatchParam> TEW03AudioProcessor::currentPatchParams() const
{
    std::vector<tew::PatchParam> params;
    for (auto* base : getParameters())
    {
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (base);
        if (param == nullptr)
            continue;
        const auto id = param->getParameterID().toStdString();
        if (! tew::storeInPatch (id.c_str()))
            continue;
        params.push_back ({ id, param->convertFrom0to1 (param->getValue()) });
    }
    return params;
}

void TEW03AudioProcessor::initPatch()
{
    for (auto* base : getParameters())
    {
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (base);
        if (param == nullptr || ! tew::storeInPatch (param->getParameterID().toStdString().c_str()))
            continue;
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->getDefaultValue());
        param->endChangeGesture();
    }
    syncSeqLength();
    resetLfoShapes();
    apvts.state.setProperty (kPatchName, kInitPatch, nullptr);
    apvts.state.setProperty (kPatchCat, {}, nullptr);
    publishFxOrder (nullptr, 0);
}

void TEW03AudioProcessor::initBank()
{
    tew::Sequencer::Step steps[tew::Sequencer::numBanks][tew::Sequencer::patternsPerBank][tew::Sequencer::maxSteps];
    int lens[tew::Sequencer::numBanks][tew::Sequencer::patternsPerBank];
    for (int b = 0; b < tew::Sequencer::numBanks; ++b)
        for (int p = 0; p < tew::Sequencer::patternsPerBank; ++p)
        {
            tew::Sequencer::fillSlot (steps[b][p], b, p);
            lens[b][p] = tew::Sequencer::numSteps;
        }
    applyBankSteps (steps, lens);
    apvts.state.setProperty (kBankName, kInitBank, nullptr);
}

bool TEW03AudioProcessor::loadPatchFile (const juce::File& src, const juce::String& shownName)
{
    std::vector<tew::PatchParam> params;
    tew::LfoShape shapes[tew::numLfos];
    std::string fxOrd;
    std::string cat;
    if (! tew::readPatchXml (readText (src), params, shapes, &fxOrd, &cat))
        return false;
    applyPatchParams (params);
    for (int i = 0; i < tew::numLfos; ++i)
        setLfoShape (i, shapes[i]);
    int types[tew::fxCount];
    // readPatchXml already remaps v1 order strings to the dense v2 digits.
    const int n = tew::parseFxOrder (fxOrd.c_str(), types);
    publishFxOrder (types, n);
    apvts.state.setProperty (kPatchName, shownName, nullptr);
    if (cat.empty())
        cat = tew::factoryCategoryForName (shownName.toRawUTF8());
    apvts.state.setProperty (kPatchCat, juce::String (cat), nullptr);
    return true;
}

bool TEW03AudioProcessor::loadBankFile (const juce::File& src, const juce::String& shownName)
{
    tew::Sequencer::Step steps[tew::Sequencer::numBanks][tew::Sequencer::patternsPerBank][tew::Sequencer::maxSteps];
    int lens[tew::Sequencer::numBanks][tew::Sequencer::patternsPerBank];
    if (! tew::readBankXml (readText (src), steps, lens))
        return false;
    applyBankSteps (steps, lens);
    apvts.state.setProperty (kBankName, shownName, nullptr);
    return true;
}

bool TEW03AudioProcessor::loadPatchByName (const juce::String& name)
{
    const auto stem = legalStem (name);
    if (stem.isEmpty() || stem == kInitPatch)
    {
        initPatch();
        return true;
    }
    const auto canon = juce::String (tew::factoryCanonicalName (stem.toRawUTF8()));
    return loadPatchFile (patchesDir().getChildFile (canon + kPatchExt), canon);
}

bool TEW03AudioProcessor::loadBankByName (const juce::String& name)
{
    const auto stem = legalStem (name);
    if (stem.isEmpty() || stem == kInitBank)
    {
        initBank();
        return true;
    }
    return loadBankFile (banksDir().getChildFile (stem + kBankExt), stem);
}

bool TEW03AudioProcessor::savePatchAs (const juce::String& name)
{
    const auto stem = legalStem (name);
    if (stem.isEmpty() || stem == kInitPatch)
        return false;
    auto cat = apvts.state.getProperty (kPatchCat, "").toString();
    if (cat.isEmpty())
        cat = tew::factoryCategoryForName (stem.toRawUTF8());
    if (! writeText (patchesDir().getChildFile (stem + kPatchExt),
                     tew::writePatchXml (currentPatchParams(), uiLfo,
                                         fxOrderXml (fxOrder.load (std::memory_order_relaxed)),
                                         cat.toStdString())))
        return false;
    apvts.state.setProperty (kPatchName, stem, nullptr);
    apvts.state.setProperty (kPatchCat, cat, nullptr);
    return true;
}

bool TEW03AudioProcessor::saveBankAs (const juce::String& name)
{
    const auto stem = legalStem (name);
    if (stem.isEmpty() || stem == kInitBank)
        return false;
    tew::Sequencer::Step steps[tew::Sequencer::numBanks][tew::Sequencer::patternsPerBank][tew::Sequencer::maxSteps];
    int lens[tew::Sequencer::numBanks][tew::Sequencer::patternsPerBank];
    copyLiveBanks (steps, lens);
    if (! writeText (banksDir().getChildFile (stem + kBankExt), tew::writeBankXml (steps, lens)))
        return false;
    apvts.state.setProperty (kBankName, stem, nullptr);
    return true;
}

bool TEW03AudioProcessor::savePatch()
{
    const auto name = patchName();
    if (name.isEmpty() || name == kInitPatch)
        return false;
    return savePatchAs (name);
}

bool TEW03AudioProcessor::saveBank()
{
    const auto name = bankName();
    if (name.isEmpty() || name == kInitBank)
        return false;
    return saveBankAs (name);
}

bool TEW03AudioProcessor::exportPatch (const juce::File& dest)
{
    auto file = dest;
    if (! file.hasFileExtension ("tew3p"))
        file = file.withFileExtension ("tew3p");
    auto cat = apvts.state.getProperty (kPatchCat, "").toString();
    if (cat.isEmpty())
        cat = tew::factoryCategoryForName (patchName().toRawUTF8());
    return writeText (file, tew::writePatchXml (currentPatchParams(), uiLfo,
                                               fxOrderXml (fxOrder.load (std::memory_order_relaxed)),
                                               cat.toStdString()));
}

bool TEW03AudioProcessor::exportBank (const juce::File& dest)
{
    auto file = dest;
    if (! file.hasFileExtension ("tew3b"))
        file = file.withFileExtension ("tew3b");
    tew::Sequencer::Step steps[tew::Sequencer::numBanks][tew::Sequencer::patternsPerBank][tew::Sequencer::maxSteps];
    int lens[tew::Sequencer::numBanks][tew::Sequencer::patternsPerBank];
    copyLiveBanks (steps, lens);
    return writeText (file, tew::writeBankXml (steps, lens));
}

bool TEW03AudioProcessor::importPatch (const juce::File& src)
{
    const auto stem = legalStem (src.getFileNameWithoutExtension());
    if (stem.isEmpty())
        return false;
    const auto dest = patchesDir().getChildFile (stem + kPatchExt);
    if (src.getFullPathName() != dest.getFullPathName())
    {
        dest.deleteFile();
        if (! src.copyFileTo (dest))
            return false;
    }
    return loadPatchFile (dest, stem);
}

bool TEW03AudioProcessor::importBank (const juce::File& src)
{
    const auto stem = legalStem (src.getFileNameWithoutExtension());
    if (stem.isEmpty())
        return false;
    const auto dest = banksDir().getChildFile (stem + kBankExt);
    if (src.getFullPathName() != dest.getFullPathName())
    {
        dest.deleteFile();
        if (! src.copyFileTo (dest))
            return false;
    }
    return loadBankFile (dest, stem);
}

void TEW03AudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    writeSlotToParams();
    writeBanksToState();
    writeLfosToState();
    writeFxOrderToState();
    apvts.state.setProperty ("uiScale", uiScale, nullptr);

    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void TEW03AudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const bool hadFilterType = xml->getChildByAttribute ("id", ParamID::filterType) != nullptr;
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            uiScale = juce::jlimit (0.4f, 1.5f, (float) apvts.state.getProperty ("uiScale", uiScale));
            loadBanksFromState();
            loadLfosFromState();
            loadFxOrderFromState();
            if (! hadFilterType)
                if (auto* p = apvts.getParameter (ParamID::filterType))
                    p->setValueNotifyingHost (p->getDefaultValue());
            if (! apvts.state.hasProperty (kPatchName))
                apvts.state.setProperty (kPatchName, kInitPatch, nullptr);
            else
            {
                const auto cur = apvts.state.getProperty (kPatchName).toString();
                const auto canon = juce::String (tew::factoryCanonicalName (cur.toRawUTF8()));
                if (canon != cur)
                    apvts.state.setProperty (kPatchName, canon, nullptr);
            }
            if (! apvts.state.hasProperty (kBankName))
                apvts.state.setProperty (kBankName, kInitBank, nullptr);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TEW03AudioProcessor();
}
