#include "WavePage.h"

using qe::VP; using W = qe::WaveEdit;

static void wavePath (juce::Graphics& g, const W::Frame& f, juce::Rectangle<float> r, float thickness)
{
    juce::Path p; const int n = juce::jmax (2, (int) r.getWidth());
    for (int i = 0; i < n; ++i)
    {
        // Lowest and highest sample of each column, so that noise and edges are not missed
        const int a = i * W::kSize / n, b = juce::jmax (a + 1, (i + 1) * W::kSize / n); float lo = 1, hi = -1; for (int k = a; k < b; k += thickness > 1.2f ? 1 : 4) { lo = juce::jmin (lo, f[(size_t) k]); hi = juce::jmax (hi, f[(size_t) k]); }
        const float x = r.getX() + (float) i; auto y = [&] (float v) { return r.getCentreY() - v * r.getHeight() * 0.5f; };
        if (i == 0) p.startNewSubPath (x, y (hi)); else p.lineTo (x, y (hi)); if (hi - lo > 0.03f) p.lineTo (x, y (lo));
    }
    g.strokePath (p, juce::PathStrokeType (thickness));
}

//==============================================================================
class WavePage::Canvas final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Canvas (WavePage& p) : page (p) { setTitle ("Waveform"); setTooltip ("Drag to draw. Hold Shift for a straight line."); setMouseCursor (juce::MouseCursor::CrosshairCursor); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat(); g.fillAll (look::recess); g.setColour (look::groove.withAlpha (0.7f));
        for (int i = 1; i < 8; ++i) g.drawVerticalLine (getWidth() * i / 8, 0, r.getHeight()); for (int i = 1; i < 4; ++i) g.drawHorizontalLine (getHeight() * i / 4, 0, r.getWidth());
        g.setColour (look::groove.brighter (0.4f)); g.drawHorizontalLine (getHeight() / 2, 0, r.getWidth());
        if (page.count() > 0) { g.setColour (look::amber); wavePath (g, page.table[(size_t) page.frame], r.reduced (0, 6), 1.8f); if (line) { g.setColour (look::bone); g.drawLine ({ from, to }, 1.2f); } }
        else { g.setColour (look::faded); g.setFont (look::print (14)); g.drawText ("Choose a table under Start from, or import a file.", getLocalBounds(), juce::Justification::centred); }
        g.setColour (look::groove); g.drawRect (getLocalBounds(), 1);
    }
    void mouseDown (const juce::MouseEvent& e) override { active = page.ready(); if (! active) return; page.remember(); line = e.mods.isShiftDown(); from = to = e.position; if (! line) stroke (e.position, e.position); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! active) return; if (line) to = e.position; else { stroke (from, e.position); from = e.position; } repaint(); }
    void mouseUp (const juce::MouseEvent&) override { if (! active) return; if (line) { line = false; stroke (from, to); } active = false; }
private:
    void stroke (juce::Point<float> a, juce::Point<float> b)
    {
        auto x = [this] (juce::Point<float> p) { return juce::jlimit (0, W::kSize - 1, juce::roundToInt (p.x / (float) getWidth() * W::kSize)); }; auto y = [this] (juce::Point<float> p) { return juce::jlimit (-1.0f, 1.0f, 1 - 2 * (p.y - 6) / ((float) getHeight() - 12)); };
        const int width = W::kSize / getWidth() + 1; W::line (page.table[(size_t) page.frame], x (a), y (a), x (b) + (b.x >= a.x ? width : -width), y (b)); page.changed();
    }
    WavePage& page; bool line = false, active = false; juce::Point<float> from, to;
};

