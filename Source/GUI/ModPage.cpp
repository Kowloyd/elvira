#include "ModPage.h"

using qe::VP; using qe::GP; using qe::ModSrc; using qe::ModDst;

static juce::Colour cableColour (int source)
{
    static const juce::Colour c[] = { look::amber, look::rust, look::verdigris, juce::Colour (0xffd9c04a), juce::Colour (0xff7fa6d6), juce::Colour (0xffc58ac2), look::bone, juce::Colour (0xff9fb573) };
    const int group = source <= ModSrc::Lfo2 ? 0 : source <= ModSrc::GLfo2 ? 3 : source <= ModSrc::ModEnv ? 2 : source <= ModSrc::Follower ? 5 : source <= ModSrc::Clock ? 4 : source <= ModSrc::VoiceOut ? 1 : source <= ModSrc::Macro4 ? 6 : 7;
    return c[group];
}

//==============================================================================
class ModPage::Bay final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Bay (ModPage& p) : page (p)
    {
        setTitle ("Patchbay");
        for (int s = 1; s < ModSrc::count; ++s)
        {
            const int col = (s - 1) / kRows, row = (s - 1) % kRows;
            sources.push_back ({ s, qe::modSources[(size_t) s].name, { 4.0f + (float) col * 100, rowY (row), 96, kRow } });
        }
        struct D { int d; const char* n; };
        const auto G = [] (int g) { return (int) ModDst::Global + g; };
        const auto lfo = [] (int first, bool global) { std::vector<D> v; const int o = global ? (int) ModDst::Global : 0; for (auto [i, n] : { std::pair { 1, "Rate" }, { 4, "Depth" }, { 5, "Phase" }, { 6, "Offset" }, { 7, "Delay" }, { 8, "Fade in" }, { 11, "Width" } }) v.push_back ({ o + first + i, n }); return v; };
        const auto env = [] (int f) { return std::vector<D> { { f, "Attack" }, { f + 1, "Decay" }, { f + 2, "Sustain" }, { f + 3, "Release" }, { f + 4, "Amount" }, { f + 5, "Velocity" } }; };
        struct Group { int col; const char* title; std::vector<D> items; int page = 0; };
        const std::vector<Group> groups {
            { 0, "Osc A", { { ModDst::PitchA, "Pitch" }, { VP::aFine, "Fine" }, { VP::aDetune, "Detune" }, { VP::aFreq, "Freq" }, { VP::aPhase, "Phase" }, { VP::aRand, "Rnd phase" }, { VP::aLevel, "Level" }, { VP::aPan, "Pan" }, { VP::aPW, "Width" }, { VP::aWtPos, "Table pos" }, { VP::aMorph, "Morph" }, { VP::aHarm, "Harmonics" } } },
            { 1, "Osc B", { { ModDst::PitchB, "Pitch" }, { VP::bAmount, "Amount" }, { VP::bRatio, "Ratio" }, { VP::bFRatio, "Freq ratio" }, { VP::bFeed, "Feedback" }, { VP::bDepth, "Depth" }, { VP::bRate, "Mod rate" }, { VP::bPhase, "Phase" }, { VP::bSync, "Sync" }, { VP::bFine, "Fine" }, { VP::bFreq, "Freq" }, { VP::bLevel, "Level" }, { VP::bPan, "Pan" } } },
            { 2, "Osc C", { { ModDst::PitchC, "Pitch" }, { VP::cFine, "Fine" }, { VP::cFreq, "Freq" }, { VP::cLevel, "Level" }, { VP::cPan, "Pan" }, { VP::rDecay, "R decay" }, { VP::rDamp, "R damping" }, { VP::rExcite, "R excite" }, { VP::rReso, "R reson." }, { VP::rMat, "R material" }, { VP::rInharm, "R inharm" }, { VP::dTilt, "Add tilt" }, { VP::dOdd, "Add odd" } } },
            { 3, "Grains", { { VP::gSize, "Size" }, { VP::gDens, "Density" }, { VP::gPos, "Position" }, { VP::gPitch, "Pitch" }, { VP::gRand, "Random" }, { VP::gSpread, "Spread" } } },
            { 3, "Spectral", { { VP::sTilt, "Tilt" }, { VP::sBlur, "Blur" }, { VP::sPeak, "Peak" }, { VP::sStretch, "Stretch" }, { VP::fAmount, "FB amount" }, { VP::fTone, "FB tone" } } },
            { 4, "Voice", { { VP::vLevel, "Level" }, { VP::vPan, "Pan" }, { VP::vTune, "Tune" }, { VP::glide, "Glide" }, { VP::lAB, "A > B" }, { VP::lBC, "B > C" }, { VP::lCA, "C > A" }, { VP::lAC, "A > C" } } },
            { 4, "Sequencer", { { VP::sqRate, "Rate" }, { VP::sqSwing, "Swing" }, { VP::sqProb, "Probab." }, { VP::sqSkip, "Skip" }, { VP::sqVar, "Variation" }, { VP::sqGate, "Gate" } } },
            { 5, "Arp", { { G (GP::arRate), "Rate" }, { G (GP::arGate), "Gate" }, { G (GP::arSwing), "Swing" }, { G (GP::arVel), "Velocity" }, { G (GP::arProb), "Probab." } } },
            { 5, "Filter", { { VP::fCut, "Cutoff" }, { VP::fRes, "Resonance" }, { VP::fDrive, "Drive" }, { VP::fSat, "Saturation" }, { VP::fEnv, "Env" }, { VP::fKey, "Key track" }, { VP::fStereo, "Stereo" }, { VP::fMorph, "Character" } } },
            { 6, "Amp env", env (VP::aeAttack) }, { 6, "Filter env", env (VP::feAttack) }, { 7, "Mod env", env (VP::meAttack) },
            { 7, "Generators", { { VP::rndRate, "Rnd rate" }, { VP::rndSmooth, "Rnd smooth" }, { VP::shRate, "S&H rate" }, { VP::folAttack, "Fol attack" }, { VP::folRelease, "Fol rel." } } },
            { 8, "LFO 1", lfo (VP::l1Wave, false) }, { 9, "LFO 2", lfo (VP::l2Wave, false) }, { 10, "Global LFO 1", lfo (GP::gl1Wave, true) }, { 11, "Global LFO 2", lfo (GP::gl2Wave, true) },
            { 12, "Global", { { G (GP::gVolume), "Volume" }, { G (GP::gTune), "Tuning" }, { G (GP::gUniDet), "Uni detune" }, { G (GP::gUniSpread), "Uni spread" }, { G (GP::gWheelB), "Wheel > B" }, { G (GP::gPressCut), "Press > cut" }, { G (GP::gSlideWt), "Slide > tbl" }, { G (GP::gBpm), "Tempo" } } } };
        // Further pages: voice and analog effects, master modules, feedback
        std::vector<Group> all = groups;
        for (int s = 0; s < 2; ++s) { const int b = s ? VP::x2Type : VP::x1Type; all.push_back ({ s, s ? "FX slot 2" : "FX slot 1", { { b + 1, "Control 1" }, { b + 2, "Control 2" }, { b + 3, "Control 3" }, { b + 4, "Control 4" }, { b + 5, "Mix" }, { b + 6, "Input" }, { b + 7, "Output" } }, 1 }); }
        all.push_back ({ 3, "Tube", { { G (GP::tbIn), "Input" }, { G (GP::tbDrive), "Drive" }, { G (GP::tbBias), "Bias" }, { G (GP::tbHarm), "Harmonics" }, { G (GP::tbAsym), "Asymmetry" }, { G (GP::tbSag), "Sag" }, { G (GP::tbOut), "Output" }, { G (GP::tbMix), "Mix" } }, 1 });
        all.push_back ({ 5, "Distortion", { { G (GP::dsDrive), "Drive" }, { G (GP::dsTone), "Tone" }, { G (GP::dsSpread), "Spread" }, { G (GP::dsOut), "Output" }, { G (GP::dsMix), "Mix" } }, 1 });
        all.push_back ({ 7, "Master filter", { { G (GP::mfCut), "Cutoff" }, { G (GP::mfRes), "Resonance" }, { G (GP::mfDrive), "Drive" }, { G (GP::mfSpread), "Spread" }, { G (GP::mfMod), "LFO" } }, 1 });
        all.push_back ({ 9, "Loops", { { G (GP::gCross), "Cross" }, { G (GP::fbCut), "FB filter" }, { G (GP::fbDamp), "FB damping" }, { G (GP::fbTime), "FB delay" }, { G (GP::fbProtect), "FB protect" } }, 1 });
        for (int m = 0; m < qe::MFx::count; ++m) { Group q { m, qe::masterFx[m].name, {}, 2 }; const int b = G (GP::xHallOn + m * qe::kMasterFxParamCount); for (int k = 0; k < 5; ++k) q.items.push_back ({ b + 1 + k, qe::masterFx[m].ctl[k].name }); q.items.push_back ({ b + 6, "Mix" }); q.items.push_back ({ b + 7, "Input" }); q.items.push_back ({ b + 8, "Output" }); all.push_back (q); }
        static const char* rows[] = { "Oscillators", "Filters", "Voice FX", "All voices", "Master", "Delays", "Granular" }; static const char* cols[] = { "> Osc", "> Filter", "> Voice FX", "> Master", "> Delays", "> Granular" };
        for (int s = 0; s < 7; ++s) { Group q { s, rows[s], {}, 3 }; for (int d = 0; d < 6; ++d) q.items.push_back ({ G (GP::fOscOsc + s * 6 + d), cols[d] }); all.push_back (q); }
        all.push_back ({ 0, "Drone", { { VP::drLevel, "Level" }, { VP::drPan, "Pan" }, { VP::drFine, "Fine" }, { VP::drFreq, "Frequency" }, { VP::drIn, "Fade in" }, { VP::drOut, "Fade out" }, { VP::drDrift, "Drift" }, { VP::drRate, "Drift rate" }, { VP::drMove, "Movement" }, { VP::drMoveRate, "Move rate" } }, 4 });
        all.push_back ({ 2, "All drones", { { G (GP::drEvolve), "Evolution" } }, 4 }); all.push_back ({ 4, "Chord", { { G (GP::chSpread), "Spread" }, { G (GP::chStrum), "Strum" }, { G (GP::chRandom), "Random" } }, 4 });
        all.push_back ({ 6, "Generative", { { G (GP::gnDensity), "Density" }, { G (GP::gnLength), "Length" }, { G (GP::gnMutate), "Mutation" } }, 4 }); all.push_back ({ 8, "Morph", { { G (GP::mph), "Position" } }, 4 });
        static const char* pageNames[] = { "Voice", "Effects", "Master FX", "Feedback", "Play" };
        for (int i = 0; i < 5; ++i) { auto* b = tabs.add (new juce::TextButton (pageNames[i])); addAndMakeVisible (b); b->setBounds (784 + i * 74, 256, 72, 22); b->onClick = [this, i] { showPage (i); }; }
        std::array<std::array<int, 13>, 5> used {};
        for (auto& g : all)
        {
            int& row = used[(size_t) g.page][(size_t) g.col];
            const float x = 212.0f + (float) g.col * 72.6f;
            titles.push_back ({ g.title, { x, rowY (row), 72, kRow }, g.page });
            ++row;
            for (auto& i : g.items) dests.push_back ({ i.d, i.n, { x, rowY (row++), 72, kRow }, g.page });
        }
        showPage (0);
    }

    size_t destCount() const { return dests.size(); }
    // Repaints only the lights whose brightness has visibly changed.
    void refreshLights()
    {
        const auto& live = page.ctx.proc.live();
        for (size_t i = 0; i < sources.size(); ++i)
        {
            const int v = (int) (juce::jlimit (0.0f, 1.0f, std::abs (live.sourceView (page.ctx.voice, sources[i].code))) * 10.0f + 0.5f);
            if (v != lights[i]) { lights[i] = v; repaint (sources[i].area.withWidth (15).toNearestInt()); }
        }
    }
    void showPage (int p) { shown = p; hover = nullptr; for (int i = 0; i < tabs.size(); ++i) tabs[i]->setColour (juce::TextButton::buttonColourId, i == p ? look::groove.brighter (0.15f) : look::steel); repaint(); }
    void reveal (int dest) { for (auto& j : dests) if (j.code == dest && j.page != shown) showPage (j.page); }

    void paint (juce::Graphics& g) override
    {
        const auto& mods = page.ctx.proc.mods; const auto& live = page.ctx.proc.live(); const int voice = page.ctx.voice;
        g.setColour (look::recess); g.fillRect (getLocalBounds());
        g.setColour (look::steel); g.fillRect (0, 0, 204, getHeight());

        std::array<bool, ModSrc::count> srcUsed {}; std::map<int, bool> dstUsed;
        for (auto& c : mods.slots) if (c.source) { srcUsed[(size_t) c.source] = true; dstUsed[c.dest] = true; }

        const auto clip = g.getClipBounds().toFloat();
        for (auto& t : titles) if (t.page == shown && clip.intersects (t.area)) { g.setColour (look::bone); g.setFont (look::print (11.5f, true)); g.drawText (t.text, t.area, juce::Justification::centredLeft, false); }
        for (auto& j : sources)
        {
            if (! clip.intersects (j.area)) continue;
            const float v = std::abs (live.sourceView (voice, j.code));
            const auto col = cableColour (j.code);
            drawJack (g, j, j.code == armed || j.code == dragSource ? look::bone : col, srcUsed[(size_t) j.code], juce::jlimit (0.0f, 1.0f, v), &j == hover);
        }
        for (auto& j : dests) if (j.page == shown && clip.intersects (j.area)) drawJack (g, j, look::faded, dstUsed.count (j.code) > 0, 0, &j == hover);

        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < qe::ModPatch::kSlots; ++i)
            {
                const auto& c = mods.slots[(size_t) i];
                if (c.source == 0 || (i == page.selection) != (pass == 1) || ! onPage (c.dest)) continue;
                const bool here = c.targetVoice == 0 || c.targetVoice == voice + 1;
                const auto path = cable (centre (sources, c.source), centre (dests, c.dest));
                const auto col = cableColour (c.source);
                const float alpha = pass == 1 ? 1.0f : ! c.on ? 0.18f : here ? 0.62f : 0.25f;
                if (pass == 1) { g.setColour (look::recess); g.strokePath (path, juce::PathStrokeType (6.0f)); }
                g.setColour (col.withAlpha (alpha)); g.strokePath (path, juce::PathStrokeType (pass == 1 ? 3.2f : 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        if (dragSource > 0) { g.setColour (cableColour (dragSource)); g.strokePath (cable (centre (sources, dragSource), dragPos), juce::PathStrokeType (3.0f)); }
        if (hasKeyboardFocus (true)) { g.setColour (look::groove.brighter (0.4f)); g.drawRect (getLocalBounds(), 1); }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto* h = at (e.position);
        if (h != hover)
        {
            hover = h;
            setMouseCursor (h ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            setTooltip (h == nullptr ? juce::String() : isDest (h) ? juce::String (ModDst::name (h->code)) : juce::String (h->name) + ": drag to a destination");
            repaint();
        }
    }
    void mouseExit (const juce::MouseEvent&) override { hover = nullptr; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        page.grabKeyboardFocus();
        const auto* j = at (e.position);
        if (j != nullptr && ! isDest (j)) { dragSource = j->code; dragPos = e.position; repaint(); return; }
        if (j != nullptr)
        {
            if (armed > 0) { page.connect (armed, j->code); armed = 0; repaint(); return; }
            // Click a destination: step through the cables that end there.
            const int start = page.selection;
            for (int k = 1; k <= qe::ModPatch::kSlots; ++k)
            {
                const int i = (juce::jmax (start, -1) + k + qe::ModPatch::kSlots) % qe::ModPatch::kSlots;
                const auto& c = page.ctx.proc.mods.slots[(size_t) i];
                if (c.source && c.dest == j->code) { page.select (i); return; }
            }
            return;
        }
        armed = 0;
        // Click a cable
        int best = -1; float bestD = 7.0f;
        for (int i = 0; i < qe::ModPatch::kSlots; ++i)
        {
            const auto& c = page.ctx.proc.mods.slots[(size_t) i];
            if (c.source == 0 || ! onPage (c.dest)) continue;
            juce::Point<float> nearest;
            cable (centre (sources, c.source), centre (dests, c.dest)).getNearestPoint (e.position, nearest);
            if (nearest.getDistanceFrom (e.position) < bestD) { bestD = nearest.getDistanceFrom (e.position); best = i; }
        }
        page.select (best);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (dragSource > 0) { dragPos = e.position; hover = at (e.position); repaint(); } }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragSource <= 0) return;
        const int s = dragSource; dragSource = 0;
        const auto* j = at (e.position);
        if (j != nullptr && isDest (j)) page.connect (s, j->code);
        else if (j != nullptr && j->code == s) armed = armed == s ? 0 : s;   // a plain click arms the source; then click a destination
        repaint();
    }

    juce::Point<float> jackPosition (bool dest, int code) const { return centre (dest ? dests : sources, code); }

private:
    struct Jack { int code; juce::String name; juce::Rectangle<float> area; int page = 0; };
    struct Title { juce::String text; juce::Rectangle<float> area; int page; };
    bool onPage (int dest) const { for (auto& j : dests) if (j.code == dest) return j.page == shown; return false; }
    static constexpr int kRows = 16; static constexpr float kRow = 17.4f;
    static float rowY (int r) { return 6.0f + (float) r * kRow; }

    bool isDest (const Jack* j) const { return ! dests.empty() && j >= dests.data() && j < dests.data() + dests.size(); }
    const Jack* at (juce::Point<float> p) const
    {
        for (auto& j : sources) if (j.area.contains (p)) return &j;
        for (auto& j : dests) if (j.page == shown && j.area.contains (p)) return &j;
        return nullptr;
    }
    static juce::Point<float> centre (const std::vector<Jack>& v, int code) { for (auto& j : v) if (j.code == code) return { j.area.getX() + 6.5f, j.area.getCentreY() }; return {}; }
    static juce::Path cable (juce::Point<float> a, juce::Point<float> b)
    {
        const float sag = 18.0f + 0.12f * a.getDistanceFrom (b);
        juce::Path p; p.startNewSubPath (a); p.cubicTo (a.translated ((b.x - a.x) * 0.25f, sag), b.translated ((a.x - b.x) * 0.25f, sag), b);
        return p;
    }
    static void drawJack (juce::Graphics& g, const Jack& j, juce::Colour c, bool used, float level, bool over)
    {
        const auto r = juce::Rectangle<float> (11, 11).withCentre ({ j.area.getX() + 6.5f, j.area.getCentreY() });
        g.setColour (juce::Colour (0xff0c0d0e)); g.fillEllipse (r);
        g.setColour (over ? look::bone : used ? c : look::groove.brighter (0.25f)); g.drawEllipse (r.reduced (0.8f), 1.6f);
        if (level > 0.02f) { g.setColour (c.withAlpha (level)); g.fillEllipse (r.reduced (3.2f)); }
        g.setColour (over || used ? look::bone : look::faded); g.setFont (look::print (11.5f));
        g.drawFittedText (j.name, (j.area.withTrimmedLeft (15)).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
    }

    ModPage& page;
    std::vector<Jack> sources, dests; std::array<int, ModSrc::count> lights {};
    std::vector<Title> titles;
    juce::OwnedArray<juce::TextButton> tabs; int shown = 0;
    const Jack* hover = nullptr;
    int dragSource = 0, armed = 0;
    juce::Point<float> dragPos;
};

//==============================================================================
class ModPage::List final : public juce::ListBox, private juce::ListBoxModel
{
public:
    explicit List (ModPage& p) : page (p) { setModel (this); setRowHeight (20); setTitle ("Connections"); setColour (juce::ListBox::backgroundColourId, look::recess); setColour (juce::ListBox::outlineColourId, look::groove); setOutlineThickness (1); }
    ~List() override { setModel (nullptr); }
    void rebuild()
    {
        slots.clear();
        for (int i = 0; i < qe::ModPatch::kSlots; ++i) if (page.ctx.proc.mods.slots[(size_t) i].source) slots.push_back (i);
        updateContent(); follow(); repaint();
    }
    void follow()
    {
        const auto it = std::find (slots.begin(), slots.end(), page.selection);
        busy = true; if (it == slots.end()) deselectAllRows(); else selectRow ((int) (it - slots.begin())); busy = false;
    }
    int count() const { return (int) slots.size(); }
private:
    int getNumRows() override { return (int) slots.size(); }
    juce::String getNameForRow (int r) override { return r < (int) slots.size() ? text (page.ctx.proc.mods.slots[(size_t) slots[(size_t) r]]) : juce::String(); }
    static juce::String text (const qe::ModConnection& c)
    {
        juce::String s (qe::modSources[(size_t) c.source].name);
        if (c.sourceVoice) s << " (v" << c.sourceVoice << ")";
        s << " > " << juce::String (ModDst::name (c.dest));
        if (c.targetVoice) s << " (v" << c.targetVoice << ")";
        return s;
    }
    void paintListBoxItem (int r, juce::Graphics& g, int w, int h, bool sel) override
    {
        if (r >= (int) slots.size()) return;
        const auto& c = page.ctx.proc.mods.slots[(size_t) slots[(size_t) r]];
        if (sel) { g.setColour (look::groove); g.fillRect (0, 0, w, h); }
        g.setColour (cableColour (c.source).withAlpha (c.on ? 1.0f : 0.3f)); g.fillRect (4, 5, 4, h - 10);
        g.setColour (c.on ? look::bone : look::faded); g.setFont (look::print (12.5f));
        g.drawText (text (c), 14, 0, w - 62, h, juce::Justification::centredLeft, true);
        g.setColour (look::amber); g.drawText (juce::String (juce::roundToInt (c.amount * 100)) + "%", w - 48, 0, 42, h, juce::Justification::centredRight);
    }
    void selectedRowsChanged (int r) override { if (! busy && r >= 0 && r < (int) slots.size()) page.select (slots[(size_t) r]); }
    void deleteKeyPressed (int) override { page.removeSelected(); }
    ModPage& page; std::vector<int> slots; bool busy = false;
};

//==============================================================================
class ModPage::Dial final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Dial (ModPage& p, juce::String n, double lo, double hi, double def, double centre, std::function<double& (qe::ModConnection&)> f, std::function<juce::String (double)> show)
        : name (std::move (n)), field (std::move (f)), format (std::move (show))
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        slider.setRange (lo, hi); if (centre > 0) slider.setSkewFactorFromMidPoint (centre);
        slider.setDoubleClickReturnValue (true, def); slider.setTitle ("Connection " + name);
        slider.setColour (juce::Slider::rotarySliderFillColourId, look::amber);
        slider.onValueChange = [this, &p] { p.edit ([this] (qe::ModConnection& c) { field (c) = slider.getValue(); }); p.seenVersion = p.ctx.proc.modVersion; p.list->repaint(); repaint(); };
        addAndMakeVisible (slider);
    }
    void load (qe::ModConnection* c) { setEnabled (c != nullptr); setAlpha (c ? 1.0f : 0.35f); if (c) slider.setValue (field (*c), juce::dontSendNotification); repaint(); }
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedBottom (28)); }
    void paint (juce::Graphics& g) override
    {
        g.setFont (look::print (12.5f)); g.setColour (look::bone); g.drawText (name, getLocalBounds().removeFromBottom (28).removeFromTop (14), juce::Justification::centred, false);
        g.setColour (look::amber); g.drawText (format (slider.getValue()), getLocalBounds().removeFromBottom (14), juce::Justification::centred, false);
    }
