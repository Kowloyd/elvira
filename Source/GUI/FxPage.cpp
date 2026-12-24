#include "FxPage.h"

using qe::VP; using qe::GP;

static juce::Colour groupColour (int module) { return module <= qe::MFx::Dark ? look::verdigris : qe::MasterRack::isDelay (module) ? look::amber : juce::Colour (0xffc58ac2); }

static juce::String fxText (const qe::FxCtl& c, float p)
{
    const double v = c.value (p), a = std::abs (v);
    switch (c.unit)
    {
        case qe::FxCtl::Percent: return juce::String (juce::roundToInt (v * 100)) + "%";
        case qe::FxCtl::Ms:      return a >= 1000 ? juce::String (v / 1000, 2) + " s" : juce::String (v, a < 10 ? 1 : 0) + " ms";
        case qe::FxCtl::Hz:      return a >= 1000 ? juce::String (v / 1000, 2) + " kHz" : juce::String (v, a < 10 ? 2 : 0) + " Hz";
        case qe::FxCtl::Semis:   return juce::String ((int) v) + " st";
        case qe::FxCtl::Cents:   return juce::String (v, 1) + " ct";
        case qe::FxCtl::Count:   return juce::String ((int) v);
        default:                 return juce::String (v, 1);
    }
}

//==============================================================================
// One crossing of the feedback matrix. Drag up or down; double-click for zero.
class FxPage::Cell final : public ParamControl
{
public:
    Cell (EditContext& c, int i) : ParamControl (c, i, true) { setTitle (def().name); setWantsKeyboardFocus (true); setTooltip (juce::String (def().name) + ": drag up or down"); rebind(); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.5f);
        g.setColour (look::recess); g.fillRect (r);
        if (std::abs (value) > 0.004f)
        {
            const auto col = value > 0 ? look::amber : look::verdigris; auto bar = r.reduced (2); const float w = bar.getWidth() * 0.5f * std::abs (value);
            g.setColour (col.withAlpha (0.75f)); g.fillRect (value > 0 ? bar.withX (bar.getCentreX()).withWidth (w) : bar.withX (bar.getCentreX() - w).withWidth (w));
            g.setColour (look::bone); g.setFont (look::print (12.5f)); g.drawText (juce::String (juce::roundToInt (value * 100)), r, juce::Justification::centred);
        }
        g.setColour (hasKeyboardFocus (true) || isMouseOver() ? look::bone : look::groove); g.drawRect (r, 1);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override { start = value; begin(); }
    void mouseDrag (const juce::MouseEvent& e) override { send (juce::jlimit (-1.0f, 1.0f, start - (float) e.getDistanceFromDragStartY() / 120.0f + (float) e.getDistanceFromDragStartX() / 120.0f)); }
    void mouseUp (const juce::MouseEvent&) override { end(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { sendComplete (0); }
    bool keyPressed (const juce::KeyPress& k) override { const float d = k == juce::KeyPress::upKey ? 0.05f : k == juce::KeyPress::downKey ? -0.05f : 0.0f; if (d == 0.0f) return false; sendComplete (juce::jlimit (-1.0f, 1.0f, value + d)); return true; }
private:
    void show (float v) override { value = v; repaint(); }
    float value = 0, start = 0;
};

//==============================================================================
class FxPage::Rack final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Rack (FxPage& p) : page (p) { setTitle ("Master effects"); setTooltip ("Click a light to switch a module on, or its name to edit it. The arrows move it."); }
    void paint (juce::Graphics& g) override
    {
        const auto& order = page.ctx.proc.effectOrder; const float w = (float) getWidth() / 12;
        for (int i = 0; i < 12; ++i)
        {
            const int k = order[(size_t) i]; const auto r = juce::Rectangle<float> (w * (float) i, 0, w, (float) getHeight()).reduced (2, 0); const bool on = page.globalInt (moduleParam (k, 0)) > 0, sel = k == page.module;
            g.setColour (sel ? look::groove.brighter (0.1f) : look::recess); g.fillRect (r);
            g.setColour (groupColour (k)); g.fillRect (r.withHeight (3));
            const auto led = juce::Rectangle<float> (9, 9).withCentre ({ r.getX() + 11, r.getCentreY() + 1 }); g.setColour (juce::Colour (0xff3a2a18)); g.fillEllipse (led); if (on) { g.setColour (look::amber); g.fillEllipse (led); }
            g.setColour (on || sel ? look::bone : look::faded); g.setFont (look::print (12, sel)); g.drawText (qe::masterFx[k].name, r.withTrimmedLeft (20), juce::Justification::centredLeft, false);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const float w = (float) getWidth() / 12; const int i = juce::jlimit (0, 11, (int) (e.position.x / w)), k = page.ctx.proc.effectOrder[(size_t) i];
        if (e.position.x - w * (float) i < 20) { auto* p = page.ctx.proc.globalParam (moduleParam (k, 0)); p->beginChangeGesture(); p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f); p->endChangeGesture(); }
        page.showModule (k);
    }
private:
    FxPage& page;
};

//==============================================================================
// Draws the real routing: only what is switched on, in the order in which it runs.
class FxPage::Flow final : public juce::Component
{
public:
    explicit Flow (FxPage& p) : page (p) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (look::recess); g.setColour (look::groove); g.drawRect (getLocalBounds(), 1);
        const int route = page.globalInt (GP::gRoute), w = getWidth(); std::array<int, 5> count {};
        for (int v = 0; v < 8; ++v) { auto* q = page.ctx.proc.voiceParam (v, VP::vChain); ++count[(size_t) juce::roundToInt (q->convertFrom0to1 (q->getValue()))]; }
        juce::StringArray analog; if (page.globalInt (GP::tbOn)) analog.add ("Tube"); if (page.globalInt (GP::dsOn)) analog.add ("Dist"); if (page.globalInt (GP::mfOn)) analog.add ("Filter"); const auto an = analog.isEmpty() ? juce::String ("Analog off") : analog.joinIntoString (" > ");
        juce::StringArray series, space; for (int k : page.ctx.proc.effectOrder) if (page.globalInt (moduleParam (k, 0))) ((route == qe::RoutingMode::Parallel || (route == qe::RoutingMode::Hybrid && qe::MasterRack::isSpace (k))) ? space : series).add (qe::masterFx[k].name);
        juce::String fx = series.joinIntoString (" > "); if (! space.isEmpty()) fx << (fx.isEmpty() ? "" : " > ") << "(" << space.joinIntoString (" + ") << ")"; if (fx.isEmpty()) fx = "Effects off";
        const char* names[] = { "Full chain", "Skip analog", "Skip effects", "Direct", "Own output" }; const int xA = 118, wA = 128, xF = xA + wA + 16, wF = w - xF - 62, out = w - 50; int used = 0; for (int c : count) used += c > 0; const int pitch = juce::jlimit (28, 60, (getHeight() - 40) / juce::jmax (1, used)); int y = juce::jmax (10, (getHeight() - 24 - pitch * used) / 2 + (pitch - 20) / 2); const int top = y;
        auto box = [&] (int x, int yy, int ww, const juce::String& t, juce::Colour c) { g.setColour (look::steel.brighter (0.05f)); g.fillRect (x, yy, ww, 20); g.setColour (c); g.drawRect (x, yy, ww, 20, 1); g.setColour (look::bone); g.setFont (look::print (12.5f)); g.drawFittedText (t, x + 4, yy, ww - 8, 20, juce::Justification::centred, 1, 0.75f); };
        auto wire = [&] (int x1, int x2, int yy) { g.setColour (look::faded); g.drawHorizontalLine (yy + 10, (float) x1, (float) x2); };
        int last = 0;
        for (int c = 0; c < 5; ++c)
        {
            if (count[(size_t) c] == 0) continue;
            g.setColour (look::bone); g.setFont (look::print (12.5f)); g.drawText (juce::String (count[(size_t) c]) + "x " + names[c], 8, y, 106, 20, juce::Justification::centredLeft);
            int x = 104; if (c == 0 || c == 2) { wire (x, xA, y); box (xA, y, wA, an, look::rust); x = xA + wA; }
            if (c < 2) { wire (x, xF, y); box (xF, y, wF, fx, look::verdigris); x = xF + wF; }
            if (c < 4) { wire (x, out, y); last = y; } else { wire (x, xF, y); box (xF, y, wF, "Separate outputs of the plugin", look::zinc); }
            y += pitch;
        }
        g.setColour (look::faded); g.drawVerticalLine (out, (float) top + 10, (float) last + 11); g.setColour (look::bone); g.setFont (look::print (12, true)); g.drawText ("Out", out + 8, top, 40, 20, juce::Justification::centredLeft);
        juce::StringArray notes; if (route == qe::RoutingMode::CrossVoice) notes.add ("Each voice also feeds the effects of the next voice"); if (page.globalInt (GP::gDual)) notes.add ("Odd voices left, even voices right"); if (page.globalInt (GP::fbOn)) notes.add ("Feedback on");
        g.setColour (look::amber); g.setFont (look::print (12.5f)); g.drawText (notes.joinIntoString (".  "), 8, getHeight() - 20, w - 16, 16, juce::Justification::centredLeft, true);
    }
private:
    FxPage& page;
};

