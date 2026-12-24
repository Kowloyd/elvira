// Exercises the interface with the real processor. Optional argument: folder for screenshots.
#include "Plugin/PluginEditor.h"
#include <cstdio>
#include <ctime>

static int failures = 0;
static void check (bool ok, const juce::String& t) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", t.toRawUTF8()); failures += ! ok; }

template <typename C> static void collect (juce::Component& root, juce::Array<C*>& out)
{
    for (auto* c : root.getChildren()) { if (auto* x = dynamic_cast<C*> (c)) out.add (x); collect (*c, out); }
}

static void run (QexProcessor& p, double seconds, std::initializer_list<int> notes)
{
    juce::AudioBuffer<float> b (2, 512);
    bool first = true;
    for (int i = 0; i < (int) (seconds * 48000 / 512); ++i)
    {
        juce::MidiBuffer m;
        if (first) for (int n : notes) m.addEvent (juce::MidiMessage::noteOn (1, n, 0.9f), 0);
        first = false;
        p.processBlock (b, m);
    }
}

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI init;
    // On the heap, as in a host: a processor is close to one megabyte, the whole stack on Windows.
    const auto owned = std::make_unique<QexProcessor>(); auto& proc = *owned;
    proc.setRateAndBufferSizeDetails (48000, 512); proc.prepareToPlay (48000, 512);
    QexEditor editor (proc);

    const auto presetDir = juce::File::createTempFile ("browser"); proc.presets.setFolder (presetDir);
    juce::Array<ParamControl*> controls; collect (editor, controls);
    std::array<int, qe::VP::count> seen {}; std::array<int, qe::GP::count> seenG {};
    controls.removeIf ([&proc] (ParamControl* c) { return c->findParentComponentOfClass<WavePage>() != nullptr || c->findParentComponentOfClass<PerformPage>() != nullptr && c->param() != proc.globalParam (qe::GP::mph) && c->param() != proc.globalParam (qe::GP::mphOn); });   // that page repeats controls on purpose
    for (auto* c : controls)
        for (int i = 0; i < qe::VP::count; ++i) if (c->param() == proc.voiceParam (0, i)) ++seen[(size_t) i];
    for (auto* c : controls)
        for (int i = 0; i < qe::GP::count; ++i) if (c->param() == proc.globalParam (i)) ++seenG[(size_t) i];
    int missing = 0;
    for (int i = 0; i < qe::VP::count; ++i) if (seen[(size_t) i] != 1) { ++missing; std::printf ("     %s has %d controls\n", qe::voiceParams[(size_t) i].id, seen[(size_t) i]); }
    for (int i = 0; i < qe::GP::count; ++i) if (seenG[(size_t) i] != 1) { ++missing; std::printf ("     %s has %d controls\n", qe::globalParams[(size_t) i].id, seenG[(size_t) i]); }
    check (missing == 0, "every parameter has exactly one control (" + juce::String (controls.size()) + ")");

    // Linked and single-voice editing through the real slider
    juce::Array<juce::Slider*> sliders; collect (editor, sliders);
    juce::Slider* cutoff = nullptr;
    for (auto* s : sliders) if (s->getTitle() == "Filter Cutoff") cutoff = s;
    auto hz = [&] (int v) { auto* q = proc.voiceParam (v, qe::VP::fCut); return q->convertFrom0to1 (q->getValue()); };
    if (cutoff != nullptr)
    {
        cutoff->setValue (1000, juce::sendNotificationSync);
        check (std::abs (hz (0) - 1000) < 1 && std::abs (hz (7) - 1000) < 1, "linked edit reaches all voices");
        juce::Array<juce::ToggleButton*> toggles; collect (editor, toggles);
        for (auto* t : toggles) if (t->getButtonText() == "Edit all voices") { t->setToggleState (false, juce::sendNotificationSync); }
        cutoff->setValue (300, juce::sendNotificationSync);
        check (std::abs (hz (0) - 300) < 1 && std::abs (hz (7) - 1000) < 1, "unlinked edit changes one voice");
    }
    else check (false, "cutoff control found");

    // Patchbay: draw a cable with the mouse handler's own function, edit, undo by removal
    proc.loadStarterPatch (0);
    auto& page = editor.getPanel().modulationPage();
    editor.getPanel().showPage (1);
    const int slot = page.connect (qe::ModSrc::Lfo1, qe::VP::fCut);
    check (slot >= 0 && proc.mods.slots[(size_t) slot].active() && page.selected() == slot, "cable connects and is selected");
    check (page.connect (qe::ModSrc::Lfo1, qe::VP::fCut) == slot, "the same cable is not added twice");
    juce::Slider* amount = nullptr; sliders.clear(); collect (editor, sliders);
    for (auto* s : sliders) if (s->getTitle() == "Connection Amount") amount = s;
    if (amount) amount->setValue (-0.5, juce::sendNotificationSync);
    check (amount && std::abs (proc.mods.slots[(size_t) slot].amount + 0.5) < 1e-6, "amount dial edits the cable");
    run (proc, 0.3, { 60 });
    check (proc.live().modulation().activeCount() == 1, "the audio engine received it");
    page.removeSelected(); run (proc, 0.1, {});
    check (proc.live().modulation().activeCount() == 0, "removed again");
    editor.getPanel().showPage (0);

    // Patch file round trip
    const auto file = juce::File::createTempFile ("qexpatch");
    proc.loadStarterPatch (3); check (proc.savePatchFile (file), "patch file saved");
    const float before = hz (2); proc.loadStarterPatch (0);
    check (proc.loadPatchFile (file) && std::abs (hz (2) - before) < 0.01f, "patch file restored");
    proc.loadStarterPatch (11); proc.mods.drawn[1][5] = 0.123f; proc.savePatchFile (file); const auto was = proc.mods; proc.loadStarterPatch (0); proc.loadPatchFile (file);
    bool same = std::abs (proc.mods.drawn[1][5] - 0.123f) < 1e-3f;
    for (size_t i = 0; i < was.slots.size(); ++i) { const auto &x = was.slots[i], &y = proc.mods.slots[i]; same = same && x.on == y.on && x.source == y.source && x.dest == y.dest && x.sourceVoice == y.sourceVoice && x.targetVoice == y.targetVoice && std::abs (x.amount - y.amount) < 1e-9; }
    check (same && was.slots[10].source != 0, "connections and drawn shapes survive a patch file");
    file.deleteFile();

    // Sequences: generate, save, restore, and record from the keyboard
    auto& sp = editor.getPanel().sequencerPage();
    editor.getPanel().showPage (2);
    sp.generate(); int gates = 0; for (auto& s : proc.sequences.seq[0].steps) gates += s.gate;
    check (gates > 3, "Generate writes a sequence (" + juce::String (gates) + " notes)");
    proc.loadStarterPatch (15); proc.sequences.seq[6].steps[31].pitch = -0.25f; proc.savePatchFile (file); const auto seqs = proc.sequences; proc.loadStarterPatch (0); proc.loadPatchFile (file); bool eq = true;
    for (size_t v = 0; v < 8; ++v) for (size_t i = 0; i < 32; ++i) { const auto &a = seqs.seq[v].steps[i], &b = proc.sequences.seq[v].steps[i]; eq = eq && a.on == b.on && a.gate == b.gate && a.accent == b.accent && a.glide == b.glide && a.note == b.note && a.ratchet == b.ratchet && std::abs (a.pitch - b.pitch) < 1e-4f && std::abs (a.length - b.length) < 1e-4f && std::abs (a.velocity - b.velocity) < 1e-4f && std::abs (a.probability - b.probability) < 1e-4f && std::abs (a.mod - b.mod) < 1e-4f; }
    check (eq && seqs.seq[0].steps[0].gate, "sequences survive a patch file"); file.deleteFile();
    proc.loadStarterPatch (0); proc.setRecording (0); run (proc, 0.2, { 65 }); proc.setRecording (-1);
    check (proc.sequences.seq[0].steps[0].gate && proc.sequences.seq[0].steps[0].note == 65, "a played key is recorded");
    // Effect order: move a module, save, restore
    auto& fp = editor.getPanel().effectsPage(); fp.showModule (qe::MFx::Hall); fp.moveModule (-1); fp.moveModule (-1); const auto moved = proc.effectOrder;
    check (moved != qe::defaultOrder() && qe::isValidOrder (moved), "a master module moves in the rack");
    proc.savePatchFile (file); proc.loadStarterPatch (0); const bool back = proc.effectOrder == qe::defaultOrder(); proc.loadPatchFile (file); check (back && proc.effectOrder == moved, "the effect order survives a patch file"); file.deleteFile();
    // Harmony, morph and randomize
    auto turn = [&] (int g, float v) { auto* q = proc.globalParam (g); q->setValueNotifyingHost (q->convertTo0to1 (v)); }; auto valueOf = [&] (int g) { auto* q = proc.globalParam (g); return q->convertFrom0to1 (q->getValue()); };
    const auto scl = juce::File::createTempFile (".scl"); scl.replaceWithText ("! t.scl\nFive notes\n 5\n!\n 240.0\n 480.0\n 3/2\n 960.0\n 2/1\n"); check (proc.loadScale (scl).isEmpty() && proc.harmony.degrees == 5 && proc.scaleName == "Five notes", "a Scala scale is imported");
    scl.replaceWithText ("nonsense"); check (proc.loadScale (scl).isNotEmpty() && proc.harmony.degrees == 5, "a damaged scale is refused and the old one stays"); scl.deleteFile();
    auto keys = [&] (bool on) { juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; for (int n : { 50, 55, 64 }) m.addEvent (on ? juce::MidiMessage::noteOn (1, n, 0.8f) : juce::MidiMessage::noteOff (1, n), 0); proc.processBlock (b, m); };
    proc.harmony.memory = { 0, 5, 14 }; proc.harmony.memoryCount = 3; proc.commitHarmony();
    proc.loadStarterPatch (3); proc.storeMorph (0); proc.loadStarterPatch (11); proc.storeMorph (1); proc.loadStarterPatch (0); proc.lockedParts = 5;
    proc.savePatchFile (file); const auto harmonyWas = proc.harmony; const auto nameA = proc.morphName (0);
    { const auto second = std::make_unique<QexProcessor>(); auto& other = *second; other.loadPatchFile (file); other.recallMorph (1); qe::SoundState x, y; proc.recallMorph (1); proc.captureSound (x); other.captureSound (y); double d = 0; for (size_t v = 0; v < 8; ++v) for (size_t i = 0; i < qe::VP::count; ++i) d = std::max (d, std::abs (x.params.voice[v][i] - y.params.voice[v][i]) / (qe::voiceParams[i].max - qe::voiceParams[i].min)); bool wires = true; for (size_t i = 0; i < x.mods.slots.size(); ++i) wires &= x.mods.slots[i].source == y.mods.slots[i].source && x.mods.slots[i].dest == y.mods.slots[i].dest && std::abs (x.mods.slots[i].amount - y.mods.slots[i].amount) < 1e-6;
      check (d < 1e-5 && wires && other.harmony.memoryCount == 3 && std::equal (harmonyWas.memory.begin(), harmonyWas.memory.begin() + 3, other.harmony.memory.begin()) && other.harmony.degrees == 5 && std::abs (other.harmony.cents[2] - 701.955) < 1e-3 && other.lockedParts == 5 && other.morphName (0) == nameA, "scale, chord, locks and both morph sounds survive a patch file"); } file.deleteFile();
    turn (qe::GP::mphOn, 1); turn (qe::GP::mph, 0.5f); run (proc, 0.5, { 48, 55 }); check (std::abs (proc.live().morphView() - 0.5) < 1e-3, "the engine morphs"); proc.loadStarterPatch (4); check (valueOf (qe::GP::mphOn) == 0, "loading a patch leaves the morph");
    editor.getPanel().showPage (0);
    proc.loadStarterPatch (argc > 2 ? 10 : 9);
    run (proc, 3.0, { 36, 43, 50, 57 });
    // Wavetable editor: every operation through the page, then to the engine, a file and a patch
    {
        auto& wp = editor.getPanel().wavePage(); editor.getPanel().showPage (6); proc.loadStarterPatch (0); wp.start (1); check (proc.userFrames().size() == 16, "the editor starts from a built-in table");
        wp.useInOscillator(); run (proc, 0.2, { 57 }); wp.start (5); wp.addFrame (true); wp.applyShape (qe::WaveEdit::Saw); wp.blend(); check (proc.userFrames().size() == 16, "blend fills the table"); wp.moveFrame (-1); wp.addFrame (false); wp.deleteFrame(); wp.applyProcess (qe::WaveEdit::Smooth); const auto now = proc.userFrames();
        wp.undo (true); const bool different = proc.userFrames() != now; wp.undo (false); check (different && proc.userFrames() == now, "undo and redo");
        const auto wav = juce::File::createTempFile (".wav"); check (proc.exportUserWavetable (wav) && proc.loadUserWavetable (wav).isEmpty(), "export and import"); double d = 0; for (size_t i = 0; i < now.size() && i < proc.userFrames().size(); ++i) for (size_t k = 0; k < now[i].size(); ++k) d = std::max (d, (double) std::abs (now[i][k] - proc.userFrames()[i][k])); check (proc.userFrames().size() == now.size() && d < 1e-5, "the file holds the same frames: " + juce::String (d, 8)); wav.deleteFile();
        const auto pf = juce::File::createTempFile ("qexpatch"); proc.savePatchFile (pf); const auto kept = proc.userFrames(); wp.start (0); proc.loadPatchFile (pf); wp.refresh(); check (proc.userFrames() == kept, "the table is saved with the patch"); pf.deleteFile();
        for (int i = 0; i < 40; ++i) wp.applyProcess (qe::WaveEdit::Invert); run (proc, 0.2, { 57 }); check (proc.flushUserTable(), "forty edits without audio, then the last one arrives");
        proc.loadStarterPatch (0); editor.getPanel().showPage (0);
    }

    // Preset browser and manager, in a folder of their own
    {
        const auto dir = juce::File::createTempFile ("presets"); dir.createDirectory(); auto& pm = proc.presets; pm.setFolder (dir.getChildFile ("Presets")); auto& bp = editor.getPanel().presetPage(); editor.getPanel().showPage (7); using F = PresetManager::Filter;
        bp.setFilter ({}); check (bp.numShown() == 300, "300 factory presets in the browser"); F f; f.category = "Cinematic"; bp.setFilter (f); check (bp.numShown() == 35, "category filter"); f = {}; f.search = "bell dark"; bp.setFilter (f); const int some = bp.numShown(); f.search = "zzzz"; bp.setFilter (f); check (some > 0 && some < 40 && bp.numShown() == 0, "search: " + juce::String (some)); f = {}; f.tag = "bass"; bp.setFilter (f); check (bp.numShown() >= 8, "tag filter: " + juce::String (bp.numShown()));
        f = {}; f.category = "Rhythmic Sequences"; bp.setFilter (f); bp.step (1); const auto one = proc.presetKey; bp.step (1); const auto two = proc.presetKey; bp.step (-1); check (one.isNotEmpty() && one != two && proc.presetKey == one, "previous and next");
        // The sound of a preset: saved, loaded in another instance, compared value by value
        auto distance = [] (QexProcessor& a, QexProcessor& b) { qe::SoundState x, y; a.captureSound (x); b.captureSound (y); double d = 0; for (size_t v = 0; v < 8; ++v) for (size_t i = 0; i < qe::VP::count; ++i) d = std::max (d, std::abs (x.params.voice[v][i] - y.params.voice[v][i]) / (qe::voiceParams[i].max - qe::voiceParams[i].min)); for (size_t i = 0; i < qe::GP::count; ++i) if (i != qe::GP::gPlay && i != qe::GP::mph) d = std::max (d, std::abs (x.params.global[i] - y.params.global[i]) / (qe::globalParams[i].max - qe::globalParams[i].min)); for (size_t i = 0; i < x.mods.slots.size(); ++i) { const auto &m = x.mods.slots[i], &n = y.mods.slots[i]; if (m.source != n.source || m.dest != n.dest || m.targetVoice != n.targetVoice || std::abs (m.amount - n.amount) > 1e-6) d = 9; } for (size_t v = 0; v < 8; ++v) for (size_t i = 0; i < 32; ++i) { const auto &m = x.sequences.seq[v].steps[i], &n = y.sequences.seq[v].steps[i]; if (m.note != n.note || m.gate != n.gate || std::abs (m.length - n.length) > 1e-4) d = 9; } if (x.order != y.order) d = 9; return d; };
        const auto second = std::make_unique<QexProcessor>(); second->presets.setFolder (dir.getChildFile ("Presets")); double worst = 0; juce::String worstName;
        for (int i = 0; i < 300; i += 7) { const auto e = pm.all()[(size_t) i]; pm.load (e); const auto file = dir.getChildFile ("x.qexpatch"); pm.exportPreset (e, file); second->loadPatchFile (file); const double d = distance (proc, *second); if (d > worst) { worst = d; worstName = e.name; } if (proc.harmony.degrees != second->harmony.degrees && valueOf (qe::GP::mtSystem) > 3.5f) worst = 9; }
        check (worst < 1e-5, "every seventh factory preset, exported and opened elsewhere, is the same sound " + worstName);
        const auto factory = pm.all()[12]; juce::String key; check (pm.duplicate (factory, &key).isEmpty() && pm.get (key) != nullptr && pm.get (key)->category == factory.category, "duplicate a factory preset"); check (pm.change (factory, {}).isNotEmpty() && pm.remove (factory).isNotEmpty(), "factory presets are protected");
        pm.load (pm.all()[40]); auto* cut = proc.voiceParam (0, qe::VP::fCut); cut->setValueNotifyingHost (0.4321f); check (pm.save ({ "My / Test: 1", "Live set", "My own", "Dark, bass ,dark", "Line one\nline two" }, false).isEmpty(), "save"); const auto mine = proc.presetKey; const auto* e = pm.get (mine);
        check (e != nullptr && e->tags == "dark,bass" && e->category == "My own" && e->notes.contains ("line two") && pm.categories().contains ("My own") && pm.banks().contains ("Live set"), "name, bank, category, tags and notes are kept"); check (pm.save ({ "My / Test: 1", "Live set", {}, {}, {} }, false).isNotEmpty(), "nothing is overwritten unasked");
        proc.loadStarterPatch (0); pm.load (*pm.get (mine)); check (std::abs (cut->getValue() - 0.4321f) < 1e-5f, "load");
        pm.setFavourite (*pm.get (mine), true); pm.setFavourite (factory, true); check (pm.change (*pm.get (mine), { "Renamed", "Second bank", "Cinematic", "x", "" }).isEmpty() && pm.get (mine) == nullptr && pm.get ("user/Second bank/Renamed") != nullptr && proc.presetKey == "user/Second bank/Renamed", "rename and move"); second->presets.rescan(); f = {}; f.source = F::Favourites; check (second->presets.find (f).size() == 2, "favourites survive a restart and a rename");
        juce::String copy; pm.duplicate (*pm.get ("user/Second bank/Renamed"), &copy); check (copy == "user/Second bank/Renamed copy", "duplicate"); const auto bankFile = dir.getChildFile ("Second bank.qexbank"); check (pm.exportBank ("Second bank", bankFile).isEmpty(), "export a bank"); int n = 0; pm.importFiles ({ bankFile }, {}, n); check (n == 2 && pm.get ("user/Second bank 2/Renamed") != nullptr, "import it again beside the first");
        const auto junk = dir.getChildFile ("junk.qexpatch"); junk.replaceWithText ("<QEX"); check (pm.importFiles ({ junk }, {}, n).isNotEmpty() && n == 0, "a damaged file is refused"); { const juce::String evil ("<QEX><PARAM id=\"v1_a_level\" value=\"1\"/></QEX>"); juce::ZipFile::Builder z; z.addEntry (std::make_unique<juce::MemoryInputStream> (evil.toRawUTF8(), evil.getNumBytesAsUTF8(), true), 1, "../../evil.qexpatch", juce::Time()); const auto zf = dir.getChildFile ("evil.qexbank"); { juce::FileOutputStream o (zf); z.writeToStream (o, nullptr); } pm.importFiles ({ zf }, {}, n); check (n == 1 && ! dir.getChildFile ("evil.qexpatch").exists() && ! dir.getParentDirectory().getChildFile ("evil.qexpatch").exists(), "a bank cannot write outside its folder"); }
        const auto bpm = valueOf (qe::GP::gBpm); turn (qe::GP::gBpm, 77); turn (qe::GP::gQuality, 0); pm.load (*pm.get ("user/Second bank/Renamed")); check (std::abs (valueOf (qe::GP::gBpm) - 77) < 0.1f && valueOf (qe::GP::gQuality) == 0, "tempo and quality stay when a preset is loaded"); turn (qe::GP::gBpm, bpm); turn (qe::GP::gQuality, 1);
        pm.load (pm.all()[3]); pm.load (pm.all()[4]); proc.undoRandomize(); check (proc.patchName == pm.all()[3].name, "previous sound"); const auto start = juce::Time::getMillisecondCounterHiRes(); for (int i = 0; i < 30; ++i) pm.load (pm.all()[(size_t) i * 10]); std::printf ("  loading a preset takes %.1f ms\n", (juce::Time::getMillisecondCounterHiRes() - start) / 30);
        dir.deleteRecursively(); pm.rescan(); proc.loadStarterPatch (0); proc.presetKey = {}; editor.getPanel().showPage (0);
    }

    // Checks that need running timers: all inside the one dispatch loop a program can have.
    struct Steps final : juce::Timer
    {
        std::vector<std::pair<std::function<bool()>, std::function<void()>>> list; size_t at = 0; int ticks = 0;
        void timerCallback() override { if (! list[at].first() && ++ticks < 1200) return; ticks = 0; list[at].second(); if (++at == list.size()) { stopTimer(); juce::MessageManager::getInstance()->stopDispatchLoop(); } }
    } steps;
    int waited = 0; auto after = [&waited] (int n) { return [&waited, n] { if (++waited < n) return false; waited = 0; return true; }; };
    float cutWas = 0; qe::SoundState beforeRandom, afterRandom;
    auto send = [&] (int cc, int v) { juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::controllerEvent (3, cc, v), 5); proc.processBlock (b, m); }; auto norm = [&] (int v, int p) { return proc.voiceParam (v, p)->getValue(); };
    std::clock_t drawStart = 0;
    steps.list = {
        { after (1), [&] { proc.setRecording (-1); keys (false); proc.keyboardState.reset(); proc.learnChord (true); keys (true); } },
        { after (4), [&] { keys (false); } },
        { after (4), [&] { check (! proc.isLearningChord() && proc.harmony.memoryCount == 3 && proc.harmony.memory[1] == 5 && proc.harmony.memory[2] == 14 && valueOf (qe::GP::chType) == 0, "a played chord is learned"); } },
        { after (1), [&] { proc.lockedParts = 1u << qe::SoundPart::Filters; cutWas = hz (0); proc.captureSound (beforeRandom); editor.getPanel().performPage().randomize ((1u << qe::SoundPart::count) - 1, -1); check (proc.isRandomizing(), "randomize works in the background"); } },
        { [&] { return ! proc.isRandomizing() && proc.randomMessage != "Listening..."; }, [&]
          {
              proc.captureSound (afterRandom); check (afterRandom.params.voice != beforeRandom.params.voice && std::abs (hz (0) - cutWas) < 0.01f && proc.canUndoRandomize(), "a new sound arrives, the locked filter stays: " + proc.randomMessage);
              proc.undoRandomize(); qe::SoundState undone; proc.captureSound (undone); double d = 0; for (size_t v = 0; v < 8; ++v) for (size_t i = 0; i < qe::VP::count; ++i) d = std::max (d, std::abs (undone.params.voice[v][i] - beforeRandom.params.voice[v][i]) / (qe::voiceParams[i].max - qe::voiceParams[i].min)); for (size_t i = 0; i < qe::GP::count; ++i) d = std::max (d, std::abs (undone.params.global[i] - beforeRandom.params.global[i]) / (qe::globalParams[i].max - qe::globalParams[i].min)); check (d < 1e-5, "undo restores the sound"); proc.lockedParts = 0;
          } },
        // MIDI Learn: one control, linked voices, automation, state
        { after (1), [&] { proc.armMidi ({ qe::VP::fRes, 0 }); check (proc.isWaitingForController(), "a control waits for a controller"); send (74, 64); } },
        { after (4), [&] { check (! proc.isWaitingForController() && proc.controllerFor (qe::VP::fRes, false, 5) == 74 && std::abs (norm (0, qe::VP::fRes) - 64 / 127.0f) < 0.01f && std::abs (norm (7, qe::VP::fRes) - 64 / 127.0f) < 0.01f, "learned, and all linked voices follow"); proc.armMidi ({ qe::VP::fRes, 0 }); send (64, 127); } },
        { after (4), [&] { check (proc.isWaitingForController(), "the pedal cannot be learned"); send (21, 10); } },
        { after (4), [&] { check (proc.controllerFor (qe::VP::fRes, false, 0) == 21 && proc.numControllers() == 1, "a second controller replaces the first"); proc.armMidi ({ qe::GP::mph, -1 }); send (22, 127); } },
        { after (4), [&] { check (std::abs (proc.globalParam (qe::GP::mph)->getValue() - 1) < 0.01f, "a global control is learned");
              juce::MemoryBlock project; proc.interfaceScale = 1.25; proc.getStateInformation (project); const auto f2 = juce::File::createTempFile ("qexpatch"); proc.savePatchFile (f2); const auto text = f2.loadFileAsString(); const auto other = std::make_unique<QexProcessor>(); other->setStateInformation (project.getData(), (int) project.getSize());
              check (other->numControllers() == 2 && other->controllerFor (qe::GP::mph, true, 0) == 22 && std::abs (other->interfaceScale - 1.25) < 1e-9 && ! text.contains ("midiMap"), "learned controllers and size are kept in the project, not in patch files");
              proc.loadPatchFile (f2); check (proc.numControllers() == 2, "a patch file leaves the controllers alone"); f2.deleteFile(); proc.forgetAllControllers(); proc.interfaceScale = 1; check (proc.numControllers() == 0, "all forgotten"); } },
        { after (1), [&] { proc.keyboardState.reset(); } }, { after (8), [] {} } };
    if (const auto file = juce::SystemStats::getEnvironmentVariable ("QEX_DRAW", {}); file.isNotEmpty())   // processor time of the visible window, page by page
    {
        editor.addToDesktop (0); editor.setVisible (true); proc.loadStarterPatch (15); auto* pl = proc.globalParam (qe::GP::gPlay); pl->setValueNotifyingHost (1);
        for (int pg = 0; pg < 8; ++pg) { steps.list.push_back ({ after (1), [&, pg] { editor.getPanel().showPage (pg); } }); steps.list.push_back ({ after (6), [&] { drawStart = std::clock(); } }); steps.list.push_back ({ after (50), [&, pg] { std::printf ("  page %d: %.0f %% of a core\n", pg, 100.0 * (double) (std::clock() - drawStart) / CLOCKS_PER_SEC / 2.5); } }); }
    }
    steps.startTimer (50);
    juce::MessageManager::getInstance()->runDispatchLoop();
    if (argc > 1)
        for (int pg : { 0, 1, 2, 3, 4, 5, 6, 7 })
        {
            editor.getPanel().showPage (pg);
            if (pg == 1) { proc.loadStarterPatch (11); run (proc, 1.0, { 45, 52, 57, 64 }); page.refresh(); page.select (0); }
            if (pg == 2) { proc.loadStarterPatch (15); auto* pl = proc.globalParam (qe::GP::gPlay); pl->setValueNotifyingHost (1); run (proc, 1.3, {}); sp.refresh(); }
            if (pg == 3) { proc.loadStarterPatch (20); run (proc, 1.5, { 33, 40, 48 }); fp.showModule (qe::MFx::TapeEcho); fp.refresh(); }
            if (pg == 4) { proc.loadStarterPatch (24); run (proc, 1.5, { 60, 67 }); editor.getPanel().voicePage().refresh(); }
            if (pg == 0 && argc > 3) { proc.presets.load (*proc.presets.get ("factory/Royal Poly")); run (proc, 0.6, { 48, 55, 64, 71 }); }
            if (pg == 0 && argc <= 3) { proc.learnMode = true; proc.armMidi ({ qe::VP::fCut, 1 }); }
            if (pg == 1) proc.cancelMidiLearn();
            if (pg == 7) { auto& b = editor.getPanel().presetPage(); proc.presets.setFavourite (proc.presets.all()[80], true); proc.presets.setFavourite (proc.presets.all()[77], true); PresetManager::Filter f; f.category = "Cinematic"; b.setFilter (f); b.select ("factory/Brass Citadel", true); editor.getPanel().refreshNow(); }
            if (pg == 6) { proc.loadStarterPatch (0); auto& wp = editor.getPanel().wavePage(); wp.start (0); wp.useInOscillator(); run (proc, 0.5, { 48 }); wp.refresh(); }
            if (pg == 5) { proc.loadStarterPatch (24); proc.lockedParts = 0x84; run (proc, 1.0, { 60 }); editor.getPanel().performPage().refresh(); }
            editor.getPanel().refreshNow(); editor.setSize (1200, 850);
            const auto img = editor.createComponentSnapshot (editor.getLocalBounds());
            const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getChildFile (pg == 7 ? "presets.png" : pg == 6 ? "wavetable.png" : pg == 5 ? "perform.png" : pg == 4 ? "voice.png" : pg == 3 ? "effects.png" : pg == 2 ? "sequencer.png" : pg ? "modulation.png" : "sound.png");
            out.deleteFile(); juce::FileOutputStream s (out); juce::PNGImageFormat().writeImageToStream (img, s);
        }
    if (argc > 1)
        for (int scale : { 75, 100, 150 })
        for (int pg : { 0, 1, 2, 3, 4, 5, 6, 7 })
        {
            editor.getPanel().showPage (pg); editor.setSize (1200 * scale / 100, 850 * scale / 100);
            const auto img = editor.createComponentSnapshot (editor.getLocalBounds());
            const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getChildFile ("panel-" + juce::String (scale) + "-" + juce::String (pg) + ".png");
            out.deleteFile(); juce::FileOutputStream s (out); juce::PNGImageFormat().writeImageToStream (img, s);
        }
    presetDir.deleteRecursively();
    std::printf (failures ? "\n%d checks FAILED\n" : "\nall panel checks passed\n", failures);
    return failures ? 1 : 0;
}