private:
    juce::Slider slider; juce::String name; std::function<double& (qe::ModConnection&)> field; std::function<juce::String (double)> format;
};

//==============================================================================
class ModPage::LfoView final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit LfoView (ModPage& p) : page (p) {}
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.fillAll (look::recess); g.setColour (look::groove.withAlpha (0.7f)); g.drawHorizontalLine (getHeight() / 2, 0, r.getWidth());
        const int wave = (int) value (0); const double phase = value (5), width = value (11); const auto& drawn = page.ctx.proc.mods.drawn[(size_t) page.lfoShown];
        const int cycles = wave >= 6 && wave <= 8 ? 8 : 1;   // random shapes: show eight steps
        juce::Path p; const int n = getWidth();
        for (int i = 0; i <= n; ++i)
        {
            const double t = (double) i / n * cycles + phase, c = std::floor (t);
            const float y = r.getHeight() * 0.5f - (float) lfo.shape (wave, t - c, (long long) c, width, drawn.data()) * (r.getHeight() * 0.5f - 5);
            if (i == 0) p.startNewSubPath (0, y); else p.lineTo ((float) i, y);
        }
        g.setColour (cableColour (page.lfoShown < 2 ? 1 : 3)); g.strokePath (p, juce::PathStrokeType (1.7f));
        // Level of the running LFO
        const float now = page.ctx.proc.live().sourceView (page.ctx.voice, ModSrc::Lfo1 + page.lfoShown);
        g.setColour (look::bone); g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre ({ r.getRight() - 7, r.getHeight() * 0.5f - now * (r.getHeight() * 0.5f - 5) }));
        g.setColour (look::groove); g.drawRect (getLocalBounds(), 1);
        if (wave == 9) { g.setFont (look::print (12.5f)); g.setColour (look::faded); g.drawText ("Draw here", 6, 3, 80, 14, juce::Justification::left); }
    }
    void mouseDown (const juce::MouseEvent& e) override { last = -1; draw (e.position); }
    void mouseDrag (const juce::MouseEvent& e) override { draw (e.position); }
    int waveValue() const { return (int) value (0); }