//==============================================================================
FxPage::FxPage (EditContext& c) : ctx (c)
{
    setOpaque (true);
    auto put = [this] (ParamControl* k, int p, bool g, juce::Rectangle<int> r) { controls.add (k); addAndMakeVisible (k); k->setBounds (r); byParam[g ? 2000 + p : p] = k; return k; };
    auto knob = [&] (int p, bool g, const char* n, juce::Colour col, int x, int y, int w = 56) { auto* k = new Knob (ctx, p, g, n, col); put (k, p, g, { x, y, w, 60 }); return k; };
    auto menu = [&] (int p, bool g, int x, int y, int w) { return put (new Menu (ctx, p, g), p, g, { x, y, w, 22 }); };
    auto toggle = [&] (int p, bool g, const char* n, int x, int y, int w) { return put (new Switch (ctx, p, g, n), p, g, { x, y, w, 20 }); };

    // Voice slots
    for (int s = 0; s < 2; ++s)
    {
        const int b = s ? VP::x2Type : VP::x1Type, x = 22 + s * 292; const auto col = s ? look::rust : look::amber;
        auto* types = new Menu (ctx, b, false); put (types, b, false, { x + 44, 34, 128, 22 });
        types->onUserChange = [this, b] (int t)   // a newly chosen effect starts from its own useful settings
        {
            for (int v = 0; v < qe::kNumVoices; ++v)
                if (v == ctx.voice || ctx.linked)
                    for (int i = 0; i < 4; ++i) ctx.proc.voiceParam (v, b + 1 + i)->setValueNotifyingHost ((float) qe::voiceFx[t].ctl[i].def);
        };
        toggle (b + 9, false, "Sync", x + 178, 35, 58); menu (b + 10, false, x + 236, 34, 48);
        for (int i = 0; i < 4; ++i) slotKnobs[(size_t) s][(size_t) i] = knob (b + 1 + i, false, "", col, x + i * 71, 62, 70);
        knob (b + 5, false, "Mix", look::bone, x, 130, 70); knob (b + 6, false, "Input", look::zinc, x + 71, 130, 70); knob (b + 7, false, "Output", look::zinc, x + 142, 130, 70); toggle (b + 8, false, "Bypass", x + 214, 150, 74);
    }
    menu (VP::xRoute, false, 226, 7, 84)->setTooltip ("Slot 1 into slot 2, or both side by side"); menu (VP::vChain, false, 318, 7, 104)->setTooltip ("Which master sections this voice passes. Own output needs the voice's output enabled in the host.");
    // Master analog
    int x = 612; const auto r = look::rust;
    toggle (GP::tbOn, true, "Tube", x, 8, 66); menu (GP::tbType, true, x + 70, 7, 104);
    int i = 0; for (auto [p, n] : { std::pair { GP::tbIn, "Input" }, { GP::tbDrive, "Drive" }, { GP::tbBias, "Bias" }, { GP::tbHarm, "Harmonics" }, { GP::tbAsym, "Asymmetry" }, { GP::tbSag, "Sag" }, { GP::tbOut, "Output" }, { GP::tbMix, "Mix" } }) knob (p, true, n, r, x + 70 * i++, 32, 68);
    toggle (GP::dsOn, true, "Distortion", x, 103, 94); menu (GP::dsMode, true, x + 98, 102, 100); toggle (GP::mfOn, true, "Filter", x + 300, 103, 66); menu (GP::mfMode, true, x + 370, 102, 88); menu (GP::mfSides, true, x + 462, 102, 96);
    i = 0; for (auto [p, n] : { std::pair { GP::dsDrive, "Drive" }, { GP::dsTone, "Tone" }, { GP::dsSpread, "Spread" }, { GP::dsOut, "Output" }, { GP::dsMix, "Mix" } }) knob (p, true, n, r, x + 56 * i++, 130, 55);
    i = 0; for (auto [p, n] : { std::pair { GP::mfCut, "Cutoff" }, { GP::mfRes, "Reson." }, { GP::mfDrive, "Drive" }, { GP::mfSpread, "Spread" }, { GP::mfMod, "LFO" } }) knob (p, true, n, look::bone, x + 296 + 54 * i++, 130, 53);
    byParam[2000 + GP::mfMod]->setTooltip ("Global LFO 1 moves the cutoff by up to four octaves");
    // Master rack: controls of all twelve modules in the same place
    rack = std::make_unique<Rack> (*this); addAndMakeVisible (*rack); rack->setBounds (22, 230, 1156, 28);
    for (int m = 0; m < qe::MFx::count; ++m)
    {
        const auto& d = qe::masterFx[m]; const auto col = groupColour (m); toggle (moduleParam (m, 0), true, "On", 132, 276, 50);
        for (int k = 0; k < 5; ++k) { auto* kn = knob (moduleParam (m, 1 + k), true, d.ctl[k].name, col, 270 + 72 * k, 264, 70); kn->format = [m, k] (float v) { return fxText (qe::masterFx[m].ctl[k], v); }; }
        knob (moduleParam (m, 6), true, "Mix", look::bone, 644, 264, 70); knob (moduleParam (m, 7), true, "Input", look::zinc, 716, 264, 70); knob (moduleParam (m, 8), true, "Output", look::zinc, 788, 264, 70);
        toggle (moduleParam (m, 9), true, "Sync", 132, 300, 62); menu (moduleParam (m, 10), true, 196, 299, 66);
    }
    left.setBounds (196, 274, 30, 22); right.setBounds (230, 274, 30, 22); left.setTooltip ("Move this module earlier"); right.setTooltip ("Move this module later"); left.onClick = [this] { moveModule (-1); }; right.onClick = [this] { moveModule (1); }; addAndMakeVisible (left); addAndMakeVisible (right);
    menu (GP::gRoute, true, 940, 268, 108)->setTooltip ("Serial: one after the other. Parallel: side by side. Hybrid: colour in series, then delays and reverbs side by side. Cross-Voice: each voice also feeds the next voice's effects.");
    knob (GP::gCross, true, "Cross", look::zinc, 1056, 264, 56); toggle (GP::gDual, true, "Dual mono", 940, 300, 100)->setTooltip ("Odd voices left, even voices right");
    // Feedback matrix
    toggle (GP::fbOn, true, "On", 150, 347, 50);
    for (int s = 0; s < 7; ++s) for (int d = 0; d < 6; ++d) { const int p = GP::fOscOsc + s * 6 + d; put (new Cell (ctx, p), p, true, { 104 + d * 78, 394 + s * 26, 78, 26 }); }
    i = 0; for (auto [p, n] : { std::pair { GP::fbCut, "Filter" }, { GP::fbDamp, "Damping" }, { GP::fbTime, "Delay" }, { GP::fbProtect, "Protect" } }) knob (p, true, n, look::zinc, 582, 380 + 60 * i++, 62);
    byParam[2000 + GP::fbProtect]->setTooltip ("Turns loud loops down. Even at zero, every loop is limited.");
    flow = std::make_unique<Flow> (*this); addAndMakeVisible (*flow); flow->setBounds (662, 376, 516, 214);
    showModule (0); updateSlotLabels();
}
FxPage::~FxPage() = default;