//==============================================================================
class WavePage::Bars final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Bars (WavePage& p) : page (p) { setTitle ("Harmonics"); setTooltip ("Drag to set the first 64 harmonics. Right-drag clears them."); }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (look::recess); const float w = (float) getWidth() / W::kBars, h = (float) getHeight() - 4;
        if (page.count() > 0) { const auto a = W::harmonics (page.table[(size_t) page.frame]); for (int i = 0; i < W::kBars; ++i) { const float v = toUnit (a[(size_t) i]); g.setColour (i == hover ? look::bone : i == 0 ? look::amber : look::verdigris.withAlpha (0.85f)); g.fillRect (w * (float) i + 1, 2 + h * (1 - v), w - 2, h * v); } }
        g.setColour (look::faded); g.setFont (look::print (11)); for (int k : { 8, 16, 32, 64 }) { g.drawVerticalLine ((int) (w * (float) k) - 1, h - 4, h + 2); g.drawText (juce::String (k), (int) (w * (float) k) - 24, 3, 21, 13, juce::Justification::centredRight); }
        g.setColour (look::groove); g.drawRect (getLocalBounds(), 1);
    }
    void mouseMove (const juce::MouseEvent& e) override { hover = at (e.position.x); repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { active = page.ready(); last = -1; if (active) { page.remember(); set (e); } }
    void mouseDrag (const juce::MouseEvent& e) override { if (active) set (e); }
private:
    static float toUnit (float a) { return juce::jlimit (0.0f, 1.0f, 1 + 20 * std::log10 (juce::jmax (a, 1e-6f)) / 72.0f); }   // 72 dB high
    int at (float x) const { return juce::jlimit (0, W::kBars - 1, (int) (x * W::kBars / (float) getWidth())); }
    void set (const juce::MouseEvent& e)
    {
        const float u = e.mods.isRightButtonDown() ? 0.0f : juce::jlimit (0.0f, 1.0f, 1 - (e.position.y - 2) / ((float) getHeight() - 4)), a = u < 0.02f ? 0.0f : std::pow (10.0f, (u - 1) * 72 / 20);
        const int i = at (e.position.x), first = last < 0 ? i : juce::jmin (i, last), end = last < 0 ? i : juce::jmax (i, last); hover = i;
        for (int k = first; k <= end; ++k) W::setHarmonic (page.table[(size_t) page.frame], k, a);
        last = i; page.changed();
    }
    WavePage& page; int hover = -1, last = -1; bool active = false;
};

//==============================================================================
// All frames behind one another, with the position that the selected voice plays now.
class WavePage::Stack final : public juce::Component
{
public:
    explicit Stack (WavePage& p) : page (p) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (look::recess); const int n = page.count(); if (n == 0) return;
        const float dy = 104.0f, dx = 70.0f, w = (float) getWidth() - dx - 24, h = 80; const float live = page.inUse() ? page.proc.live().paramView (VP::aWtPos) : -1;
        const int step = juce::jmax (1, n / 24);
        for (int i = n - 1; i >= 0; --i)
        {
            if (i % step != 0 && i != n - 1 && i != page.frame) continue;
            const float t = n > 1 ? (float) i / (float) (n - 1) : 0; const bool sel = i == page.frame, near = live >= 0 && std::abs (live - t) <= 0.5f / (float) juce::jmax (1, n - 1);
            g.setColour (sel ? look::amber : near ? look::verdigris.brighter (0.3f) : look::zinc.withAlpha (0.28f + 0.25f * (1 - t))); wavePath (g, page.table[(size_t) i], { 12 + dx * t, (float) getHeight() - h - 14 - dy * t, w, h }, sel || near ? 1.6f : 1.0f);
        }
        g.setColour (look::groove); g.drawRect (getLocalBounds(), 1);
    }
private:
    WavePage& page;
};

class WavePage::Strip final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Strip (WavePage& p) : page (p) { setTitle ("Frames"); setTooltip ("Click a frame to edit it"); }
    float cell() const { return juce::jmin (72.0f, (float) getWidth() / (float) juce::jmax (1, page.count())); }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (look::recess); const float w = cell();
        for (int i = 0; i < page.count(); ++i)
        {
            const auto r = juce::Rectangle<float> (w * (float) i, 0, w, (float) getHeight()); const bool sel = i == page.frame; if (sel) { g.setColour (look::groove); g.fillRect (r); }
            g.setColour (sel ? look::amber : look::zinc.withAlpha (0.75f)); wavePath (g, page.table[(size_t) i], r.reduced (3, 0).withTrimmedTop (16).withTrimmedBottom (5), 1);
            if (w >= 24 || i % 4 == 0 || sel) { g.setColour (sel ? look::bone : look::faded); g.setFont (look::print (11)); g.drawText (juce::String (i + 1), r.withHeight (15).expanded (6, 0), juce::Justification::centred, false); }
            g.setColour (look::groove.withAlpha (0.6f)); g.drawVerticalLine ((int) r.getRight(), 0, r.getHeight());
        }
        g.setColour (look::groove); g.drawRect (getLocalBounds(), 1);
    }
    void mouseDown (const juce::MouseEvent& e) override { mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (page.count() > 0) { page.frame = juce::jlimit (0, page.count() - 1, (int) (e.position.x / cell())); page.repaint(); } }
private:
    WavePage& page;
};

