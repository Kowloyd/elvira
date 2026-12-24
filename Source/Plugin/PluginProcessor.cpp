#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets/StarterPatches.h"
#include <juce_audio_formats/juce_audio_formats.h>

using namespace qe;

static constexpr int kStateVersion = 6;   // 2: modulation connections, drawn LFO shapes. 3: sequences. 4: effect order. 5: harmony, morph, locks. 6: MIDI map, interface size

static std::unique_ptr<juce::RangedAudioParameter> makeParameter (const ParamDef& d, const juce::String& id, const juce::String& name)
{
    const juce::ParameterID pid { id, 1 };
    switch (d.kind)
    {
        case Kind::Bool:   return std::make_unique<juce::AudioParameterBool> (pid, name, d.def > 0.5);
        case Kind::Int:    return std::make_unique<juce::AudioParameterInt> (pid, name, (int) d.min, (int) d.max, (int) d.def, juce::AudioParameterIntAttributes().withLabel (d.unit));
        case Kind::Choice: return std::make_unique<juce::AudioParameterChoice> (pid, name, juce::StringArray::fromTokens (d.choices, "|", ""), (int) d.def);
        default: break;
    }
    juce::NormalisableRange<float> range ((float) d.min, (float) d.max);
    if (d.centre > 0) range.setSkewForCentre ((float) d.centre);
    const juce::String unit (d.unit);
    return std::make_unique<juce::AudioParameterFloat> (pid, name, range, (float) d.def,
        juce::AudioParameterFloatAttributes().withLabel (unit).withStringFromValueFunction ([] (float v, int)
        {
            const float a = std::abs (v);
            return juce::String (v, a >= 1000 ? 0 : a >= 100 ? 1 : a >= 10 ? 2 : 3);
        }));
}

juce::AudioProcessorValueTreeState::ParameterLayout QexProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto globals = std::make_unique<juce::AudioProcessorParameterGroup> ("global", "Global", " | ");
    for (auto& d : globalParams) globals->addChild (makeParameter (d, d.id, d.name));
    layout.add (std::move (globals));
    for (int v = 0; v < kNumVoices; ++v)
    {
        const juce::String n (v + 1);
        auto group = std::make_unique<juce::AudioProcessorParameterGroup> ("voice" + n, "Voice " + n, " | ");
        for (int i = 0; i < VP::count; ++i) group->addChild (makeParameter (voiceParams[(size_t) i], voiceId (v, i), "V" + n + " " + voiceParams[(size_t) i].name));
        layout.add (std::move (group));
    }
    return layout;
}

QexProcessor::QexProcessor()
    : AudioProcessor ([]
      {
          auto b = BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true);
          for (int v = 1; v <= kNumVoices; ++v) b = b.withOutput ("Voice " + juce::String (v), juce::AudioChannelSet::stereo(), false);
          return b;
      }()),
      apvts (*this, nullptr, "QEX", createLayout())
{
    for (int v = 0; v < kNumVoices; ++v)
        for (int i = 0; i < VP::count; ++i)
        {
            const auto id = voiceId (v, i);
            voicePtr[(size_t) v][(size_t) i] = apvts.getParameter (id);
            voiceRaw[(size_t) v][(size_t) i] = apvts.getRawParameterValue (id);
        }
    for (int i = 0; i < GP::count; ++i)
    {
        globalPtr[(size_t) i] = apvts.getParameter (globalParams[(size_t) i].id);
        globalRaw[(size_t) i] = apvts.getRawParameterValue (globalParams[(size_t) i].id);
    }
    for (auto& c : ccIn) c = -1;
    events.reserve (4096);
    midiOutput.ensureSize (32768);
}

QexProcessor::~QexProcessor() { randomJob.stop = true; randomJob.stopThread (20000); randomJob.cancelPendingUpdate(); stopTimer(); latencyUpdate.cancelPendingUpdate(); }

bool QexProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    for (int i = 1; i < l.outputBuses.size(); ++i)   // voice outputs: off, or stereo
        if (! l.outputBuses[i].isDisabled() && l.outputBuses[i] != juce::AudioChannelSet::stereo()) return false;
    return true;
}

void QexProcessor::prepareToPlay (double sampleRate, int maxBlock)
{
    scratchL.assign ((size_t) juce::jmax (32, maxBlock), 0.0);
    scratchR.assign (scratchL.size(), 0.0);
    for (auto& v : voiceScratch) v.assign (scratchL.size(), 0.0);
    for (size_t v = 0; v < kNumVoices; ++v)
        for (size_t i = 0; i < VP::count; ++i) engine.params.voice[v][i] = voiceRaw[v][i]->load();
    for (size_t i = 0; i < GP::count; ++i) engine.params.global[i] = globalRaw[i]->load();
    engine.prepare (sampleRate);
    reportedLatency = juce::roundToInt (engine.latencySamples());
    setLatencySamples (reportedLatency);
}