void FxPage::updateSlotLabels()
{
    for (int s = 0; s < 2; ++s)
    {
        const int b = s ? VP::x2Type : VP::x1Type, type = voiceInt (b);
        if (type == shownType[(size_t) s]) continue;
        shownType[(size_t) s] = type; const auto& d = qe::voiceFx[type];
        for (int i = 0; i < 4; ++i) { auto* k = slotKnobs[(size_t) s][(size_t) i]; k->setLabel (d.ctl[i].name); k->setVisible (type != qe::Fx::Off); k->format = [type, i] (float v) { return fxText (qe::voiceFx[type].ctl[i], v); }; }
        for (int k = 5; k <= 8; ++k) byParam[b + k]->setVisible (type != qe::Fx::Off);
        byParam[b + 9]->setVisible (d.sync); byParam[b + 10]->setVisible (d.sync);
    }
}

void FxPage::showModule (int m)
{
    module = m;
    for (int k = 0; k < qe::MFx::count; ++k) for (int i = 0; i < qe::kMasterFxParamCount; ++i) byParam[2000 + moduleParam (k, i)]->setVisible (k == m && (i < 9 || qe::masterFx[k].sync));
    repaint();
}

void FxPage::moveModule (int dir)
{
    auto& o = ctx.proc.effectOrder; const int at = (int) (std::find (o.begin(), o.end(), module) - o.begin()), to = at + dir;
    if (to < 0 || to >= (int) o.size()) return;
    std::swap (o[(size_t) at], o[(size_t) to]); ctx.proc.commitEffectOrder(); repaint();
}

