#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets/StarterPatches.h"
#include <juce_audio_formats/juce_audio_formats.h>

using namespace qe;

static constexpr int kStateVersion = 2;   // 2: adds modulation connections and drawn LFO shapes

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
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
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
}

QexProcessor::~QexProcessor() { latencyUpdate.cancelPendingUpdate(); }

bool QexProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void QexProcessor::prepareToPlay (double sampleRate, int maxBlock)
{
    scratchL.assign ((size_t) juce::jmax (32, maxBlock), 0.0);
    scratchR.assign (scratchL.size(), 0.0);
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
        engine.process (scratchL.data(), scratchR.data(), n, events.data(), (int) events.size());

        if (buffer.getNumChannels() == 1)
            for (int i = 0; i < n; ++i) buffer.setSample (0, start + i, (T) (0.5 * (scratchL[(size_t) i] + scratchR[(size_t) i])));
        else
            for (int c = 0; c < buffer.getNumChannels(); ++c)
            {
                auto* d = buffer.getWritePointer (c, start);
                const auto& s = c == 0 ? scratchL : scratchR;
                for (int i = 0; i < n; ++i) d[i] = c < 2 ? (T) s[(size_t) i] : T (0);
            }

        int p = scopePos.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) { scope[(size_t) p].store ((float) (0.5 * (scratchL[(size_t) i] + scratchR[(size_t) i])), std::memory_order_relaxed); p = (p + 1) % scopeSize; }
        scopePos.store (p, std::memory_order_release);
        start += n;
        if (start < total) engine.setTransport (engine.getClock().bpm(), engine.getClock().beats(), false);   // the next chunk continues from here
    }
    midi.clear();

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
        if (i != GP::gQuality && i != GP::gMpe && i != GP::gTune && i != GP::gBend && i != GP::gMpeBend && i != GP::gClock && i != GP::gBpm)   // setup, not sound
            setValue (globalParam (i), s.global[(size_t) i]);
    mods = patchWiring (bank[(size_t) index]);
    commitModulation();
    patchName = bank[(size_t) index].name;
}

void QexProcessor::commitModulation (bool tellHost)
{
    ++modVersion;
    engine.setModulation (mods);
    if (tellHost) updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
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
            for (int i = 0; i < VP::count; ++i) voiceParam (v, i)->setValueNotifyingHost (voiceParam (voice, i)->getValue());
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
    state.removeProperty ("userTable", nullptr);
    while (state.getChildWithName ("MODULATION").isValid()) state.removeChild (state.getChildWithName ("MODULATION"), nullptr);
    state.appendChild (modsToTree(), nullptr);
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
    patchName = state.getProperty ("patchName", "Init").toString();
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
