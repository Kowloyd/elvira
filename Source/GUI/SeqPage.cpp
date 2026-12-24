#include "SeqPage.h"
#include "Sequencer/StepSequencer.h"

using qe::VP; using qe::GP;

static juce::Colour voiceColour (int v) { static const juce::Colour c[] = { look::amber, look::rust, look::verdigris, juce::Colour (0xffd9c04a), juce::Colour (0xff7fa6d6), juce::Colour (0xffc58ac2), look::bone, juce::Colour (0xff9fb573) }; return c[v & 7]; }
static juce::String noteName (int n) { return juce::MidiMessage::getMidiNoteName (n, true, true, 4); }

//==============================================================================
class SeqPage::Overview final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Overview (SeqPage& p) : page (p) { setTitle ("Sequencer overview"); setTooltip ("Click the light to switch a sequencer on, or a row to edit it"); }
    void paint (juce::Graphics& g) override
    {
        const float h = (float) getHeight() / 8, x0 = 74, cw = ((float) getWidth() - x0) / 32;
        for (int v = 0; v < 8; ++v)
        {
            const float y = h * (float) v; const bool on = page.intValue (VP::sqOn, v) > 0, sel = v == page.ctx.voice;
            const int length = page.intValue (VP::sqLength, v), mode = page.intValue (VP::sqMode, v), pulses = page.intValue (VP::sqPulses, v), rot = page.intValue (VP::sqRotate, v), now = page.ctx.proc.live().stepView (v);
            if (sel) { g.setColour (look::groove); g.fillRect (0.0f, y, (float) getWidth(), h); }
            g.setColour (sel ? look::bone : look::faded); g.setFont (look::print (12, sel)); g.drawText ("Seq " + juce::String (v + 1), 4, (int) y, 44, (int) h, juce::Justification::centredLeft);
            const auto led = juce::Rectangle<float> (9, 9).withCentre ({ 58, y + h / 2 }); g.setColour (juce::Colour (0xff3a2a18)); g.fillEllipse (led); if (on) { g.setColour (look::amber); g.fillEllipse (led); }
            const auto& q = page.ctx.proc.sequences.seq[(size_t) v];
            for (int i = 0; i < 32; ++i)
            {
                const auto r = juce::Rectangle<float> (x0 + cw * (float) i, y, cw, h).reduced (1, 2);
                const auto& s = q.steps[(size_t) i];
                const bool sounds = s.on && (mode == qe::StepSequencer::Euclidean ? qe::StepSequencer::euclid (i, pulses, length, rot) : s.gate);
                g.setColour (i < length ? look::recess : look::recess.withAlpha (0.35f)); g.fillRect (r);
                if (sounds) { g.setColour (voiceColour (v).withAlpha ((i < length ? 0.35f + 0.65f * s.velocity : 0.12f) * (on ? 1.0f : 0.45f))); g.fillRect (r); }
                if (i == now) { g.setColour (look::bone); g.drawRect (r.expanded (1), 2); }
            }
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int v = juce::jlimit (0, 7, e.y * 8 / getHeight());
        if (e.x >= 48 && e.x < 70) { auto* p = page.ctx.proc.voiceParam (v, VP::sqOn); p->beginChangeGesture(); p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f); p->endChangeGesture(); }
        page.onSelect (v);
    }
private:
    SeqPage& page;
};

