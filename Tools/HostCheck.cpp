// Loads the built VST3 through the public plugin interface, exactly as a DAW does,
// and checks sound, state, automation, bus layouts and both sample precisions.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdio>

static int failures = 0;
static void check (bool ok, const juce::String& what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); failures += ! ok; }

template <typename T> static double play (juce::AudioPluginInstance& p, double fs, int block, double seconds, juce::Array<int> notes, juce::AudioBuffer<T>* keep = nullptr)
{
    const int total = (int) (fs * seconds); double sum = 0; int count = 0;
    juce::AudioBuffer<T> b (juce::jmax (1, p.getTotalNumOutputChannels()), block);
    if (keep) keep->setSize (2, total);
    for (int pos = 0; pos + block <= total; pos += block)
    {
        juce::MidiBuffer m;
        if (pos == 0) for (int n : notes) m.addEvent (juce::MidiMessage::noteOn (1, n, 0.8f), 0);
        b.clear(); p.processBlock (b, m);
        for (int i = 0; i < block; ++i)
        {
            const double v = b.getSample (0, i);
            if (! std::isfinite (v) || std::abs (v) > 1.0001) return -1;
            sum += v * v; ++count;
            if (keep) for (int c = 0; c < 2; ++c) keep->setSample (c, pos + i, b.getSample (juce::jmin (c, b.getNumChannels() - 1), i));
        }
    }
    return std::sqrt (sum / juce::jmax (1, count));
}

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2) { std::printf ("usage: qex_hostcheck <plugin.vst3>\n"); return 2; }
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getFullPathName());
    check (found.size() == 1, "host finds one plugin");
    if (found.isEmpty()) return 1;
    check (found[0]->isInstrument, "reported as an instrument: " + found[0]->name);

    auto make = [&] (double fs, int block) { juce::String err; auto i = format.createInstanceFromDescription (*found[0], fs, block, err); if (i == nullptr) std::printf ("  %s\n", err.toRawUTF8()); return i; };
    auto a = make (48000, 512);
    check (a != nullptr, "instance created");
    if (a == nullptr) return 1;
    std::printf ("  %d host parameters\n", a->getParameters().size());

    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        a->releaseResources(); a->setRateAndBufferSizeDetails (fs, 512); a->prepareToPlay (fs, 512);
        const double r = play<float> (*a, fs, 512, 0.6, { 48, 55, 60 });
        check (r > 0.01, juce::String (fs / 1000, 1) + " kHz, rms " + juce::String (r, 3));
    }
    a->releaseResources();
    check (a->supportsDoublePrecisionProcessing(), "64-bit processing offered");
    a->setProcessingPrecision (juce::AudioProcessor::doublePrecision); a->setRateAndBufferSizeDetails (48000, 64); a->prepareToPlay (48000, 64);
    check (play<double> (*a, 48000, 64, 0.5, { 60 }) > 0.01, "64-bit buffers");
    a->releaseResources(); a->setProcessingPrecision (juce::AudioProcessor::singlePrecision);

    auto mono = a->getBusesLayout(); mono.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
    check (mono.outputBuses.size() == 9, "main output and eight voice outputs offered");
    check (a->setBusesLayout (mono), "mono output accepted");
    a->setRateAndBufferSizeDetails (48000, 256); a->prepareToPlay (48000, 256);
    check (play<float> (*a, 48000, 256, 0.4, { 60 }) > 0.01, "mono plays");

    {
        // Voice 1 on its own output: silent in the main output, present on bus 2.
        auto v = make (48000, 256); auto lay = v->getBusesLayout(); for (auto& b : lay.outputBuses) b = juce::AudioChannelSet::stereo(); const bool all = v->setBusesLayout (lay); check (all, "all outputs enabled: " + juce::String (v->getTotalNumOutputChannels()) + " channels");
        for (auto* p : v->getParameters()) if (p->getName (100) == "V1 Voice Chain") p->setValue (1.0f);
        v->prepareToPlay (48000, 256); juce::AudioBuffer<float> x (v->getTotalNumOutputChannels(), 256); double mainRms = 0, own = 0; for (int i = 0; i < 80; ++i) { juce::MidiBuffer m; if (i == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.9f), 0); x.clear(); v->processBlock (x, m); mainRms += x.getRMSLevel (0, 0, 256); own += x.getRMSLevel (2, 0, 256); }
        check (own / 80 > 0.02 && mainRms / 80 < 1e-6, "voice 1 plays on its own output: " + juce::String (own / 80, 3) + ", main " + juce::String (mainRms / 80, 5));
    }

    // State: change many parameters, save, load into a new instance, compare values and sound.
    auto b = make (48000, 512), c = make (48000, 512);
    juce::Random rnd (7);
    int changed = 0;
    for (auto* p : b->getParameters()) if (rnd.nextFloat() < 0.4f && p->getName (100).contains ("V")) { p->setValue (rnd.nextFloat()); ++changed; }
    for (auto* p : b->getParameters()) if (p->getName (100).endsWith ("Enabled") || p->getName (100).endsWith ("Amp Env Amount") || p->getName (100).endsWith (" Level")) p->setValue (1.0f);
    for (auto* p : b->getParameters()) if (p->getName (100).endsWith ("Random Phase")) p->setValue (0.0f);
    b->prepareToPlay (48000, 512); play<float> (*b, 48000, 512, 0.2, {});
    juce::MemoryBlock state; b->getStateInformation (state);
    c->setStateInformation (state.getData(), (int) state.getSize());
    c->prepareToPlay (48000, 512); play<float> (*c, 48000, 512, 0.2, {});
    // Compared as displayed values: switches and menus snap to their steps when stored.
    int compared = 0, wrong = 0;
    for (int i = 0; i < b->getParameters().size(); ++i)
    {
        auto *p = b->getParameters()[i], *q = c->getParameters()[i];
        if (p->getName (100).startsWith ("MIDI CC")) continue;
        ++compared;
        if (p->getText (p->getValue(), 64) != q->getText (q->getValue(), 64)) { ++wrong; std::printf ("     %s: %s / %s\n", p->getName (100).toRawUTF8(), p->getText (p->getValue(), 64).toRawUTF8(), q->getText (q->getValue(), 64).toRawUTF8()); }
    }
    check (wrong == 0, juce::String (changed) + " parameters changed, saved and restored; " + juce::String (compared) + " compared, " + juce::String (wrong) + " wrong");
    juce::AudioBuffer<float> ab, cb;
    b->releaseResources(); c->releaseResources(); b->prepareToPlay (48000, 512); c->prepareToPlay (48000, 512);
    const double rb = play<float> (*b, 48000, 512, 1.0, { 50, 57 }, &ab), rc = play<float> (*c, 48000, 512, 1.0, { 50, 57 }, &cb);
    double diff = 0; for (int i = 0; i < ab.getNumSamples(); ++i) diff = juce::jmax (diff, (double) std::abs (ab.getSample (0, i) - cb.getSample (0, i)));
    check (rb > 0.0005 && rc > 0.0005 && diff < 0.02, "restored instance sounds the same: rms " + juce::String (rb, 4) + " / " + juce::String (rc, 4) + ", largest difference " + juce::String (diff, 6));

    // Host transport: a sequencer plays while the host plays, and sends MIDI.
    struct Transport final : juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (120.0); p.setPpqPosition (ppq); p.setIsPlaying (playing); p.setTimeInSamples ((juce::int64) (ppq * 24000)); return p; }
        double ppq = 0; bool playing = false;
    } transport;
    auto d = make (48000, 256); d->setPlayHead (&transport);
    auto set = [&d] (const char* name, float v) { for (auto* p : d->getParameters()) if (p->getName (100) == name) p->setValue (v); };
    set ("V1 Seq On", 1); set ("V1 Seq Mode", 5.0f / 6.0f); set ("MIDI Output", 1);
    d->prepareToPlay (48000, 256);
    auto roll = [&] (bool playing, int& notes) { juce::AudioBuffer<float> x (2, 256); double sum = 0; notes = 0; transport.playing = playing; for (int i = 0; i < 188; ++i) { juce::MidiBuffer m; x.clear(); d->processBlock (x, m); sum += x.getRMSLevel (0, 0, 256); for (auto e : m) notes += e.getMessage().isNoteOn(); if (playing) transport.ppq += 256 / 24000.0; } return sum / 188; };
    int n0 = 0, n1 = 0; const double quiet = roll (false, n0), loud = roll (true, n1);
    check (quiet < 1e-6 && n0 == 0 && loud > 0.01, "sequencer follows the host transport: rms " + juce::String (quiet, 4) + " stopped, " + juce::String (loud, 4) + " playing");
    check (n1 >= 2 && n1 <= 4, "MIDI output delivers its notes: " + juce::String (n1));
    d.reset();

    const char junk[] = "not a plugin state at all";
    c->setStateInformation (junk, sizeof (junk));
    check (play<float> (*c, 48000, 512, 0.2, { 60 }) >= 0, "damaged state is ignored");

    if (std::unique_ptr<juce::AudioProcessorEditor> ed { a->createEditorAndMakeActive() })
    {
        check (ed->getWidth() > 0, "editor opens at " + juce::String (ed->getWidth()) + " x " + juce::String (ed->getHeight()));
        a->editorBeingDeleted (ed.get());
    }
    else check (false, "editor opens");
    a.reset(); b.reset(); c.reset();
    std::printf (failures ? "\n%d checks FAILED\n" : "\nall host checks passed\n", failures);
    return failures ? 1 : 0;
}