void FxPage::rebindVoice() { for (auto* c : controls) c->rebind(); updateSlotLabels(); repaint(); }

void FxPage::refresh()
{
    updateSlotLabels();
    watch << module << ctx.voice; for (int k : ctx.proc.effectOrder) watch << k << globalInt (moduleParam (k, 0)); for (int p : { GP::tbOn, GP::dsOn, GP::mfOn, GP::gRoute, GP::gDual, GP::fbOn }) watch << globalInt (p); for (int v = 0; v < qe::kNumVoices; ++v) { auto* q = ctx.proc.voiceParam (v, VP::vChain); watch << q->getValue(); }
    if (watch.changed()) { rack->repaint(); flow->repaint(); }
    byParam[2000 + GP::gCross]->setRelevant (globalInt (GP::gRoute) == qe::RoutingMode::CrossVoice);
    for (int s = 0; s < 2; ++s) { const int b = s ? VP::x2Type : VP::x1Type; const bool sync = voiceInt (b + 9) > 0 && qe::voiceFx[voiceInt (b)].sync; byParam[b + 1]->setRelevant (! sync); byParam[b + 10]->setRelevant (sync); }
    const bool sync = qe::masterFx[module].sync && globalInt (moduleParam (module, 9)) > 0; byParam[2000 + moduleParam (module, 1)]->setRelevant (! sync); byParam[2000 + moduleParam (module, 10)]->setRelevant (sync);
}