private:
    double value (int i) const { auto* p = page.lfoByParam[(size_t) page.lfoShown][(size_t) i]->param(); return p->convertFrom0to1 (p->getValue()); }
    void draw (juce::Point<float> pos)
    {
        if (waveValue() != 9) return;
        auto& d = page.ctx.proc.mods.drawn[(size_t) page.lfoShown];
        const int i = juce::jlimit (0, qe::kDrawnPoints - 1, (int) (pos.x / (float) getWidth() * qe::kDrawnPoints));
        const float v = juce::jlimit (-1.0f, 1.0f, 1.0f - 2.0f * pos.y / (float) getHeight());
        if (last < 0) d[(size_t) i] = v;
        else for (int k = juce::jmin (i, last); k <= juce::jmax (i, last); ++k) d[(size_t) k] = last == i ? v : juce::jmap ((float) k, (float) last, (float) i, lastV, v);
        last = i; lastV = v;
        page.ctx.proc.commitModulation(); repaint();
    }
    ModPage& page; qe::Lfo lfo; int last = -1; float lastV = 0;
};

//==============================================================================
ModPage::ModPage (EditContext& c) : ctx (c)
{
    setOpaque (true); setWantsKeyboardFocus (true);
    bay = std::make_unique<Bay> (*this); addAndMakeVisible (*bay); bay->setBounds (22, 6, 1156, 284);
    list = std::make_unique<List> (*this); addAndMakeVisible (*list); list->setBounds (22, 328, 262, 292);

    auto pct = [] (double v) { return juce::String (juce::roundToInt (v * 100)) + "%"; };
    auto sec = [] (double v) { return v < 1 ? juce::String (juce::roundToInt (v * 1000)) + " ms" : juce::String (v, 2) + " s"; };
    auto times = [] (double v) { return juce::String (v, 2) + "x"; };
    using MC = qe::ModConnection;
    auto dial = [this] (Dial* d, int x, int y, const char* tip) { dials.add (d); addAndMakeVisible (d); d->setBounds (x, y, 88, 84); d->setTooltip (tip); };
    dial (new Dial (*this, "Amount", -1, 1, 0, 0, [] (MC& m) -> double& { return m.amount; }, pct), 296, 392, "How far, and in which direction, the destination moves");
    dial (new Dial (*this, "Offset", -1, 1, 0, 0, [] (MC& m) -> double& { return m.offset; }, pct), 384, 392, "Added to the source");
    dial (new Dial (*this, "Curve", -1, 1, 0, 0, [] (MC& m) -> double& { return m.curve; }, pct), 472, 392, "Bends the response: right for slow starts, left for fast ones");
    dial (new Dial (*this, "Slew", 0, 5, 0, 0.3, [] (MC& m) -> double& { return m.slew; }, sec), 296, 480, "Smooths fast changes");
    dial (new Dial (*this, "Source scale", 0, 4, 1, 1, [] (MC& m) -> double& { return m.sourceScale; }, times), 384, 480, "Multiplies the source before it is limited to 100%");
    dial (new Dial (*this, "Dest scale", 0, 4, 1, 1, [] (MC& m) -> double& { return m.destScale; }, times), 472, 480, "Multiplies the result");

    fromVoice.addItem ("Own voice", 1); toVoice.addItem ("All voices", 1);
    for (int v = 1; v <= qe::kNumVoices; ++v) { fromVoice.addItem ("Voice " + juce::String (v), v + 1); toVoice.addItem ("Voice " + juce::String (v), v + 1); }
    polarity.addItemList ({ "As source", "Bipolar", "Unipolar" }, 1);
    fromVoice.setTitle ("Source voice"); toVoice.setTitle ("Target voice"); polarity.setTitle ("Polarity");
    fromVoice.setBounds (296, 344, 86, 22); toVoice.setBounds (386, 344, 86, 22); polarity.setBounds (476, 344, 86, 22);
    fromVoice.onChange = [this] { if (! loading) edit ([this] (MC& m) { m.sourceVoice = fromVoice.getSelectedId() - 1; }); };
    toVoice.onChange = [this] { if (! loading) edit ([this] (MC& m) { m.targetVoice = toVoice.getSelectedId() - 1; }); };
    polarity.onChange = [this] { if (! loading) edit ([this] (MC& m) { m.polarity = (qe::ModPolarity) (polarity.getSelectedId() - 1); }); };
    enabled.setBounds (296, 580, 60, 20); invert.setBounds (362, 580, 80, 20); remove.setBounds (476, 578, 86, 24);
    enabled.onClick = [this] { if (! loading) edit ([this] (MC& m) { m.on = enabled.getToggleState(); }); };
    invert.onClick = [this] { if (! loading) edit ([this] (MC& m) { m.invert = invert.getToggleState(); }); };
    remove.onClick = [this] { removeSelected(); };
    for (auto* x : std::initializer_list<juce::Component*> { &fromVoice, &toVoice, &polarity, &enabled, &invert, &remove }) addAndMakeVisible (x);

    // LFOs: four sets of controls in the same place, one visible at a time
    static const char* tabNames[] = { "LFO 1", "LFO 2", "Global 1", "Global 2" };
    for (int i = 0; i < 4; ++i)
    {
        auto* b = tabs.add (new juce::TextButton (tabNames[i])); b->setBounds (586 + i * 76, 301, 74, 22); b->onClick = [this, i] { showLfo (i); }; addAndMakeVisible (b);
        const bool global = i >= 2; const int first = i == 0 ? (int) VP::l1Wave : i == 1 ? (int) VP::l2Wave : i == 2 ? (int) GP::gl1Wave : (int) GP::gl2Wave;
        const auto col = cableColour (global ? 3 : 1);
        auto add = [&] (ParamControl* pc, int k, juce::Rectangle<int> r) { controls.add (pc); addChildComponent (pc); pc->setBounds (r); lfoControls[(size_t) i].add (pc); lfoByParam[(size_t) i][(size_t) k] = pc; };
        add (new Menu (ctx, first, global), 0, { 820, 334, 124, 22 });
        add (new Switch (ctx, first + 2, global, "Tempo sync"), 2, { 820, 364, 124, 20 });
        add (new Menu (ctx, first + 3, global), 3, { 820, 390, 124, 22 });
        add (new Switch (ctx, first + 9, global, "Retrigger"), 9, { 960, 334, 110, 20 });
        add (new Switch (ctx, first + 10, global, "Unipolar"), 10, { 960, 364, 110, 20 });
        lfoByParam[(size_t) i][9]->setTooltip ("On: restarts with every note. Off: runs freely; with tempo sync it follows the song position.");
        int x = 586;
        for (auto [k, n] : { std::pair { 1, "Mod rate" }, { 4, "Depth" }, { 5, "Phase" }, { 6, "Offset" }, { 7, "Delay" }, { 8, "Fade in" }, { 11, "Width" } }) { add (new Knob (ctx, first + k, global, n, col), k, { x, 424, 70, 66 }); x += 72; }
    }
    lfoView = std::make_unique<LfoView> (*this); addAndMakeVisible (*lfoView); lfoView->setBounds (586, 332, 222, 84);

    auto knob = [this] (int p, bool g, const char* n, juce::Colour col, int x) { auto* k = controls.add (new Knob (ctx, p, g, n, col)); addAndMakeVisible (k); k->setBounds (x, 556, 62, 64); return k; };
    const auto violet = cableColour (ModSrc::Random);
    knob (VP::rndRate, false, "Rate", violet, 586); knob (VP::rndSmooth, false, "Smooth", violet, 644);
    knob (VP::shRate, false, "Rate", violet, 714); auto* shIn = controls.add (new Menu (ctx, VP::shSource, false)); addAndMakeVisible (shIn); shIn->setBounds (772, 572, 72, 22); shIn->setTooltip ("What Sample & Hold samples");
    knob (VP::folAttack, false, "Attack", violet, 852); knob (VP::folRelease, false, "Release", violet, 906);
    knob (GP::gMacro1, true, "1", look::bone, 966); knob (GP::gMacro2, true, "2", look::bone, 1016); knob (GP::gMacro3, true, "3", look::bone, 1066); knob (GP::gMacro4, true, "4", look::bone, 1116);
    auto* clk = controls.add (new Menu (ctx, GP::gClock, true)); addAndMakeVisible (clk); clk->setBounds (1090, 334, 88, 22); clk->setTooltip ("Where the tempo comes from");
    auto* bpm = controls.add (new Knob (ctx, GP::gBpm, true, "Tempo", look::zinc)); addAndMakeVisible (bpm); bpm->setBounds (1100, 358, 68, 64); bpm->setTooltip ("Used when the clock is Internal");

    showLfo (0); loadEditor();
}
ModPage::~ModPage() = default;

