#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets/StarterPatches.h"
#include <juce_audio_formats/juce_audio_formats.h>

using namespace qe;

static constexpr int kStateVersion = 4;   // 2: modulation connections, drawn LFO shapes. 3: sequences. 4: effect order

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
    events.reserve (4096);
    midiOutput.ensureSize (32768);
}

QexProcessor::~QexProcessor() { stopTimer(); latencyUpdate.cancelPendingUpdate(); }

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
            else if (m.isController())        events.push_back ({ Event::Controller, off, ch, m.getControllerNumber(), m.getControllerValue() / 127.0 });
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
    for (int v = 0; v < kNumVoices; ++v)
        for (int i = 0; i < VP::count; ++i) setValue (voiceParam (v, i), s.voice[(size_t) v][(size_t) i]);
    for (int i = 0; i < GP::count; ++i)
        if (i != GP::gQuality && i != GP::gMpe && i != GP::gTune && i != GP::gBend && i != GP::gMpeBend && i != GP::gClock && i != GP::gBpm && i != GP::gPlay && i != GP::gFollow && i != GP::gMidiOut)   // setup, not sound
            setValue (globalParam (i), s.global[(size_t) i]);
    mods = patchWiring (bank[(size_t) index]);
    commitModulation();
    sequences = bank[(size_t) index].sequences ? bank[(size_t) index].sequences() : SequencePatch();
    commitSequences();
    effectOrder = defaultOrder();
    commitEffectOrder();
    patchName = bank[(size_t) index].name;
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
    if (s >= 0) startTimerHz (30); else if (isTimerRunning()) { timerCallback(); stopTimer(); }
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
}

// One line of text per step: flags, note, pitch, length, velocity, probability, value, ratchet.
juce::ValueTree QexProcessor::sequencesToTree() const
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

void QexProcessor::sequencesFromTree (const juce::ValueTree& t)
{
    sequences = SequencePatch();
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
    commitSequences (false);
}

juce::ValueTree QexProcessor::modsToTree() const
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

void QexProcessor::modsFromTree (const juce::ValueTree& t)
{
    mods = ModPatch();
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
    commitModulation (false);
}

void QexProcessor::copyVoiceToAll (int voice)
{
    for (int v = 0; v < kNumVoices; ++v)
        if (v != voice)
            for (int i = 0; i < VP::count; ++i) if (i < VP::sqOn || i > VP::vArp) voiceParam (v, i)->setValueNotifyingHost (voiceParam (voice, i)->getValue());   // the sound, not the sequence
}

void QexProcessor::setUserFrames (std::vector<float> samples, int frameSize)
{
    auto table = Wavetable::fromAudio (samples.data(), (int) samples.size(), frameSize);
    if (! table) return;
    engine.setUserWavetable (table.get());
    const unsigned now = engine.blockCount();
    retired.erase (std::remove_if (retired.begin(), retired.end(), [now] (const Retired& r) { return now - r.atBlock > 2; }), retired.end());
    if (userTable) retired.push_back ({ userTable, now });
    userTable = std::move (table);
    userSamples = std::move (samples);
    userFrameSize = frameSize;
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
    setUserFrames (std::move (s), juce::jmin (2048, n));
    wavetableName = file.getFileNameWithoutExtension();
    return {};
}

juce::ValueTree QexProcessor::createState()
{
    auto state = apvts.copyState();
    state.setProperty ("version", kStateVersion, nullptr);
    state.setProperty ("patchName", patchName, nullptr);
    { juce::StringArray o; for (int k : effectOrder) o.add (juce::String (k)); state.setProperty ("effectOrder", o.joinIntoString (" "), nullptr); }
    state.removeProperty ("userTable", nullptr);
    while (state.getChildWithName ("MODULATION").isValid()) state.removeChild (state.getChildWithName ("MODULATION"), nullptr);
    state.appendChild (modsToTree(), nullptr);
    while (state.getChildWithName ("SEQUENCES").isValid()) state.removeChild (state.getChildWithName ("SEQUENCES"), nullptr);
    state.appendChild (sequencesToTree(), nullptr);
    if (! userSamples.empty())
    {
        const juce::MemoryBlock raw (userSamples.data(), userSamples.size() * sizeof (float));
        state.setProperty ("userTable", raw.toBase64Encoding(), nullptr);
        state.setProperty ("userTableFrame", userFrameSize, nullptr);
        state.setProperty ("userTableName", wavetableName, nullptr);
    }
    return state;
}

void QexProcessor::applyState (const juce::ValueTree& state)
{
    // Start from defaults, so a state saved before a parameter existed loads predictably.
    for (auto* p : getParameters()) p->setValueNotifyingHost (p->getDefaultValue());
    apvts.replaceState (state);
    modsFromTree (state.getChildWithName ("MODULATION"));
    sequencesFromTree (state.getChildWithName ("SEQUENCES"));
    patchName = state.getProperty ("patchName", "Init").toString();
    effectOrder = defaultOrder();
    {
        const auto o = juce::StringArray::fromTokens (state["effectOrder"].toString(), " ", ""); EffectOrder e {};
        if (o.size() == (int) e.size()) { for (size_t i = 0; i < e.size(); ++i) e[i] = o[(int) i].getIntValue(); if (isValidOrder (e)) effectOrder = e; }
    }
    commitEffectOrder (false);
    juce::MemoryBlock raw;
    if (state.hasProperty ("userTable") && raw.fromBase64Encoding (state["userTable"].toString()) && raw.getSize() >= 64 && raw.getSize() <= 64 * 2048 * sizeof (float))
    {
        std::vector<float> s (raw.getSize() / sizeof (float));
        std::memcpy (s.data(), raw.getData(), s.size() * sizeof (float));
        setUserFrames (std::move (s), juce::jlimit (16, 2048, (int) state.getProperty ("userTableFrame", 2048)));
        wavetableName = state.getProperty ("userTableName").toString();
    }
    else if (userTable != nullptr)
    {
        engine.setUserWavetable (nullptr);
        retired.push_back ({ std::move (userTable), engine.blockCount() });
        userTable.reset(); userSamples.clear(); wavetableName.clear();
    }
}

void QexProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (const auto xml = createState().createXml()) copyXmlToBinary (*xml, dest);
}

void QexProcessor::setStateInformation (const void* data, int size)
{
    if (const auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) applyState (juce::ValueTree::fromXml (*xml));
}

bool QexProcessor::savePatchFile (const juce::File& f)
{
    patchName = f.getFileNameWithoutExtension();
    const auto xml = createState().createXml();
    return xml != nullptr && xml->writeTo (f);
}

bool QexProcessor::loadPatchFile (const juce::File& f)
{
    const auto xml = juce::XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return false;
    applyState (juce::ValueTree::fromXml (*xml));
    return true;
}

juce::AudioProcessorEditor* QexProcessor::createEditor() { return new QexEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new QexProcessor(); }