void FxPage::paint (juce::Graphics& g)
{
    using namespace look;
    g.fillAll (steel);
    for (int side : { 0, getWidth() - 12 }) { g.setColour (bamboo.darker (0.25f)); g.fillRect (side, 0, 12, getHeight()); g.setColour (bamboo.darker (0.55f)); for (int gx : { 2, 5, 9 }) g.drawVerticalLine (side + gx, 0, (float) getHeight()); }
    auto title = [&] (const juce::String& t, int x, int y, juce::Colour c, int w = 180) { g.setColour (c); g.fillRect (x, y + 5, 4, 14); g.setColour (bone); g.setFont (print (14.5f, true)); g.drawText (t, x + 10, y, w, 24, juce::Justification::centredLeft); };
    title ("Voice " + juce::String (ctx.voice + 1) + " effects", 22, 6, amber); title ("Master effects", 22, 203, verdigris); title (qe::masterFx[module].name, 22, 272, groupColour (module), 100); title ("Feedback matrix", 22, 345, rust); title ("Signal path", 662, 345, zinc);
    g.setColour (groove); g.drawVerticalLine (601, 6, 192); g.drawHorizontalLine (198, 22, 1178); g.drawHorizontalLine (338, 22, 1178); g.drawVerticalLine (652, 346, 622);
    g.setFont (print (12.5f)); g.setColour (faded); g.drawText ("Slot 1", 22, 34, 44, 22, juce::Justification::centredLeft); g.drawText ("Slot 2", 314, 34, 44, 22, juce::Justification::centredLeft);
    g.drawText ("Routing", 884, 268, 54, 22, juce::Justification::centredLeft);
    static const char* to[] = { "Oscillators", "Filters", "Voice FX", "Master", "Delays", "Granular" }; static const char* from[] = { "Oscillators", "Filters", "Voice FX", "All voices", "Master", "Delays", "Granular" };
    g.setFont (print (12.5f)); g.setColour (bone); for (int d = 0; d < 6; ++d) g.drawText (to[d], 104 + d * 78, 376, 78, 18, juce::Justification::centred);
    for (int s = 0; s < 7; ++s) g.drawText (from[s], 22, 394 + s * 26, 80, 26, juce::Justification::centredLeft);
    g.setColour (faded); g.drawText ("From the rows into the columns", 210, 347, 240, 20, juce::Justification::centredLeft); g.drawText ("Rows 1-3 stay within a voice when they return to it.", 22, 582, 480, 18, juce::Justification::centredLeft);
}
