// Exercises the interface with the real processor. Optional argument: folder for screenshots.
#include "Plugin/PluginEditor.h"
#include <cstdio>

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
    QexProcessor proc;
    proc.setRateAndBufferSizeDetails (48000, 512); proc.prepareToPlay (48000, 512);
    QexEditor editor (proc);

    juce::Array<ParamControl*> controls; collect (editor, controls);
    std::array<int, qe::VP::count> seen {}; std::array<int, qe::GP::count> seenG {};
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
    editor.getPanel().showPage (0);
    proc.loadStarterPatch (argc > 2 ? 10 : 9);
    run (proc, 3.0, { 36, 43, 50, 57 });
    juce::Timer::callAfterDelay (400, [] { juce::MessageManager::getInstance()->stopDispatchLoop(); });   // lets the panel refresh
    juce::MessageManager::getInstance()->runDispatchLoop();
    if (argc > 1)
        for (int pg : { 0, 1, 2, 3 })
        {
            editor.getPanel().showPage (pg);
            if (pg == 1) { proc.loadStarterPatch (11); run (proc, 1.0, { 45, 52, 57, 64 }); page.refresh(); page.select (0); }
            if (pg == 2) { proc.loadStarterPatch (15); auto* pl = proc.globalParam (qe::GP::gPlay); pl->setValueNotifyingHost (1); run (proc, 1.3, {}); sp.refresh(); }
            if (pg == 3) { proc.loadStarterPatch (20); run (proc, 1.5, { 33, 40, 48 }); fp.showModule (qe::MFx::TapeEcho); fp.refresh(); }
            editor.setSize (1200, 850);
            const auto img = editor.createComponentSnapshot (editor.getLocalBounds());
            const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getChildFile (pg == 3 ? "effects.png" : pg == 2 ? "sequencer.png" : pg ? "modulation.png" : "sound.png");
            out.deleteFile(); juce::FileOutputStream s (out); juce::PNGImageFormat().writeImageToStream (img, s);
        }
    if (argc > 1)
        for (int scale : { 75, 100, 150 })
        {
            editor.setSize (1200 * scale / 100, 850 * scale / 100);
            const auto img = editor.createComponentSnapshot (editor.getLocalBounds());
            const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getChildFile ("panel-" + juce::String (scale) + ".png");
            out.deleteFile(); juce::FileOutputStream s (out); juce::PNGImageFormat().writeImageToStream (img, s);
        }
    std::printf (failures ? "\n%d checks FAILED\n" : "\nall panel checks passed\n", failures);
    return failures ? 1 : 0;
}
