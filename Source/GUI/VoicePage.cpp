#include "VoicePage.h"

using qe::VP; using qe::GP;

static juce::Colour zoneColour (int v) { static const juce::Colour c[] = { look::amber, look::verdigris, look::rust, look::zinc }; return c[v & 3].withMultipliedBrightness (v < 4 ? 1.0f : 0.78f); }
static juce::String keyName (int n) { return juce::MidiMessage::getMidiNoteName (n, true, true, 4); }

// One row per voice, drawn exactly above the keys of the panel's keyboard. Drag an end to move it.
class VoicePage::Zones final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Zones (VoicePage& p) : page (p) { setTitle ("Key zones"); setTooltip ("Drag the end of a bar to set the lowest or highest key of a voice. Double-click for the full range."); }
    static constexpr int kRow = 17;
    static float edge (int note)   // left edge of a key; the keyboard shows C1 (24) to C8 (108)
    {
        static constexpr float white[12] = { 0, 0.65f, 1, 1.65f, 2, 3, 3.6f, 4, 4.65f, 5, 5.7f, 6 };
        if (note <= 24) return 0; if (note > 108) return 1156;
        return ((float) ((note - 24) / 12) * 7 + white[(note - 24) % 12]) * 1156.0f / 50.0f;
    }
    static int noteAt (float x) { if (x < 6) return 0; if (x > 1150) return 127; for (int n = 108; n > 24; --n) if (x >= edge (n)) return n; return 24; }
    int get (int v, int p) const { return juce::roundToInt (page.voiceValue (v, p)); }
    void paint (juce::Graphics& g) override
    {
        const int mode = juce::roundToInt (page.globalValue (GP::gMode));
        g.fillAll (look::recess); g.setColour (look::groove.withAlpha (0.6f)); for (int n = 24; n <= 108; n += 12) g.drawVerticalLine ((int) edge (n), 0, (float) getHeight());
        for (int v = 0; v < 8; ++v)
        {
            const float y = (float) (v * kRow) + 2; const int lo = get (v, VP::vLow), hi = get (v, VP::vHigh); const bool on = get (v, VP::vOn) > 0, drone = mode == 3 || get (v, VP::drOn) > 0;
            const auto bar = juce::Rectangle<float>::leftTopRightBottom (edge (lo), y, juce::jmax (edge (lo) + 6, edge (hi + 1)), y + kRow - 4); const auto col = zoneColour (v).withAlpha (on ? 1.0f : 0.35f);
            if (v == page.ctx.voice) { g.setColour (look::groove.withAlpha (0.5f)); g.fillRect (0.0f, y - 2, (float) getWidth(), (float) kRow); }
            if (lo <= hi) { g.setColour (col.withMultipliedAlpha (mode == 6 ? 0.55f : 0.25f)); g.fillRect (bar); g.setColour (col); g.fillRect (bar.withWidth (3)); g.fillRect (bar.withLeft (bar.getRight() - 3)); }
            juce::String t; t << (v + 1) << "   " << (lo == 0 && hi == 127 ? juce::String ("all keys") : lo > hi ? juce::String ("no keys") : keyName (lo) + " to " + keyName (hi));
            if (drone) { t << "   drone"; if (juce::roundToInt (page.globalValue (GP::drChord)) == 0) t << (get (v, VP::drByHz) ? " " + juce::String (page.voiceValue (v, VP::drFreq), 1) + " Hz" : " " + keyName (get (v, VP::drNote))); }
            g.setColour (on ? look::bone : look::faded); g.setFont (look::print (12.5f)); g.drawText (t, (int) juce::jlimit (0.0f, 900.0f, bar.getX()) + 8, (int) y - 1, 240, kRow - 2, juce::Justification::centredLeft);
        }
        g.setColour (look::groove); g.drawRect (getLocalBounds(), 1);
    }
    void mouseMove (const juce::MouseEvent& e) override { setMouseCursor (std::abs (e.position.x - nearEnd (e)) < 8 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        row = juce::jlimit (0, 7, (int) e.position.y / kRow); page.onSelect (row);
        const float a = edge (get (row, VP::vLow)), b = edge (get (row, VP::vHigh) + 1); const float da = std::abs (e.position.x - a), db = std::abs (e.position.x - b);
        end = da < 12 || db < 12 ? (da <= db ? VP::vLow : VP::vHigh) : -1;
        if (end >= 0) page.proc.voiceParam (row, end)->beginChangeGesture();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (end < 0) return;
        int n = noteAt (e.position.x); n = end == VP::vLow ? juce::jmin (n, get (row, VP::vHigh)) : juce::jmax (n, get (row, VP::vLow));
        auto* p = page.proc.voiceParam (row, end); p->setValueNotifyingHost (p->convertTo0to1 ((float) n)); repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { if (end >= 0) page.proc.voiceParam (row, end)->endChangeGesture(); end = -1; }
    void mouseDoubleClick (const juce::MouseEvent&) override { for (int p : { (int) VP::vLow, (int) VP::vHigh }) { auto* q = page.proc.voiceParam (row, p); q->beginChangeGesture(); q->setValueNotifyingHost (q->getDefaultValue()); q->endChangeGesture(); } repaint(); }
private:
    float nearEnd (const juce::MouseEvent& e) const { const int v = juce::jlimit (0, 7, (int) e.position.y / kRow); const float a = edge (get (v, VP::vLow)), b = edge (get (v, VP::vHigh) + 1); return std::abs (e.position.x - a) < std::abs (e.position.x - b) ? a : b; }
    VoicePage& page; int row = 0, end = -1;
};

VoicePage::VoicePage (EditContext& p, std::function<void (int)> select) : PageBase (p.proc), panel (p), ctx { p.proc, p.voice, false }, onSelect (std::move (select))
{
    using namespace look; auto& c = ctx;
    // Drone of the selected voice
    toggle (c, VP::drOn, false, "On", 200, 8, 50)->setTooltip ("Reserves this voice for a drone. It sounds without keys, beside whatever you play."); toggle (c, VP::drGate, false, "Gate", 256, 8, 62)->setTooltip ("Fades this drone in and out"); toggle (c, VP::drByHz, false, "Set in Hz", 326, 8, 90)->setTooltip ("Tunes the drone by frequency instead of by note");
    int x = 22; const struct { int p; const char* n; } ks[] = { { VP::drNote, "Note" }, { VP::drFreq, "Frequency" }, { VP::drFine, "Fine" }, { VP::drLevel, "Level" }, { VP::drPan, "Pan" }, { VP::drIn, "Fade in" }, { VP::drOut, "Fade out" }, { VP::drDrift, "Drift" }, { VP::drRate, "Drift rate" }, { VP::drMove, "Movement" }, { VP::drMoveRate, "Move rate" } };
    for (auto& k : ks) { knob (c, k.p, false, k.n, amber, x, 40, 66); x += 67; }
    dynamic_cast<Knob*> (voice (VP::drNote))->format = [this] (float v) { return keyName (juce::roundToInt (ctx.proc.voiceParam (0, VP::drNote)->convertFrom0to1 (v))); };
    voice (VP::drDrift)->setTooltip ("Slow random pitch, up to one and a half semitones"); voice (VP::drMove)->setTooltip ("Chance of a jump by a fifth, fourth, octave or whole tone. Glide sets how it gets there.");
    // All drones
    x = 806; menu (c, GP::drChord, true, x + 120, 7, 112)->setTooltip ("Own notes: each drone plays its own pitch. Otherwise they share a chord on the root."); toggle (c, GP::drKeys, true, "Root from keys", x + 240, 8, 130)->setTooltip ("The last key played moves the drones");
    knob (c, GP::drRoot, true, "Root", amber, x, 40, 66); knob (c, GP::drEvolve, true, "Evolution", amber, x + 67, 40, 66)->setTooltip ("Drones wander slowly and separately, over minutes"); toggle (c, GP::drFreeze, true, "Freeze", x + 150, 60, 80)->setTooltip ("Holds drift, movement and evolution where they are");
    // Chord
    toggle (c, GP::chOn, true, "On", 200, 126, 50); menu (c, GP::chType, true, 256, 125, 130); learn.setBounds (392, 125, 62, 22); learn.setTooltip ("Then play a chord: it becomes Memory when all keys are up"); addAndMakeVisible (learn); learn.onClick = [this] { proc.learnChord (! proc.isLearningChord()); };
    x = 22; const struct { int p; const char* n; } cs[] = { { GP::chNotes, "Notes" }, { GP::chInv, "Inversion" }, { GP::chInterval, "Interval" }, { GP::chSpread, "Spread" }, { GP::chStrum, "Strum" }, { GP::chRandom, "Random" } };
    for (auto& k : cs) { knob (c, k.p, true, k.n, verdigris, x, 158, 72); x += 73; }
    global (GP::chRandom)->setTooltip ("Chance that a key plays another chord type"); global (GP::chInterval)->setTooltip ("For Interval stack: the distance between its notes");
    // Tuning
    menu (c, GP::mtSystem, true, 616, 125, 118); menu (c, GP::mtMap, true, 740, 125, 132)->setTooltip ("One step per key: neighbouring keys are neighbouring degrees. Nearest: keys keep their place and are bent to the closest degree."); menu (c, GP::mtRoot, true, 878, 125, 54);
    load.setBounds (940, 125, 92, 22); load.setTooltip ("Scala scale file with 1 to 127 notes"); addAndMakeVisible (load);
    load.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Import scale", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.scl");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& f)
        {
            if (! f.getResult().existsAsFile()) return;
            message = proc.loadScale (f.getResult());
            if (message.isEmpty()) { auto* s = proc.globalParam (GP::mtSystem); s->setValueNotifyingHost (1.0f); }
            repaint();
        });
    };
    // Generative
    menu (c, GP::gnScale, true, 200, 245, 104); menu (c, GP::gnDiv, true, 310, 245, 100)->setTooltip ("Step of the middle voices. Low voices move slower, high ones faster.");
    x = 22; const struct { int p; const char* n; } gs[] = { { GP::gnRoot, "Root" }, { GP::gnRange, "Range" }, { GP::gnDensity, "Density" }, { GP::gnLength, "Length" }, { GP::gnMutate, "Mutation" } };
    for (auto& k : gs) { knob (c, k.p, true, k.n, rust, x, 278, 72); x += 73; }
    global (GP::gnMutate)->setTooltip ("How much of each phrase changes when it returns");
    for (auto [p, g] : { std::pair { (int) GP::drRoot, true }, { (int) GP::gnRoot, true } }) if (g) dynamic_cast<Knob*> (global (p))->format = [this, p = p] (float v) { return keyName (juce::roundToInt (proc.globalParam (p)->convertFrom0to1 (v))); };
    // How keys reach this voice
    menu (c, VP::vMidi, false, 750, 245, 70)->setTooltip ("Independent mode: the MIDI channel that plays this voice. Auto: voice 1 on channel 1, and so on."); knob (c, VP::vLow, false, "Lowest key", zinc, 616, 278, 72); knob (c, VP::vHigh, false, "Highest key", zinc, 692, 278, 72); knob (c, GP::gLayers, true, "Layers", zinc, 790, 278, 66)->setTooltip ("Layer mode: how many voices each key starts");
    for (int p : { (int) VP::vLow, (int) VP::vHigh }) dynamic_cast<Knob*> (voice (p))->format = [this, p] (float v) { return keyName (juce::roundToInt (proc.voiceParam (0, p)->convertFrom0to1 (v))); };
    zones = std::make_unique<Zones> (*this); addAndMakeVisible (*zones); zones->setBounds (22, 482, 1156, 8 * Zones::kRow + 6);
    refresh();
}
VoicePage::~VoicePage() = default;