//==============================================================================
WavePage::WavePage (EditContext& c) : PageBase (c.proc), ctx (c)
{
    canvas = std::make_unique<Canvas> (*this); bars = std::make_unique<Bars> (*this); stack = std::make_unique<Stack> (*this); strip = std::make_unique<Strip> (*this);
    canvas->setBounds (22, 40, 770, 230); bars->setBounds (22, 304, 770, 130); stack->setBounds (806, 40, 372, 230); strip->setBounds (22, 476, 1156, 92);
    for (juce::Component* p : std::initializer_list<juce::Component*> { canvas.get(), bars.get(), stack.get(), strip.get() }) addAndMakeVisible (p);
    auto button = [this] (const juce::String& n, int x, int y, int w, std::function<void()> f, const char* tip = "") { auto* b = buttons.add (new juce::TextButton (n)); b->setBounds (x, y, w, 24); b->onClick = std::move (f); b->setTooltip (tip); addAndMakeVisible (b); return b; };

    source.setTextWhenNothingSelected ("Start from"); source.addItemList ({ "Sweep", "Vocal", "Metal", "Digital", "Organ", "One sine" }, 1); source.setTitle ("Start from"); source.setTooltip ("Copies a built-in table into the User table");
    source.setBounds (330, 7, 108, 24); source.onChange = [this] { if (const int i = source.getSelectedItemIndex(); i >= 0) { start (i); source.setSelectedId (0, juce::dontSendNotification); } }; addAndMakeVisible (source);
    button ("Import", 444, 7, 64, [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Import wavetable", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& f) { if (f.getResult().existsAsFile()) importFile (f.getResult()); });
    }, "Frames of 2048 samples, or one shorter cycle");
    button ("Export", 512, 7, 64, [this]
    {
        if (count() == 0) return;
        chooser = std::make_unique<juce::FileChooser> ("Export wavetable", juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile (juce::File::createLegalFileName (proc.wavetableName) + ".wav"), "*.wav");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& f)
        { if (f.getResult() != juce::File()) { message = proc.exportUserWavetable (f.getResult().withFileExtension ("wav")) ? "Exported." : "The file could not be written there."; repaint(); } });
    }, "A WAV with 2048 samples per frame");
    undoButton = button ("Undo", 592, 7, 54, [this] { undo (true); }); redoButton = button ("Redo", 650, 7, 54, [this] { undo (false); });
    useButton = button ("Use in oscillator A", 806, 7, 140, [this] { useInOscillator(); }, "Sets oscillator A to Wavetable with the User table");
    put (new Knob (ctx, VP::aWtPos, false, "Table pos", look::amber), VP::aWtPos, false, { 1108, 290, 70, 60 });

    static const char* shapes[] = { "Sine", "Triangle", "Saw", "Square", "Pulse", "Noise" }; for (int i = 0; i < W::numShapes; ++i) button (shapes[i], 806 + (i % 3) * 76, 304 + (i / 3) * 28, 72, [this, i] { applyShape ((W::Shape) i); }, "Replaces the selected frame");
    static const char* steps[] = { "Normalise", "Smooth", "Invert", "Reverse", "Close seam", "Odd only", "Brighten" }; static const char* tips[] = { "Full level, without offset", "Rounds off corners", "Upside down", "Back to front", "Removes the jump between the end and the start", "Keeps the odd harmonics", "Raises high harmonics" };
    for (int i = 0; i < W::numProcesses; ++i) button (steps[i], 806 + (i % 4) * 94, 378 + (i / 4) * 28, 90, [this, i] { applyProcess ((W::Process) i); }, tips[i]);
    allFrames.setBounds (1090, 408, 88, 20); allFrames.setTooltip ("The buttons here change every frame"); addAndMakeVisible (allFrames);

    button ("Add", 130, 445, 54, [this] { addFrame (false); }, "A sine after the selected frame"); button ("Duplicate", 188, 445, 76, [this] { addFrame (true); }); deleteButton = button ("Delete", 268, 445, 60, [this] { deleteFrame(); });
    button ("<", 332, 445, 30, [this] { moveFrame (-1); }, "Moves the frame earlier"); button (">", 366, 445, 30, [this] { moveFrame (1); }, "Moves the frame later");
    blendButton = button ("Blend first to last", 410, 445, 136, [this] { blend(); }, "Recalculates everything between the first and the last frame, harmonic by harmonic. A table of up to two frames grows to 16.");
    table = proc.userFrames(); shownName = proc.wavetableName; refresh();
}
WavePage::~WavePage() { proc.flushUserTable (true); }

bool WavePage::ready() { if (count() == 0) { start (5); past.clear(); } return true; }
bool WavePage::inUse() const { return juce::roundToInt (voiceValue (ctx.voice, VP::aTable)) == 5 && (juce::roundToInt (voiceValue (ctx.voice, VP::aWave)) == 6 || juce::roundToInt (voiceValue (ctx.voice, VP::bWave)) == 4); }
void WavePage::remember() { past.push_back (table); if (past.size() > 24) past.erase (past.begin()); future.clear(); }
void WavePage::changed() { frame = juce::jlimit (0, juce::jmax (0, count() - 1), frame); proc.setUserTable (table, proc.wavetableName.isEmpty() ? juce::String ("My table") : proc.wavetableName); shownName = proc.wavetableName; message = {}; repaint(); }