void ModPage::showLfo (int i)
{
    lfoShown = i;
    for (int k = 0; k < 4; ++k)
    {
        for (auto* c : lfoControls[(size_t) k]) c->setVisible (k == i);
        tabs[k]->setColour (juce::TextButton::buttonColourId, k == i ? look::groove : look::steel);
        tabs[k]->setToggleState (k == i, juce::dontSendNotification);
    }
    lfoView->repaint();
}

int ModPage::connect (int source, int dest)
{
    auto& mods = ctx.proc.mods;
    const int target = ctx.linked || ModDst::isGlobal (dest) ? 0 : ctx.voice + 1;
    for (int i = 0; i < qe::ModPatch::kSlots; ++i)   // the same cable again: select it
        if (mods.slots[(size_t) i].source == source && mods.slots[(size_t) i].dest == dest && mods.slots[(size_t) i].targetVoice == target) { select (i); return i; }
    const int slot = mods.firstFree();
    if (slot < 0) return -1;
    qe::ModConnection c; c.on = true; c.source = source; c.dest = dest; c.amount = 0.25; c.targetVoice = target;
    mods.slots[(size_t) slot] = c;
    ctx.proc.commitModulation(); select (slot);
    return slot;
}

void ModPage::removeSelected()
{
    if (selection < 0) return;
    ctx.proc.mods.slots[(size_t) selection] = qe::ModConnection();
    selection = -1; ctx.proc.commitModulation(); loadEditor();
}