void VoicePage::rebindVoice() { ctx.voice = panel.voice; for (auto* c : controls) c->rebind(); repaint(); }

void VoicePage::refresh()
{
    const int mode = juce::roundToInt (globalValue (GP::gMode)), chord = juce::roundToInt (globalValue (GP::drChord)), type = juce::roundToInt (globalValue (GP::chType)), system = juce::roundToInt (globalValue (GP::mtSystem)); const bool drone = mode == 3 || voiceValue (ctx.voice, VP::drOn) > 0.5f, hz = voiceValue (ctx.voice, VP::drByHz) > 0.5f;
    voice (VP::drOn)->setRelevant (mode != 3);
    for (int p : { VP::drGate, VP::drFine, VP::drLevel, VP::drPan, VP::drIn, VP::drOut, VP::drDrift, VP::drRate, VP::drMove, VP::drMoveRate }) voice (p)->setRelevant (drone);
    voice (VP::drByHz)->setRelevant (drone && chord == 0); voice (VP::drNote)->setRelevant (drone && chord == 0 && ! hz); voice (VP::drFreq)->setRelevant (drone && chord == 0 && hz);
    global (GP::drRoot)->setRelevant (chord > 0 && globalValue (GP::drKeys) < 0.5f); global (GP::chInterval)->setRelevant (type == qe::ChordEngine::Stack);
    global (GP::mtMap)->setRelevant (system > 0); global (GP::mtRoot)->setRelevant (system > 0);
    for (int p : { GP::gnRoot, GP::gnRange, GP::gnDensity, GP::gnLength, GP::gnMutate, GP::gnScale, GP::gnDiv }) global (p)->setRelevant (mode == 7);
    global (GP::gLayers)->setRelevant (mode == 5); voice (VP::vMidi)->setRelevant (mode == 4); voice (VP::vLow)->setRelevant (mode == 6); voice (VP::vHigh)->setRelevant (mode == 6);
    learn.setColour (juce::TextButton::buttonColourId, proc.isLearningChord() ? look::rust.darker (0.4f) : look::steel.brighter (0.08f)); learn.setButtonText (proc.isLearningChord() ? "Play..." : "Learn");
    watch << ctx.voice << mode << chord; for (int v = 0; v < qe::kNumVoices; ++v) for (int p : { VP::vLow, VP::vHigh, VP::vOn, VP::drOn, VP::drByHz, VP::drFreq, VP::drNote }) watch << voiceValue (v, p);
    if (watch.changed()) zones->repaint();
    juce::String now; now << mode << proc.scaleName << system << proc.harmony.degrees << message; for (int i = 0; i < proc.harmony.memoryCount; ++i) now << " " << proc.harmony.memory[(size_t) i];
    if (now != shownTexts) { shownTexts = now; repaint(); }
}