void WavePage::start (int i)
{
    remember(); static const char* names[] = { "Sweep", "Vocal", "Metal", "Digital", "Organ", "Sine" };
    if (i < 5) table = W::fromFactory (qe::SharedTables::get()->factory[i]); else table = { W::shape (W::Sine) };
    frame = 0; proc.wavetableName = "My " + juce::String (names[juce::jlimit (0, 5, i)]); changed();
}
void WavePage::importFile (const juce::File& f)
{
    const auto before = table; const auto error = proc.loadUserWavetable (f);
    if (error.isNotEmpty()) message = error; else { past.push_back (before); future.clear(); table = proc.userFrames(); shownName = proc.wavetableName; frame = 0; message = {}; }
    repaint();
}
void WavePage::useInOscillator()
{
    if (! ready()) return;
    for (int v = 0; v < qe::kNumVoices; ++v) if (ctx.linked || v == ctx.voice) for (auto [p, x] : { std::pair { (int) VP::aWave, 6.0f }, { (int) VP::aTable, 5.0f } }) { auto* q = proc.voiceParam (v, p); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (x)); q->endChangeGesture(); }
}
void WavePage::addFrame (bool copy) { ready(); if (count() >= W::kMaxFrames) { message = "A table holds up to 64 frames."; repaint(); return; } remember(); table.insert (table.begin() + frame + 1, copy ? table[(size_t) frame] : W::shape (W::Sine)); ++frame; changed(); }
void WavePage::deleteFrame() { if (count() < 2) return; remember(); table.erase (table.begin() + frame); changed(); }
void WavePage::moveFrame (int d) { const int to = frame + d; if (to < 0 || to >= count()) return; remember(); std::swap (table[(size_t) frame], table[(size_t) to]); frame = to; changed(); }
void WavePage::undo (bool back) { auto &from = back ? past : future, &to = back ? future : past; if (from.empty()) return; to.push_back (table); table = from.back(); from.pop_back(); if (table.empty()) table = { W::shape (W::Sine) }; changed(); }
void WavePage::applyShape (W::Shape s) { ready(); remember(); for (int i = 0; i < count(); ++i) if (i == frame || allFrames.getToggleState()) table[(size_t) i] = W::shape (s, (uint64_t) noise++); changed(); }
void WavePage::applyProcess (W::Process p) { ready(); remember(); for (int i = 0; i < count(); ++i) if (i == frame || allFrames.getToggleState()) W::process (table[(size_t) i], p); changed(); }
void WavePage::blend()
{
    ready(); remember();
    if (count() == 1) table.push_back (W::shape (W::Saw));
    if (count() == 2) table.insert (table.begin() + 1, 14, table[0]);
    W::blend (table, 0, count() - 1); changed();
}

void WavePage::refresh()
{
    proc.flushUserTable();
    // A patch, the host or an import replaced the table
    if (proc.userFrames().size() != table.size() || proc.wavetableName != shownName) { table = proc.userFrames(); shownName = proc.wavetableName; frame = 0; past.clear(); future.clear(); repaint(); }
    undoButton->setEnabled (! past.empty()); redoButton->setEnabled (! future.empty()); deleteButton->setEnabled (count() > 1);
    const bool used = inUse(); if (used != mine) { mine = used; repaint(); } useButton->setEnabled (! used); useButton->setButtonText (used ? "In use" : "Use in oscillator A"); voice (VP::aWtPos)->setRelevant (used);
    if (used) stack->repaint();
}

void WavePage::paint (juce::Graphics& g)
{
    using namespace look; paintPanel (g);
    title (g, "Wavetable", 22, 6, amber, 90); title (g, "Harmonics", 22, 276, verdigris); title (g, "Shapes", 806, 276, zinc, 100); title (g, "Frames", 22, 445, amber, 90);
    g.setFont (print (13)); g.setColour (count() ? bone : faded); g.drawText (count() ? proc.wavetableName : juce::String ("no User table yet"), 126, 9, 196, 20, juce::Justification::centredLeft, true);
    g.setColour (message.isNotEmpty() ? amber : faded); g.drawText (message.isNotEmpty() ? message : count() ? "Frame " + juce::String (frame + 1) + " of " + juce::String (count()) : juce::String(), 560, 447, 400, 20, juce::Justification::centredLeft);
    g.setFont (print (12)); g.setColour (faded); g.drawText (mine ? "Voice " + juce::String (ctx.voice + 1) + " plays this table" : juce::String (juce::CharPointer_UTF8 ("Voice ")) + juce::String (ctx.voice + 1) + " does not use it", 956, 9, 222, 20, juce::Justification::centredRight);
    g.drawText ("Table pos chooses the frame that sounds and glides between frames. Every frame plays at full level.", 22, 576, 800, 18, juce::Justification::centredLeft);
}