void ModPage::select (int s) { selection = s; if (s >= 0) bay->reveal (ctx.proc.mods.slots[(size_t) s].dest); loadEditor(); list->follow(); bay->repaint(); }

void ModPage::loadEditor()
{
    loading = true;
    if (selection >= 0 && ctx.proc.mods.slots[(size_t) selection].source == 0) selection = -1;
    auto* c = selection >= 0 ? &ctx.proc.mods.slots[(size_t) selection] : nullptr;
    for (auto* d : dials) d->load (c);
    for (auto* x : std::initializer_list<juce::Component*> { &fromVoice, &toVoice, &polarity, &enabled, &invert, &remove }) { x->setEnabled (c != nullptr); x->setAlpha (c ? 1.0f : 0.35f); }
    if (c)
    {
        fromVoice.setSelectedId (c->sourceVoice + 1, juce::dontSendNotification); toVoice.setSelectedId (c->targetVoice + 1, juce::dontSendNotification);
        polarity.setSelectedId ((int) c->polarity + 1, juce::dontSendNotification);
        enabled.setToggleState (c->on, juce::dontSendNotification); invert.setToggleState (c->invert, juce::dontSendNotification);
    }
    loading = false;
    repaint();
}

void ModPage::rebindVoice() { for (auto* c : controls) c->rebind(); lfoView->repaint(); bay->repaint(); }