void VoicePage::paint (juce::Graphics& g)
{
    using namespace look; paintPanel (g);
    title (g, "Voice " + juce::String (ctx.voice + 1) + " drone", 22, 6, amber); title (g, "All drones", 806, 6, amber, 100); title (g, "Chord", 22, 124, verdigris); title (g, "Tuning", 490, 124, verdigris, 100); title (g, "Generative", 22, 244, rust); title (g, "Voice " + juce::String (ctx.voice + 1) + " keys", 490, 244, zinc, 120); title (g, "Key zones", 22, 452, zinc);
    g.setColour (groove); g.drawHorizontalLine (114, 22, 1178); g.drawHorizontalLine (234, 22, 1178); g.drawHorizontalLine (354, 22, 1178); g.drawVerticalLine (782, 6, 108); g.drawVerticalLine (474, 122, 346);
    label (g, "MIDI channel", 616, 249, 130);
    const int mode = juce::roundToInt (globalValue (GP::gMode)), system = juce::roundToInt (globalValue (GP::mtSystem));
    juce::String scale = proc.harmony.degrees == 0 ? juce::String ("No custom scale imported yet.") : "Custom scale: " + proc.scaleName + ", " + juce::String (proc.harmony.degrees) + " notes"; if (message.isNotEmpty()) scale = message;
    g.setFont (print (12.5f)); g.setColour (message.isNotEmpty() ? rust : system == 4 ? bone : faded); g.drawText (scale, 500, 162, 660, 18, juce::Justification::centredLeft, true);
    static const char* const systems[] = { "Equal temperament: 12 steps of 100 cents.", "19 equal steps of 63.2 cents.", "24 equal steps of 50 cents: quarter tones.", "31 equal steps of 38.7 cents.", "" };
    g.setColour (faded); g.drawText (systems[system], 500, 184, 500, 18, juce::Justification::centredLeft);
    static const char* const modes[] = { "Poly: up to eight notes, one voice each.", "Mono: one note at a time.", "Unison: all voices on one note.", "Drone: all eight voices sound without keys.", "Independent: every voice is an instrument of its own on its own MIDI channel.", "Layer: each key starts several voices with their own sounds.", "Split: each voice answers only to the keys of its zone below.", "Generative: the eight voices write and vary their own phrases while Play is on." };
    title (g, "Play mode", 22, 364, zinc); g.setFont (print (13)); g.setColour (bone); g.drawText (modes[mode], 32, 390, 700, 20, juce::Justification::centredLeft);
    juce::String mem ("Memory: "); for (int i = 0; i < proc.harmony.memoryCount; ++i) mem << (i ? "  " : "") << (i ? "+" : "") << proc.harmony.memory[(size_t) i]; g.setFont (print (12.5f)); g.setColour (faded); g.drawText ("Chord memory in semitones: " + mem.fromFirstOccurrenceOf (" ", false, false), 32, 412, 600, 18, juce::Justification::centredLeft);
    if (mode != 6) label (g, "Used in Split mode", 130, 457, 200);
}