//==============================================================================
class SeqPage::StepEditor final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit StepEditor (SeqPage& p) : page (p) { setTitle ("Step editor"); }
    static constexpr int kRowH = 17, kLeft = 52;

    void paint (juce::Graphics& g) override
    {
        const auto& q = page.sequence(); const int v = page.ctx.voice, length = page.intValue (VP::sqLength, v), now = page.ctx.proc.live().stepView (v);
        const float gh = graphHeight(); const auto col = voiceColour (v);
        g.setColour (look::recess); g.fillRect (0, 0, getWidth(), getHeight());
        for (int i = 0; i < 32; ++i)
        {
            const auto c = column (i); const auto& s = q.steps[(size_t) i]; const float fade = i < length ? 1.0f : 0.25f;
            if ((i / 4) % 2 == 0) { g.setColour (juce::Colours::white.withAlpha (0.025f)); g.fillRect (c); }
            if (i == now) { g.setColour (look::bone.withAlpha (0.16f)); g.fillRect (c); }
            const float t = (float) toUnit (s); const auto bar = c.withHeight (gh).reduced (2, 2); const float y = bar.getBottom() - t * bar.getHeight();
            const bool bi = page.lane == Pitch || page.lane == Value; const float base = bi ? bar.getCentreY() : bar.getBottom();
            const bool strong = s.on && (s.gate || page.lane == Value);
            g.setColour (col.withAlpha (fade * (strong ? 0.85f : 0.28f)));
            if (page.lane == Note) g.fillRect (bar.getX(), y - 4, bar.getWidth(), 8.0f); else g.fillRect (bar.getX(), juce::jmin (y, base), bar.getWidth(), juce::jmax (2.0f, std::abs (base - y)));
            for (int r = 0; r < 4; ++r)
            {
                const auto cell = juce::Rectangle<float> (c.getX(), gh + (float) (r * kRowH), c.getWidth(), (float) kRowH).reduced (1.5f, 1.5f);
                g.setColour (look::steel.brighter (0.06f).withMultipliedAlpha (i < length ? 1.0f : 0.5f)); g.fillRect (cell);
                if (flag (s, r)) { g.setColour ((r == 0 ? look::zinc : r == 1 ? col : r == 2 ? look::amber : look::verdigris).withAlpha (fade)); g.fillRect (cell); }
            }
        }
        g.setFont (look::print (12.5f)); g.setColour (look::bone);
        const char* rows[] = { "On", "Gate", "Accent", "Slide" }; for (int r = 0; r < 4; ++r) g.drawText (rows[r], 4, (int) gh + r * kRowH, kLeft - 6, kRowH, juce::Justification::centredLeft);
        g.setColour (look::faded);
        juce::String top, bottom; switch (page.lane) { case Note: top = noteName (kHigh); bottom = noteName (kLow); break; case Pitch: top = "+1 st"; bottom = "-1 st"; break; case Ratchet: top = "8"; bottom = "1"; break; case Value: top = "+100%"; bottom = "-100%"; break; default: top = "100%"; bottom = "0%"; break; }
        g.drawText (top, 4, 2, kLeft - 6, 14, juce::Justification::centredLeft); g.drawText (bottom, 4, (int) gh - 16, kLeft - 6, 14, juce::Justification::centredLeft);
        if (hover >= 0) { g.setColour (look::amber); g.setFont (look::print (12, true)); g.drawText (juce::String (hover + 1) + ": " + describe (q.steps[(size_t) hover]), 4, (int) gh / 2 - 16, kLeft - 4, 32, juce::Justification::centredLeft); }
        g.setColour (look::groove); g.drawRect (getLocalBounds(), 1);
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = stepAt (e.position); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = stepAt (e.position); if (i < 0) return;
        row = e.position.y < graphHeight() ? -1 : juce::jlimit (0, 3, (int) ((e.position.y - graphHeight()) / kRowH));
        if (row >= 0) paintValue = ! flag (page.sequence().steps[(size_t) i], row);
        last = -1; apply (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { apply (e); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { const int i = stepAt (e.position); if (i >= 0 && e.position.y < graphHeight() && page.lane != Note) { setUnit (page.sequence().steps[(size_t) i], page.lane == Pitch || page.lane == Value ? 0.5 : page.lane == Ratchet ? 0.0 : page.lane == Chance ? 1.0 : 0.75); page.ctx.proc.commitSequences(); repaint(); } }

private:
    static constexpr int kLow = 24, kHigh = 96;
    float graphHeight() const { return (float) (getHeight() - 4 * kRowH - 3); }
    juce::Rectangle<float> column (int i) const { const float w = ((float) getWidth() - kLeft) / 32; return { kLeft + w * (float) i, 0, w, (float) getHeight() }; }
    int stepAt (juce::Point<float> p) const { return p.x < kLeft ? -1 : juce::jlimit (0, 31, (int) ((p.x - kLeft) * 32 / ((float) getWidth() - kLeft))); }
    static bool flag (const qe::SequenceStep& s, int r) { return r == 0 ? s.on : r == 1 ? s.gate : r == 2 ? s.accent : s.glide; }
    static void setFlag (qe::SequenceStep& s, int r, bool b) { (r == 0 ? s.on : r == 1 ? s.gate : r == 2 ? s.accent : s.glide) = b; }
    double toUnit (const qe::SequenceStep& s) const
    {
        switch (page.lane)
        {
            case Note: return juce::jlimit (0.0, 1.0, (s.note - kLow) / (double) (kHigh - kLow)); case Pitch: return 0.5 + 0.5 * s.pitch; case Velocity: return s.velocity; case Length: return s.length;
            case Chance: return s.probability; case Ratchet: return s.ratchet / 8.0; default: return 0.5 + 0.5 * s.mod;
        }
    }
    void setUnit (qe::SequenceStep& s, double u)
    {
        const float f = (float) juce::jlimit (0.0, 1.0, u);
        switch (page.lane)
        {
            case Note: s.note = juce::roundToInt (kLow + f * (kHigh - kLow)); break; case Pitch: s.pitch = 2 * f - 1; break; case Velocity: s.velocity = f; break; case Length: s.length = juce::jmax (0.05f, f); break;
            case Chance: s.probability = f; break; case Ratchet: s.ratchet = juce::jlimit (1, 8, juce::roundToInt (std::ceil (f * 8))); break; default: s.mod = 2 * f - 1; break;
        }
    }
    juce::String describe (const qe::SequenceStep& s) const
    {
        auto pct = [] (float v) { return juce::String (juce::roundToInt (v * 100)) + "%"; };
        switch (page.lane) { case Note: return noteName (s.note); case Pitch: return juce::String (juce::roundToInt (s.pitch * 100)) + "ct"; case Velocity: return pct (s.velocity); case Length: return pct (s.length); case Chance: return pct (s.probability); case Ratchet: return "x" + juce::String (s.ratchet); default: return pct (s.mod); }
    }
    void apply (const juce::MouseEvent& e)
    {
        const int i = stepAt (e.position.withX (juce::jmax ((float) kLeft, e.position.x))); hover = i;
        auto& q = page.sequence(); const int a = last < 0 ? i : juce::jmin (i, last), b = last < 0 ? i : juce::jmax (i, last);
        const double u = 1.0 - (e.position.y - 2) / (graphHeight() - 4);
        for (int k = a; k <= b; ++k)
        {
            auto& s = q.steps[(size_t) k];
            if (row >= 0) setFlag (s, row, paintValue);
            else setUnit (s, last < 0 || last == i ? u : juce::jmap ((double) k, (double) last, (double) i, lastU, u));
        }
        last = i; lastU = u; page.ctx.proc.commitSequences(); page.seenVersion = page.ctx.proc.seqVersion; repaint(); page.overview->repaint();
    }
    SeqPage& page; int hover = -1, row = -1, last = -1; double lastU = 0; bool paintValue = true;
};

//==============================================================================
SeqPage::SeqPage (EditContext& p, std::function<void (int)> select) : panel (p), ctx { p.proc, p.voice, false }, onSelect (std::move (select))
{
    setOpaque (true);
    overview = std::make_unique<Overview> (*this); addAndMakeVisible (*overview); overview->setBounds (22, 6, 1156, 136);
    editor = std::make_unique<StepEditor> (*this); addAndMakeVisible (*editor); editor->setBounds (22, 178, 770, 250);
    static const char* names[] = { "Note", "Fine pitch", "Velocity", "Gate length", "Probability", "Ratchet", "Value" };
    static const char* tips[] = { "Drag to draw notes", "Up to one semitone up or down", "", "", "Chance that the step sounds", "Repeats inside the step", "Sent to the patchbay as Seq value" };
    for (int i = 0; i < numLanes; ++i) { auto* b = laneTabs.add (new juce::TextButton (names[i])); b->setTooltip (tips[i]); b->setBounds (130 + i * 95, 151, 92, 21); addAndMakeVisible (b); b->onClick = [this, i] { lane = (Lane) i; for (int k = 0; k < numLanes; ++k) laneTabs[k]->setColour (juce::TextButton::buttonColourId, k == i ? look::groove.brighter (0.15f) : look::steel); editor->repaint(); }; }
    laneTabs[0]->onClick();

    auto knob = [this] (int q, bool g, const char* n, juce::Colour c, int x, int y, int w = 54) { auto* k = controls.add (new Knob (ctx, q, g, n, c)); addAndMakeVisible (k); k->setBounds (x, y, w, 62); byParam[g ? 2000 + q : q] = k; return k; };
    auto menu = [this] (int q, bool g, int x, int y, int w) { auto* k = controls.add (new Menu (ctx, q, g)); addAndMakeVisible (k); k->setBounds (x, y, w, 22); byParam[g ? 2000 + q : q] = k; return k; };
    auto toggle = [this] (int q, bool g, const char* n, int x, int y, int w) { auto* k = controls.add (new Switch (ctx, q, g, n)); addAndMakeVisible (k); k->setBounds (x, y, w, 20); byParam[g ? 2000 + q : q] = k; return k; };

    // Settings of the selected sequencer
    int x = 806;
    toggle (VP::sqOn, false, "On", x + 120, 152, 54); toggle (VP::sqSync, false, "Sync", x + 176, 152, 66);
    menu (VP::sqDiv, false, x + 246, 151, 126)->setTooltip ("Length of one step");
    menu (VP::sqMode, false, x, 194, 118); menu (VP::sqTarget, false, x + 124, 194, 118); menu (VP::sqKeys, false, x + 248, 194, 124);
    byParam[VP::sqMode]->setTooltip ("Euclidean: Pulses spread evenly over Length. Polymetric: notes cycle over Length, rhythm over Pulses.");
    byParam[VP::sqTarget]->setTooltip ("The voice that this sequencer plays. It is reserved while the sequencer runs."); byParam[VP::sqKeys]->setTooltip ("How keys act on this sequencer; C4 is no transposition");
    const auto c = look::zinc;
    knob (VP::sqLength, false, "Length", c, x, 220); knob (VP::sqPulses, false, "Pulses", c, x + 53, 220); knob (VP::sqRotate, false, "Rotate", c, x + 106, 220); knob (VP::sqRepeat, false, "Repeat", c, x + 159, 220); knob (VP::sqTrans, false, "Transpose", c, x + 212, 220, 58); knob (VP::sqRate, false, "Rate", c, x + 268, 220); knob (VP::sqGate, false, "Gate", c, x + 321, 220);
    knob (VP::sqSwing, false, "Swing", c, x, 290); knob (VP::sqProb, false, "Probability", c, x + 53, 290, 60); knob (VP::sqSkip, false, "Skip", c, x + 112, 290); knob (VP::sqVar, false, "Variation", c, x + 165, 290);

    for (auto& s : qe::generatorScales) scale.addItem (s.name, scale.getNumItems() + 1);
    for (int i = 0; i < 12; ++i) root.addItem (juce::MidiMessage::getMidiNoteName (i, true, false, 4), i + 1);
    scale.setSelectedId (1, juce::dontSendNotification); root.setSelectedId (1, juce::dontSendNotification); scale.setTitle ("Generator scale"); root.setTitle ("Generator root");
    root.setBounds (x + 228, 301, 48, 22); scale.setBounds (x + 280, 301, 92, 22); addAndMakeVisible (root); addAndMakeVisible (scale);
    generateButton.setTooltip ("Writes a new sequence in the chosen key"); generateButton.setBounds (x + 228, 328, 144, 24); generateButton.onClick = [this] { generate(); };
    clearButton.setBounds (x + 120, 404, 60, 24); copyButton.setBounds (x + 184, 404, 60, 24); pasteButton.setBounds (x + 248, 404, 60, 24); recordButton.setBounds (x, 406, 90, 20);
    recordButton.setTooltip ("Playing: keys go to the nearest step. Stopped: each key fills the next step.");
    clearButton.onClick = [this] { sequence() = {}; ctx.proc.commitSequences(); };
    copyButton.onClick = [this] { clipboard = sequence(); hasClipboard = true; pasteButton.setEnabled (true); }; pasteButton.setEnabled (false);
    pasteButton.onClick = [this] { if (hasClipboard) { sequence() = clipboard; ctx.proc.commitSequences(); } };
    recordButton.onClick = [this] { ctx.proc.setRecording (recordButton.getToggleState() ? ctx.voice : -1); };
    for (auto* b : std::initializer_list<juce::Component*> { &generateButton, &clearButton, &copyButton, &pasteButton, &recordButton }) addAndMakeVisible (b);

    // Arpeggiator
    const auto a = look::verdigris; x = 22;
    toggle (GP::arOn, true, "On", x + 130, 445, 54); toggle (GP::arSync, true, "Sync", x + 188, 445, 66); menu (GP::arDiv, true, x + 256, 444, 76)->setTooltip ("Length of one step");
    menu (GP::arMode, true, x, 480, 110); menu (GP::arBack, true, x + 116, 480, 100)->setTooltip ("Runs the pattern in the opposite order"); toggle (GP::arHold, true, "Hold", x + 224, 481, 66)->setTooltip ("Keeps playing after release until a new chord starts"); toggle (GP::arLatch, true, "Latch", x + 288, 481, 70)->setTooltip ("Each key switches its note on or off");
    menu (GP::arSeq, true, x + 480, 480, 104)->setTooltip ("Transpose: follows the notes of sequencer 1. Rhythm: steps when sequencer 1 plays."); menu (GP::gMidiOut, true, x + 704, 480, 146)->setTooltip ("Sends the generated notes to the host, where it supports this");
    toggle (VP::vArp, false, "Selected voice in arpeggiator", x + 900, 481, 220)->setTooltip ("Off: the arpeggiator never uses this voice");
    const struct { int p; const char* n; } ks[] = { { GP::arOct, "Octaves" }, { GP::arRate, "Rate" }, { GP::arGate, "Gate" }, { GP::arSwing, "Swing" }, { GP::arProb, "Probability" }, { GP::arRatchet, "Ratchet" }, { GP::arRepeat, "Repeat" }, { GP::arTrans, "Transpose" }, { GP::arVel, "Velocity" }, { GP::arAccent, "Accent every" } };
    int i = 0; for (auto& k : ks) { knob (k.p, true, k.n, a, x + 116 * i++, 526, 112); controls.getLast()->setSize (112, 78); }
    byParam[2000 + GP::arVel]->setTooltip ("Zero: as played. Above: fixed velocity."); byParam[2000 + GP::arAccent]->setTooltip ("Accents every n-th step. Zero: off.");
}
SeqPage::~SeqPage() { ctx.proc.setRecording (-1); }

void SeqPage::generate()
{
    const int length = intValue (VP::sqLength, ctx.voice);
    qe::generateSequence (sequence(), length, scale.getSelectedItemIndex(), 48 + root.getSelectedItemIndex(), 0.62, (uint64_t) juce::Random::getSystemRandom().nextInt64());
    ctx.proc.commitSequences();
}

void SeqPage::rebindVoice()
{
    ctx.voice = panel.voice;
    for (auto* c : controls) c->rebind();
    if (recordButton.getToggleState()) ctx.proc.setRecording (ctx.voice);
    repaint();
}

void SeqPage::refresh()
{
    seenVersion = ctx.proc.seqVersion;
    watch << ctx.proc.seqVersion << ctx.voice << lane; for (int v = 0; v < qe::kNumVoices; ++v) { watch << ctx.proc.live().stepView (v); for (int p : { VP::sqOn, VP::sqLength, VP::sqMode, VP::sqPulses, VP::sqRotate, VP::sqTarget, VP::vOn }) watch << intValue (p, v); }
    if (watch.changed()) { overview->repaint(); editor->repaint(); }
    const int mode = intValue (VP::sqMode, ctx.voice); const bool sync = intValue (VP::sqSync, ctx.voice) > 0;
    byParam[VP::sqPulses]->setRelevant (mode >= qe::StepSequencer::Euclidean); byParam[VP::sqRotate]->setRelevant (mode == qe::StepSequencer::Euclidean);
    byParam[VP::sqRate]->setRelevant (! sync); byParam[VP::sqDiv]->setRelevant (sync);
    auto g = [this] (int p) { auto* q = ctx.proc.globalParam (p); return q->convertFrom0to1 (q->getValue()); };
    byParam[2000 + GP::arRate]->setRelevant (g (GP::arSync) < 0.5f); byParam[2000 + GP::arDiv]->setRelevant (g (GP::arSync) > 0.5f);
}

void SeqPage::paint (juce::Graphics& g)
{
    using namespace look;
    g.fillAll (steel);
    for (int side : { 0, getWidth() - 12 }) { g.setColour (bamboo.darker (0.25f)); g.fillRect (side, 0, 12, getHeight()); g.setColour (bamboo.darker (0.55f)); for (int gx : { 2, 5, 9 }) g.drawVerticalLine (side + gx, 0, (float) getHeight()); }
    auto title = [&] (const juce::String& t, int x, int y, juce::Colour c) { g.setColour (c); g.fillRect (x, y + 5, 4, 14); g.setColour (bone); g.setFont (print (14.5f, true)); g.drawText (t, x + 10, y, 120, 24, juce::Justification::centredLeft); };
    title ("Sequencer " + juce::String (ctx.voice + 1), 22, 150, voiceColour (ctx.voice)); title ("Settings", 806, 150, voiceColour (ctx.voice)); title ("Arpeggiator", 22, 443, verdigris);
    g.setColour (groove); g.drawHorizontalLine (437, 22, 1178); g.drawHorizontalLine (146, 22, 1178);
    g.setFont (print (12.5f)); g.setColour (faded);
    for (auto [t, x, y] : { std::tuple { "Order", 806, 179 }, { "Plays", 930, 179 }, { "Keyboard", 1054, 179 }, { "Order", 22, 465 }, { "Direction", 138, 465 }, { "From sequencer 1", 502, 465 }, { "MIDI output", 726, 465 } }) g.drawText (t, x, y, 120, 14, juce::Justification::centredLeft);
}