void ModPage::refresh()
{
    if (seenVersion != ctx.proc.modVersion) { seenVersion = ctx.proc.modVersion; list->rebuild(); loadEditor(); bay->repaint(); }
    bay->refreshLights(); lfoView->repaint();
    auto val = [this] (int k) { auto* p = lfoByParam[(size_t) lfoShown][(size_t) k]->param(); return p->convertFrom0to1 (p->getValue()); };
    auto& L = lfoByParam[(size_t) lfoShown];
    L[1]->setRelevant (val (2) < 0.5f); L[3]->setRelevant (val (2) > 0.5f); L[11]->setRelevant ((int) val (0) == qe::Lfo::Pulse);
}

bool ModPage::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { removeSelected(); return true; }
    return false;
}

void ModPage::paint (juce::Graphics& g)
{
    using namespace look;
    g.fillAll (steel);
    for (int side : { 0, getWidth() - 12 }) { g.setColour (bamboo.darker (0.25f)); g.fillRect (side, 0, 12, getHeight()); g.setColour (bamboo.darker (0.55f)); for (int gx : { 2, 5, 9 }) g.drawVerticalLine (side + gx, 0, (float) getHeight()); }
    auto title = [&] (const juce::String& t, int x, int y, int w, juce::Colour c) { g.setColour (c); g.fillRect (x, y + 5, 4, 14); g.setColour (bone); g.setFont (print (14.5f, true)); g.drawText (t, x + 10, y, w, 24, juce::Justification::centredLeft); };
    title ("Connections", 22, 300, 150, amber);
    g.setFont (print (12.5f)); g.setColour (faded); g.drawText (juce::String (list->count()) + " of " + juce::String (qe::ModPatch::kSlots), 184, 300, 100, 24, juce::Justification::centredRight);
    title ("Selected connection", 296, 300, 200, amber);
    g.setFont (print (12.5f)); g.setColour (faded);
    g.drawText ("From", 296, 328, 86, 14, juce::Justification::centredLeft); g.drawText ("To", 386, 328, 86, 14, juce::Justification::centredLeft); g.drawText ("Polarity", 476, 328, 86, 14, juce::Justification::centredLeft);
    if (selection >= 0)
    {
        const auto& c = ctx.proc.mods.slots[(size_t) selection];
        g.setColour (cableColour (c.source)); g.setFont (print (12.5f, true));
        g.drawText (juce::String (qe::modSources[(size_t) c.source].name) + " > " + juce::String (ModDst::name (c.dest)), 296, 370, 206, 20, juce::Justification::centredLeft, true);
        if (c.isAudioRate()) { g.setColour (rust); g.setFont (print (12.5f)); g.drawText ("audio rate", 502, 370, 60, 20, juce::Justification::centredRight); }
    }
    else { g.drawText (list->count() == 0 ? "Drag from a source on the left to a destination." : "Click a cable, or one in the list.", 296, 370, 266, 20, juce::Justification::centredLeft); }
    g.setColour (groove); g.drawVerticalLine (574, 300, 622); g.drawHorizontalLine (500, 586, 1178);
    g.drawHorizontalLine (296, 22, 1178);
    title ("Random", 586, 510, 80, cableColour (ModSrc::Random)); title ("S&H", 714, 510, 80, cableColour (ModSrc::Random)); title ("Follower", 852, 510, 90, cableColour (ModSrc::Random)); title ("Macros", 974, 510, 90, bone);
    title ("Clock", 1090, 301, 80, zinc);
}