template <typename T>
void QexProcessor::render (juce::AudioBuffer<T>& buffer, juce::MidiBuffer& midi)
{
    const juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    if (scratchL.empty()) { buffer.clear(); return; }
    if (resetRequested.exchange (false)) engine.reset();

    keyboardState.processNextMidiBuffer (midi, 0, total, true);

    for (size_t v = 0; v < kNumVoices; ++v)
        for (size_t i = 0; i < VP::count; ++i) engine.params.voice[v][i] = voiceRaw[v][i]->load (std::memory_order_relaxed);
    for (size_t i = 0; i < GP::count; ++i) engine.params.global[i] = globalRaw[i]->load (std::memory_order_relaxed);

    if (auto* head = getPlayHead())
        if (const auto info = head->getPosition())
            engine.setTransport (info->getBpm().orFallback (120.0), info->getPpqPosition().orFallback (0.0), info->getIsPlaying() && info->getPpqPosition().hasValue());

    // Hosts may send more samples than announced, so work in chunks of the prepared size.
    auto it = midi.begin();
    const auto end = midi.end();
    for (int start = 0; start < total;)
    {
        const int n = juce::jmin ((int) scratchL.size(), total - start);
        events.clear();
        for (; it != end && ((*it).samplePosition < start + n || start + n == total); ++it)
        {
            if (events.size() == events.capacity()) break;   // never allocate here
            const auto m = (*it).getMessage();
            const int off = juce::jlimit (0, n - 1, (*it).samplePosition - start), ch = m.getChannel() - 1;
            if (ch < 0)
            {
                if (m.isMidiClock())         events.push_back ({ Event::ClockTick, off, 0, 0, 0 });
                else if (m.isMidiStart())    events.push_back ({ Event::ClockStart, off, 0, 0, 0 });
                else if (m.isMidiContinue()) events.push_back ({ Event::ClockContinue, off, 0, 0, 0 });
                else if (m.isMidiStop())     events.push_back ({ Event::ClockStop, off, 0, 0, 0 });
                continue;
            }
            if (m.isNoteOn())                 events.push_back ({ Event::NoteOn, off, ch, m.getNoteNumber(), m.getFloatVelocity() });
            else if (m.isNoteOff())           events.push_back ({ Event::NoteOff, off, ch, m.getNoteNumber(), 0 });
            else if (m.isPitchWheel())        events.push_back ({ Event::PitchBend, off, ch, 0, juce::jlimit (-1.0, 1.0, (m.getPitchWheelValue() - 8192) / 8191.0) });
            else if (m.isChannelPressure())   events.push_back ({ Event::Pressure, off, ch, 0, m.getChannelPressureValue() / 127.0 });
            else if (m.isAftertouch())        events.push_back ({ Event::PolyPressure, off, ch, m.getNoteNumber(), m.getAfterTouchValue() / 127.0 });
            else if (m.isController())        { ccIn[(size_t) m.getControllerNumber()].store (m.getControllerValue(), std::memory_order_relaxed); events.push_back ({ Event::Controller, off, ch, m.getControllerNumber(), m.getControllerValue() / 127.0 }); }
        }
        double* own[2 * kNumVoices] {}; bool anyOwn = false;
        for (int v = 0; v < juce::jmin (kNumVoices, getBusCount (false) - 1); ++v)
            if (const auto* b = getBus (false, v + 1); b != nullptr && b->isEnabled()) { own[2 * v] = voiceScratch[(size_t) (2 * v)].data(); own[2 * v + 1] = voiceScratch[(size_t) (2 * v + 1)].data(); anyOwn = true; }
        engine.process (scratchL.data(), scratchR.data(), n, events.data(), (int) events.size(), anyOwn ? own : nullptr);
        if (anyOwn)
            for (int v = 0; v < kNumVoices; ++v)
                if (own[2 * v] != nullptr)
                {
                    auto out = getBusBuffer (buffer, false, v + 1);
                    for (int c = 0; c < juce::jmin (2, out.getNumChannels()); ++c) { auto* d = out.getWritePointer (c, start); const auto* src = own[2 * v + c]; for (int i = 0; i < n; ++i) d[i] = (T) src[i]; }
                }
        for (int i = 0; i < engine.midiOutCount(); ++i)
        {
            const auto& e = engine.midiOut()[i];
            const auto m = e.type == Event::NoteOn ? juce::MidiMessage::noteOn (e.channel + 1, e.number, (juce::uint8) juce::jlimit (1, 127, juce::roundToInt (e.value * 127)))
                                                   : juce::MidiMessage::noteOff (e.channel + 1, e.number);
            midiOutput.addEvent (m, start + e.offset);
        }

        auto mainOut = getBusBuffer (buffer, false, 0);
        if (mainOut.getNumChannels() == 1)
            for (int i = 0; i < n; ++i) mainOut.setSample (0, start + i, (T) (0.5 * (scratchL[(size_t) i] + scratchR[(size_t) i])));
        else
            for (int c = 0; c < juce::jmin (2, mainOut.getNumChannels()); ++c)
            {
                auto* d = mainOut.getWritePointer (c, start);
                const auto& s = c == 0 ? scratchL : scratchR;
                for (int i = 0; i < n; ++i) d[i] = (T) s[(size_t) i];
            }

        int p = scopePos.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) { scope[(size_t) p].store ((float) (0.5 * (scratchL[(size_t) i] + scratchR[(size_t) i])), std::memory_order_relaxed); p = (p + 1) % scopeSize; }
        scopePos.store (p, std::memory_order_release);
        start += n;
        engine.continueTransport();   // a following chunk starts where this one ended
    }
    midi.swapWith (midiOutput);
    midiOutput.clear();

    const int latency = juce::roundToInt (engine.latencySamples());
    if (latency != reportedLatency) { reportedLatency = latency; latencyUpdate.value = latency; latencyUpdate.triggerAsyncUpdate(); }
}

void QexProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)  { render (b, m); }
void QexProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) { render (b, m); }

//==============================================================================
static void setValue (juce::RangedAudioParameter* p, double v) { p->setValueNotifyingHost (p->convertTo0to1 ((float) v)); }

void QexProcessor::loadStarterPatch (int index)
{
    const auto& bank = starterPatches();
    if (index < 0 || index >= (int) bank.size()) return;
    ParamSnapshot s;
    applyPatch (bank[(size_t) index], s);
    SoundState sound; sound.params = s; sound.mods = patchWiring (bank[(size_t) index]);
    if (bank[(size_t) index].sequences) sound.sequences = bank[(size_t) index].sequences();
    applySound (sound);
    patchName = bank[(size_t) index].name;
}

// Settings of the instrument that a preset leaves as they are.
static bool staysOnLoad (int i) { switch (i) { case GP::gQuality: case GP::gMpe: case GP::gMpeBend: case GP::gBend: case GP::gTune: case GP::gClock: case GP::gBpm: case GP::gPlay: case GP::gFollow: case GP::gMidiOut: return true; default: return false; } }

void QexProcessor::loadFactoryPreset (int index)
{
    if (index < 0 || index >= (int) factoryPresets().size()) return;
    const auto s = std::make_unique<FactorySound>(); buildFactory (index, *s); applySound (s->sound);
    for (int p : { (int) GP::mtSystem, (int) GP::mtMap, (int) GP::mtRoot }) setValue (globalParam (p), s->sound.params.global[(size_t) p]);
    if (s->harmony.degrees > 0) { harmony.cents = s->harmony.cents; harmony.degrees = s->harmony.degrees; scaleName = s->scaleName; commitHarmony(); }
    patchName = factoryPresets()[(size_t) index].name;
}

juce::ValueTree QexProcessor::factoryState (int index)
{
    if (index < 0 || index >= (int) factoryPresets().size()) return {};
    const auto s = std::make_unique<FactorySound>(); buildFactory (index, *s); juce::ValueTree t (apvts.state.getType()); t.setProperty ("version", kStateVersion, nullptr);
    auto add = [&t] (const juce::String& id, double v) { juce::ValueTree p ("PARAM"); p.setProperty ("id", id, nullptr); p.setProperty ("value", v, nullptr); t.appendChild (p, nullptr); };
    for (int v = 0; v < kNumVoices; ++v) for (int i = 0; i < VP::count; ++i) add (voiceId (v, i), s->sound.params.voice[(size_t) v][(size_t) i]);
    for (int i = 0; i < GP::count; ++i) add (globalParams[(size_t) i].id, s->sound.params.global[(size_t) i]);
    t.setProperty ("effectOrder", orderToText (s->sound.order), nullptr); t.appendChild (modsToTree (s->sound.mods), nullptr); t.appendChild (sequencesToTree (s->sound.sequences), nullptr); t.appendChild (harmonyToTree (s->harmony, s->scaleName), nullptr);
    return t;
}

void QexProcessor::rememberSound() { undoSound = std::make_unique<SoundState>(); captureSound (*undoSound); undoName = patchName; }

void QexProcessor::captureSound (SoundState& s) const
{
    for (int v = 0; v < kNumVoices; ++v) for (int i = 0; i < VP::count; ++i) s.params.voice[(size_t) v][(size_t) i] = voiceRaw[(size_t) v][(size_t) i]->load();
    for (int i = 0; i < GP::count; ++i) s.params.global[(size_t) i] = globalRaw[(size_t) i]->load();
    s.mods = mods; s.sequences = sequences; s.order = effectOrder;
}

void QexProcessor::applySound (const SoundState& s)
{
    setValue (globalParam (GP::mphOn), 0);   // otherwise the morph would hide the new sound
    for (int v = 0; v < kNumVoices; ++v) for (int i = 0; i < VP::count; ++i) setValue (voiceParam (v, i), s.params.voice[(size_t) v][(size_t) i]);
    for (int i = 0; i < GP::count; ++i) if (i == GP::gVolume || (i >= GP::gMacro1 && i <= GP::gMacro4) || ! isSetup (i)) setValue (globalParam (i), s.params.global[(size_t) i]);
    mods = s.mods; commitModulation();
    sequences = s.sequences; commitSequences();
    effectOrder = s.order; commitEffectOrder();
}

//==============================================================================
void QexProcessor::commitHarmony (bool tellHost)
{
    engine.setHarmony (harmony);
    if (tellHost) updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

juce::String QexProcessor::loadScale (const juce::File& file)
{
    if (file.getSize() > 100000) return "This is not a Scala scale.";
    std::string title; const auto error = parseScala (file.loadFileAsString().toStdString(), harmony, &title);
    if (! error.empty()) return error;
    scaleName = juce::String (title).trim(); if (scaleName.isEmpty()) scaleName = file.getFileNameWithoutExtension();
    commitHarmony(); return {};
}

void QexProcessor::learnChord (bool on)
{
    learning = on; learned.fill (false);
    updateTimer();
}

void QexProcessor::pollChord()
{
    bool held = false, any = false;
    for (int n = 0; n < 128; ++n) { if (keyboardState.isNoteOnForChannels (0xffff, n)) { learned[(size_t) n] = true; held = true; } any |= learned[(size_t) n]; }
    if (! any || held) return;
    learning = false; harmony.memoryCount = 0; int root = -1;
    for (int n = 0; n < 128 && harmony.memoryCount < 8; ++n) if (learned[(size_t) n]) { if (root < 0) root = n; harmony.memory[(size_t) harmony.memoryCount++] = n - root; }
    setValue (globalParam (GP::chNotes), harmony.memoryCount); setValue (globalParam (GP::chType), ChordEngine::Memory);
    commitHarmony();
}

void QexProcessor::updateTimer()
{
    const bool need = learning || engine.recordSequence >= 0 || armed.index >= 0 || numControllers() > 0;
    if (need && ! isTimerRunning()) startTimerHz (60); else if (! need && isTimerRunning()) stopTimer();
}

// Moves controller values to the parameters. Runs on the message thread, as hosts expect from an interface.
void QexProcessor::pollMidi()
{
    for (int cc = 0; cc < 120; ++cc)
    {
        const auto c = (size_t) cc; const int value = ccIn[c].exchange (-1, std::memory_order_relaxed);
        if (value >= 0 && armed.index >= 0 && canLearn (cc))
        {
            for (int other = 0; other < 128; ++other) if (ccMap[(size_t) other].index == armed.index && ccMap[(size_t) other].voice == armed.voice) forgetController (other);
            forgetController (cc); ccMap[c] = armed; armed = {}; updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
        }
        const auto& t = ccMap[c]; if (t.index < 0) continue;
        if (value >= 0) { if (ccIdle[c] == 0) eachTarget (t, [] (auto* p) { p->beginChangeGesture(); }); ccIdle[c] = 1; eachTarget (t, [value] (auto* p) { p->setValueNotifyingHost ((float) value / 127.0f); }); }
        else if (ccIdle[c] > 0 && ++ccIdle[c] > 30) { ccIdle[c] = 0; eachTarget (t, [] (auto* p) { p->endChangeGesture(); }); }
    }
}

void QexProcessor::armMidi (MidiTarget t) { for (auto& c : ccIn) c = -1; armed = t; updateTimer(); }
void QexProcessor::cancelMidiLearn() { armed = {}; learnMode = false; updateTimer(); }
int QexProcessor::numControllers() const { int n = 0; for (auto& t : ccMap) n += t.index >= 0; return n; }
int QexProcessor::controllerFor (int index, bool global, int voice) const
{
    for (int cc = 0; cc < 128; ++cc) { const auto& t = ccMap[(size_t) cc]; if (t.index == index && (t.voice < 0) == global && (global || t.voice == 0 || t.voice == voice + 1)) return cc; }
    return -1;
}
void QexProcessor::forgetController (int cc)
{
    if (cc < 0 || cc > 127) return;
    const auto c = (size_t) cc; if (ccIdle[c] > 0) eachTarget (ccMap[c], [] (auto* p) { p->endChangeGesture(); });
    ccIdle[c] = 0; ccMap[c] = {}; updateTimer();
}
void QexProcessor::forgetAllControllers() { for (int cc = 0; cc < 128; ++cc) forgetController (cc); }

void QexProcessor::commitMorph()
{
    morph->ready = morphStored[0] && morphStored[1];
    engine.setMorph (*morph);
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void QexProcessor::storeMorph (int side)
{
    captureSound (side ? morph->b : morph->a); morphStored[(size_t) side] = true; morphNames[(size_t) side] = patchName;
    commitMorph();
}

void QexProcessor::recallMorph (int side)
{
    if (! morphStored[(size_t) side]) return;
    applySound (side ? morph->b : morph->a); patchName = morphNames[(size_t) side];
}

void QexProcessor::randomize (RandomRequest q)
{
    if (isRandomizing()) return;
    q.parts &= ~lockedParts;
    if (q.parts == 0) { randomMessage = "Everything chosen is locked."; return; }
    randomJob.sound = std::make_unique<SoundState>(); captureSound (*randomJob.sound); randomJob.harmony = harmony; randomJob.request = q; randomJob.stop = false;
    randomMessage = "Listening...";
    randomJob.startThread (juce::Thread::Priority::low);
}

void QexProcessor::randomizeFinished()
{
    randomJob.stopThread (1000);
    if (! randomJob.result.changed) { randomMessage = "No good result this time. The sound is unchanged."; return; }
    rememberSound();
    applySound (*randomJob.sound);
    if (! patchName.endsWith (" *")) patchName << " *";
    randomMessage = "New sound after " + juce::String (randomJob.result.attempts) + (randomJob.result.attempts == 1 ? " try." : " tries.");
}

void QexProcessor::undoRandomize()
{
    if (undoSound == nullptr) return;
    auto now = std::make_unique<SoundState>(); captureSound (*now); const auto name = patchName;
    applySound (*undoSound); patchName = undoName; undoSound = std::move (now); undoName = name; randomMessage = {};
}

void QexProcessor::commitModulation (bool tellHost)
{
    ++modVersion;
    engine.setModulation (mods);
    if (tellHost) updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void QexProcessor::commitSequences (bool tellHost)
{
    ++seqVersion;
    engine.setSequences (sequences);
    if (tellHost) updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void QexProcessor::commitEffectOrder (bool tellHost)
{
    engine.setEffectOrder (effectOrder);
    if (tellHost) updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void QexProcessor::setRecording (int s)
{
    engine.recordSequence = s;
    if (s < 0 && isTimerRunning()) timerCallback();
    updateTimer();
}

// Moves recorded notes from the audio thread into the sequence.
void QexProcessor::timerCallback()
{
    SynthEngine::Recorded r; bool any = false;
    while (engine.popRecorded (r))
    {
        auto& s = sequences.seq[(size_t) r.sequence].steps[(size_t) r.step];
        s.on = s.gate = true; s.note = r.note; s.velocity = r.velocity; s.length = r.length; s.pitch = 0; any = true;
    }
    if (any) commitSequences();
    if (learning) pollChord();
    pollMidi();
    updateTimer();
}

// One line of text per step: flags, note, pitch, length, velocity, probability, value, ratchet.
juce::ValueTree QexProcessor::sequencesToTree (const SequencePatch& sequences)
{
    juce::ValueTree t ("SEQUENCES");
    for (auto& q : sequences.seq)
    {
        juce::StringArray lines;
        for (auto& s : q.steps)
            lines.add (juce::String ((s.on ? 1 : 0) | (s.gate ? 2 : 0) | (s.accent ? 4 : 0) | (s.glide ? 8 : 0)) + " " + juce::String (s.note) + " " + juce::String (s.pitch, 5) + " " + juce::String (s.length, 5) + " "
                       + juce::String (s.velocity, 5) + " " + juce::String (s.probability, 5) + " " + juce::String (s.mod, 5) + " " + juce::String (s.ratchet));
        juce::ValueTree c ("SEQUENCE"); c.setProperty ("steps", lines.joinIntoString (";"), nullptr); t.appendChild (c, nullptr);
    }
    return t;
}

SequencePatch QexProcessor::sequencesFromTree (const juce::ValueTree& t)
{
    SequencePatch sequences;
    for (int i = 0; i < juce::jmin (8, t.getNumChildren()); ++i)
    {
        const auto lines = juce::StringArray::fromTokens (t.getChild (i)["steps"].toString(), ";", "");
        for (int k = 0; k < juce::jmin (kMaxSteps, lines.size()); ++k)
        {
            const auto f = juce::StringArray::fromTokens (lines[k], " ", "");
            if (f.size() < 8) continue;
            auto num = [&f] (int n, float lo, float hi) { const float v = f[n].getFloatValue(); return std::isfinite (v) ? juce::jlimit (lo, hi, v) : lo; };
            auto& s = sequences.seq[(size_t) i].steps[(size_t) k]; const int flags = f[0].getIntValue();
            s.on = flags & 1; s.gate = flags & 2; s.accent = flags & 4; s.glide = flags & 8;
            s.note = juce::jlimit (0, 127, f[1].getIntValue()); s.pitch = num (2, -1, 1); s.length = num (3, 0, 1); s.velocity = num (4, 0, 1); s.probability = num (5, 0, 1); s.mod = num (6, -1, 1); s.ratchet = juce::jlimit (1, 8, f[7].getIntValue());
        }
    }
    return sequences;
}

juce::ValueTree QexProcessor::modsToTree (const ModPatch& mods)
{
    juce::ValueTree t ("MODULATION");
    for (auto& c : mods.slots)
    {
        if (c.source == 0) continue;
        juce::ValueTree w ("WIRE");
        w.setProperty ("on", c.on, nullptr); w.setProperty ("from", juce::String (modSources[(size_t) c.source].id), nullptr); w.setProperty ("to", juce::String (ModDst::id (c.dest)), nullptr);
        w.setProperty ("fromVoice", c.sourceVoice, nullptr); w.setProperty ("toVoice", c.targetVoice, nullptr);
        w.setProperty ("amount", c.amount, nullptr); w.setProperty ("offset", c.offset, nullptr); w.setProperty ("curve", c.curve, nullptr); w.setProperty ("slew", c.slew, nullptr);
        w.setProperty ("sourceScale", c.sourceScale, nullptr); w.setProperty ("destScale", c.destScale, nullptr); w.setProperty ("invert", c.invert, nullptr); w.setProperty ("polarity", (int) c.polarity, nullptr);
        t.appendChild (w, nullptr);
    }
    for (size_t d = 0; d < mods.drawn.size(); ++d)
    {
        juce::StringArray pts; for (float f : mods.drawn[d]) pts.add (juce::String (f, 4));
        t.setProperty ("drawn" + juce::String ((int) d + 1), pts.joinIntoString (" "), nullptr);
    }
    return t;
}

ModPatch QexProcessor::modsFromTree (const juce::ValueTree& t)
{
    ModPatch mods;
    size_t slot = 0;
    auto num = [] (const juce::ValueTree& w, const char* id, double def, double lo, double hi) { const double v = w.getProperty (id, def); return std::isfinite (v) ? juce::jlimit (lo, hi, v) : def; };
    for (const auto& w : t)
    {
        if (! w.hasType ("WIRE") || slot >= mods.slots.size()) continue;
        ModConnection c;
        const auto from = w["from"].toString();
        for (size_t s = 1; s < modSources.size(); ++s) if (from == modSources[s].id) c.source = (int) s;
        c.dest = ModDst::fromId (w["to"].toString().toStdString());
        if (c.source == 0 || c.dest < 0) continue;   // from a newer version
        c.on = w.getProperty ("on", true); c.invert = w.getProperty ("invert", false);
        c.sourceVoice = (int) num (w, "fromVoice", 0, 0, 8); c.targetVoice = (int) num (w, "toVoice", 0, 0, 8);
        c.amount = num (w, "amount", 0, -1, 1); c.offset = num (w, "offset", 0, -1, 1); c.curve = num (w, "curve", 0, -1, 1); c.slew = num (w, "slew", 0, 0, 5);
        c.sourceScale = num (w, "sourceScale", 1, 0, 4); c.destScale = num (w, "destScale", 1, 0, 4); c.polarity = (ModPolarity) (int) num (w, "polarity", 0, 0, 2);
        mods.slots[slot++] = c;
    }
    for (size_t d = 0; d < mods.drawn.size(); ++d)
    {
        const auto pts = juce::StringArray::fromTokens (t["drawn" + juce::String ((int) d + 1)].toString(), " ", "");
        if (pts.size() == kDrawnPoints) for (int i = 0; i < kDrawnPoints; ++i) mods.drawn[d][(size_t) i] = juce::jlimit (-1.0f, 1.0f, pts[i].getFloatValue());
    }
    return mods;
}

juce::String QexProcessor::orderToText (const EffectOrder& e) { juce::StringArray o; for (int k : e) o.add (juce::String (k)); return o.joinIntoString (" "); }
EffectOrder QexProcessor::orderFromText (const juce::String& text)
{
    const auto o = juce::StringArray::fromTokens (text, " ", ""); EffectOrder e {};
    if (o.size() != (int) e.size()) return defaultOrder();
    for (size_t i = 0; i < e.size(); ++i) e[i] = o[(int) i].getIntValue();
    return isValidOrder (e) ? e : defaultOrder();
}

// A stored sound: parameters that differ from their defaults as "id=value", then the rest as in a patch.
juce::ValueTree QexProcessor::soundToTree (const SoundState& s, const juce::Identifier& type)
{
    juce::ValueTree t (type); juce::StringArray p;
    auto add = [&p] (const juce::String& id, const ParamDef& d, double v) { if (std::abs (v - d.def) > 1e-9) p.add (id + "=" + juce::String (v, 9, true)); };
    for (int v = 0; v < kNumVoices; ++v) for (int i = 0; i < VP::count; ++i) add (voiceId (v, i), voiceParams[(size_t) i], s.params.voice[(size_t) v][(size_t) i]);
    for (int i = 0; i < GP::count; ++i) add (globalParams[(size_t) i].id, globalParams[(size_t) i], s.params.global[(size_t) i]);
    t.setProperty ("params", p.joinIntoString (" "), nullptr); t.setProperty ("effectOrder", orderToText (s.order), nullptr);
    t.appendChild (modsToTree (s.mods), nullptr); t.appendChild (sequencesToTree (s.sequences), nullptr);
    return t;
}

void QexProcessor::soundFromTree (const juce::ValueTree& t, SoundState& s)
{
    s = SoundState(); std::map<juce::String, double> value;
    for (const auto& item : juce::StringArray::fromTokens (t["params"].toString(), " ", "")) { const double v = item.fromFirstOccurrenceOf ("=", false, false).getDoubleValue(); if (std::isfinite (v)) value[item.upToFirstOccurrenceOf ("=", false, false)] = v; }
    auto get = [&value] (const juce::String& id, const ParamDef& d, double& out) { if (const auto it = value.find (id); it != value.end()) { out = juce::jlimit (d.min, d.max, it->second); if (d.kind != Kind::Float) out = std::round (out); } };
    for (int v = 0; v < kNumVoices; ++v) for (int i = 0; i < VP::count; ++i) get (voiceId (v, i), voiceParams[(size_t) i], s.params.voice[(size_t) v][(size_t) i]);
    for (int i = 0; i < GP::count; ++i) get (globalParams[(size_t) i].id, globalParams[(size_t) i], s.params.global[(size_t) i]);
    s.order = orderFromText (t["effectOrder"].toString()); s.mods = modsFromTree (t.getChildWithName ("MODULATION")); s.sequences = sequencesFromTree (t.getChildWithName ("SEQUENCES"));
}

void QexProcessor::copyVoiceToAll (int voice)
{
    for (int v = 0; v < kNumVoices; ++v)
        if (v != voice)
            for (int i = 0; i < VP::count; ++i) if ((i < VP::sqOn || i > VP::vArp) && i != VP::drOn && i != VP::drNote && i != VP::drFreq && i < VP::vMidi) voiceParam (v, i)->setValueNotifyingHost (voiceParam (voice, i)->getValue());   // the sound, not the sequence, drone pitch or key zone
}

void QexProcessor::setUserTable (WaveEdit::Table t, const juce::String& name) { frames = std::move (t); wavetableName = name; framesDirty = true; flushUserTable(); }

bool QexProcessor::flushUserTable (bool force)
{
    const unsigned now = engine.blockCount();
    retired.erase (std::remove_if (retired.begin(), retired.end(), [now] (const Retired& r) { return now - r.atBlock > 2; }), retired.end());
    if (! framesDirty) return true;
    if (! force && retired.size() > 6) return false;   // the audio thread is not running: do not pile up tables
    const auto flat = WaveEdit::flatten (frames);
    auto table = Wavetable::fromAudio (flat.data(), (int) flat.size(), WaveEdit::kSize);
    engine.setUserWavetable (table.get());
    if (userTable) retired.push_back ({ std::move (userTable), now });
    userTable = std::move (table); framesDirty = false;
    return true;
}

bool QexProcessor::exportUserWavetable (const juce::File& file) const
{
    if (frames.empty()) return false;
    file.deleteFile(); std::unique_ptr<juce::OutputStream> out (file.createOutputStream()); if (out == nullptr) return false;
    juce::WavAudioFormat wav; const auto flat = WaveEdit::flatten (frames); const float* channel[] = { flat.data() };
    const auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (1).withBitsPerSample (24));
    return writer != nullptr && writer->writeFromFloatArrays (channel, 1, (int) flat.size());
}

juce::String QexProcessor::loadUserWavetable (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr) return "This file could not be read as audio.";
    // Files up to 2048 samples are one cycle; longer files are frames of 2048 samples.
    const int n = (int) juce::jmin<juce::int64> (reader->lengthInSamples, 64 * 2048);
    if (n < 16) return "This file is too short for a wavetable.";
    juce::AudioBuffer<float> buf ((int) juce::jmax (1u, reader->numChannels), n);
    reader->read (&buf, 0, n, 0, true, true);
    std::vector<float> s (buf.getReadPointer (0), buf.getReadPointer (0) + n);
    if (std::none_of (s.begin(), s.end(), [] (float x) { return std::abs (x) > 1.0e-5f; })) return "This file is silent.";
    setUserTable (WaveEdit::fromAudio (s.data(), (int) s.size(), juce::jmin (2048, n)), file.getFileNameWithoutExtension());
    return {};
}

juce::ValueTree QexProcessor::harmonyToTree (const HarmonyData& harmony, const juce::String& scaleName)
{
    juce::ValueTree h ("HARMONY"); juce::StringArray c, m;
    for (int i = 0; i < harmony.degrees; ++i) c.add (juce::String (harmony.cents[(size_t) i], 6));
    for (int i = 0; i < harmony.memoryCount; ++i) m.add (juce::String (harmony.memory[(size_t) i]));
    h.setProperty ("scale", c.joinIntoString (" "), nullptr); h.setProperty ("scaleName", scaleName, nullptr); h.setProperty ("chord", m.joinIntoString (" "), nullptr); return h;
}

juce::ValueTree QexProcessor::createState (bool project)
{
    auto state = apvts.copyState();
    state.setProperty ("version", kStateVersion, nullptr);
    state.setProperty ("patchName", patchName, nullptr);
    state.setProperty ("effectOrder", orderToText (effectOrder), nullptr);
    state.setProperty ("lockedParts", (int) lockedParts, nullptr);
    state.removeProperty ("userTable", nullptr);
    for (const char* type : { "MODULATION", "SEQUENCES", "HARMONY", "MORPH_A", "MORPH_B" }) while (state.getChildWithName (type).isValid()) state.removeChild (state.getChildWithName (type), nullptr);
    state.appendChild (modsToTree (mods), nullptr);
    state.appendChild (sequencesToTree (sequences), nullptr);
    state.appendChild (harmonyToTree (harmony, scaleName), nullptr);
    for (int side : { 0, 1 }) if (hasMorph (side)) { auto t = soundToTree (side ? morph->b : morph->a, side ? "MORPH_B" : "MORPH_A"); t.setProperty ("name", morphName (side), nullptr); state.appendChild (t, nullptr); }
    if (project) state.setProperty ("presetKey", presetKey, nullptr); else state.removeProperty ("presetKey", nullptr);
    if (project)   // belongs to the studio, not to the sound, so patch files leave it out
    {
        juce::StringArray m;
        for (int cc = 0; cc < 128; ++cc) if (const auto& t = ccMap[(size_t) cc]; t.index >= 0) m.add (juce::String (cc) + ":" + juce::String (t.voice) + ":" + (t.voice < 0 ? globalParams[(size_t) t.index].id : voiceParams[(size_t) t.index].id));
        state.setProperty ("midiMap", m.joinIntoString (" "), nullptr); state.setProperty ("interfaceScale", interfaceScale, nullptr);
    }
    else { state.removeProperty ("midiMap", nullptr); state.removeProperty ("interfaceScale", nullptr); }
    for (const char* p : { "userTableFrame", "userTableName", "presetCategory", "presetTags", "presetNotes" }) state.removeProperty (p, nullptr);
    if (! frames.empty())
    {
        const auto flat = WaveEdit::flatten (frames);
        const juce::MemoryBlock raw (flat.data(), flat.size() * sizeof (float));
        state.setProperty ("userTable", raw.toBase64Encoding(), nullptr);
        state.setProperty ("userTableFrame", WaveEdit::kSize, nullptr);
        state.setProperty ("userTableName", wavetableName, nullptr);
    }
    return state;
}

void QexProcessor::applyState (const juce::ValueTree& state, bool project)
{
    if (project)
    {
        forgetAllControllers(); armed = {};
        for (const auto& item : juce::StringArray::fromTokens (state["midiMap"].toString(), " ", ""))
        {
            const auto f = juce::StringArray::fromTokens (item, ":", ""); if (f.size() != 3) continue;
            const int cc = f[0].getIntValue(), v = f[1].getIntValue(), i = v < 0 ? findGlobalParam (f[2].toRawUTF8()) : findVoiceParam (f[2].toRawUTF8());
            if (canLearn (cc) && v >= -1 && v <= kNumVoices && i >= 0) ccMap[(size_t) cc] = { i, v };
        }
        presetKey = state["presetKey"].toString();
        updateTimer(); const double scale = state.getProperty ("interfaceScale", 1.0); interfaceScale = std::isfinite (scale) ? juce::jlimit (0.75, 1.5, scale) : 1.0;
    }
    std::array<float, GP::count> keep {}; for (int i = 0; i < GP::count; ++i) keep[(size_t) i] = globalParam (i)->getValue();
    // Start from defaults, so a state saved before a parameter existed loads predictably.
    for (auto* p : getParameters()) p->setValueNotifyingHost (p->getDefaultValue());
    apvts.replaceState (state);
    if (! project) for (int i = 0; i < GP::count; ++i) if (staysOnLoad (i)) globalParam (i)->setValueNotifyingHost (keep[(size_t) i]);
    mods = modsFromTree (state.getChildWithName ("MODULATION")); commitModulation (false);
    sequences = sequencesFromTree (state.getChildWithName ("SEQUENCES")); commitSequences (false);
    {
        const auto h = state.getChildWithName ("HARMONY"); harmony = HarmonyData(); scaleName = h["scaleName"].toString();
        const auto c = juce::StringArray::fromTokens (h["scale"].toString(), " ", ""), m = juce::StringArray::fromTokens (h["chord"].toString(), " ", "");
        bool ok = c.size() > 0 && c.size() <= 127; for (auto& x : c) ok = ok && std::isfinite (x.getDoubleValue()) && std::abs (x.getDoubleValue()) <= 20000;
        if (ok && c[c.size() - 1].getDoubleValue() > 0) { harmony.degrees = c.size(); for (int i = 0; i < c.size(); ++i) harmony.cents[(size_t) i] = c[i].getDoubleValue(); }
        if (m.size() > 0 && m.size() <= 8) { harmony.memoryCount = m.size(); for (int i = 0; i < m.size(); ++i) harmony.memory[(size_t) i] = juce::jlimit (0, 127, m[i].getIntValue()); }
        commitHarmony (false);
    }
    for (int side : { 0, 1 })
    {
        const auto t = state.getChildWithName (side ? "MORPH_B" : "MORPH_A"); morphStored[(size_t) side] = t.isValid(); morphNames[(size_t) side] = t["name"].toString();
        if (t.isValid()) soundFromTree (t, side ? morph->b : morph->a);
    }
    morph->ready = morphStored[0] && morphStored[1]; engine.setMorph (*morph);
    lockedParts = (unsigned) juce::jlimit (0, (1 << SoundPart::count) - 1, (int) state.getProperty ("lockedParts", 0));
    patchName = state.getProperty ("patchName", "Init").toString();
    effectOrder = orderFromText (state["effectOrder"].toString());
    commitEffectOrder (false);
    juce::MemoryBlock raw;
    if (state.hasProperty ("userTable") && raw.fromBase64Encoding (state["userTable"].toString()) && raw.getSize() >= 64 && raw.getSize() <= 64 * 2048 * sizeof (float))
    {
        std::vector<float> s (raw.getSize() / sizeof (float));
        std::memcpy (s.data(), raw.getData(), s.size() * sizeof (float));
        setUserTable (WaveEdit::fromAudio (s.data(), (int) s.size(), juce::jlimit (16, 2048, (int) state.getProperty ("userTableFrame", 2048))), state.getProperty ("userTableName").toString());
    }
    else if (userTable != nullptr)
    {
        engine.setUserWavetable (nullptr);
        retired.push_back ({ std::move (userTable), engine.blockCount() });
        userTable.reset(); frames.clear(); framesDirty = false; wavetableName.clear();
    }
}

void QexProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (const auto xml = createState (true).createXml()) copyXmlToBinary (*xml, dest);
}

void QexProcessor::setStateInformation (const void* data, int size)
{
    if (const auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) applyState (juce::ValueTree::fromXml (*xml), true);
}

bool QexProcessor::savePatchFile (const juce::File& f)
{
    patchName = f.getFileNameWithoutExtension();
    const auto xml = createState (false).createXml();
    return xml != nullptr && xml->writeTo (f);
}

bool QexProcessor::loadPatchFile (const juce::File& f)
{
    const auto xml = juce::XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()) || xml->getChildByName ("PARAM") == nullptr) return false;
    applyState (juce::ValueTree::fromXml (*xml), false);
    return true;
}

juce::AudioProcessorEditor* QexProcessor::createEditor() { return new QexEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new QexProcessor(); }
