#include "PluginEditor.h"
#include "Presets/StarterPatches.h"
#include "Voices/VoiceEnvelope.h"
#include "Voices/VoiceFilter.h"

using qe::VP; using qe::GP;

//==============================================================================
class Panel::VoiceButton final : public juce::Button
{
public:
    VoiceButton (int v, EditContext& c) : juce::Button ("Voice " + juce::String (v + 1)), voice (v), ctx (c) {}
    void setLevel (float l) { if (std::abs (l - level) > 0.01f) { level = l; repaint(); } }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1);
        const bool selected = ctx.voice == voice, enabled = ctx.proc.voiceParam (voice, VP::vOn)->getValue() > 0.5f;
        g.setColour (selected ? look::bone : over ? look::groove : look::recess); g.fillRect (r);
        g.setColour (selected ? look::recess : enabled ? look::bone : look::faded.withAlpha (0.5f));
        g.setFont (look::print (17, true)); g.drawText (juce::String (voice + 1), r.withTrimmedRight (16), juce::Justification::centred, false);
        const auto led = juce::Rectangle<float> (8, 8).withCentre ({ r.getRight() - 12, r.getCentreY() });
        g.setColour (juce::Colour (0xff3a2a18)); g.fillEllipse (led);
        g.setColour (look::amber.withAlpha (juce::jlimit (0.0f, 1.0f, level))); g.fillEllipse (led);
        if (hasKeyboardFocus (true)) { g.setColour (look::amber); g.drawRect (r, 1.5f); }
    }
private:
    int voice; EditContext& ctx; float level = 0;
};

// Small screens. Each shows calculated or measured data, never decoration.
class Panel::Display final : public juce::Component
{
public:
    enum Type { Envelope, Filter, Scope };
    Display (Type t, EditContext& c, int firstEnvParam, juce::Colour col) : type (t), ctx (c), env (firstEnvParam), colour (col) { setInterceptsMouseClicks (false, false); }

    // Recalculates only when an input has changed.
    void refresh()
    {
        if (type == Scope) { readScope(); repaint(); return; }
        std::vector<float> key { (float) ctx.voice };
        if (type == Envelope) for (int i = 0; i < qe::kEnvParamCount; ++i) key.push_back (value (env + i));
        else for (int i : { VP::fType, VP::fCut, VP::fRes, VP::fSlope, VP::fMorph, VP::fSat }) key.push_back (value (i));
        if (key == last) return;
        last = key;
        if (type == Envelope) calcEnvelope(); else calcFilter();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (look::recess); g.fillRect (r);
        g.setColour (look::groove.withAlpha (0.6f));
        if (type == Filter)
        {
            for (float f : { 100.0f, 1000.0f, 10000.0f }) { const float x = r.getWidth() * std::log10 (f / 20.0f) / 3.0f; g.drawVerticalLine ((int) x, 0, r.getHeight()); }
            g.setFont (look::print (11)); g.setColour (look::faded);
            for (auto [f, t] : { std::pair { 100.0f, "100" }, { 1000.0f, "1k" }, { 10000.0f, "10k" } }) g.drawText (t, (int) (r.getWidth() * std::log10 (f / 20.0f) / 3.0f) + 3, getHeight() - 13, 30, 12, juce::Justification::left);
        }
        else if (type == Scope) g.drawHorizontalLine (getHeight() / 2, 0, r.getWidth());
        if (points.size() > 1)
        {
            juce::Path p;
            for (size_t i = 0; i < points.size(); ++i)
            {
                const float x = r.getWidth() * (float) i / (float) (points.size() - 1), y = 3 + (r.getHeight() - 6) * (1 - juce::jlimit (0.0f, 1.0f, points[i]));
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour (colour); g.strokePath (p, juce::PathStrokeType (1.6f));
        }
        g.setColour (look::groove); g.drawRect (getLocalBounds(), 1);
    }

private:
    float value (int i) const { auto* p = ctx.proc.voiceParam (ctx.voice, i); return p->convertFrom0to1 (p->getValue()); }

    void calcEnvelope()   // runs the real generator at a reduced rate
    {
        auto v = [this] (int i) { return (double) value (env + i); };
        qe::VoiceEnvelope::Settings s { v (0), v (1), v (2), v (3), v (4), 0, v (6) > 0.5, false, false, v (9) > 0.5, v (10) > 0.5 };
        const double hold = s.a + s.d * 1.1 + 0.15 * (s.a + s.d), total = hold + s.r * 0.9;
        const int n = 300;
        const int over = 8;
        qe::VoiceEnvelope e; e.setSampleRate (n * over / total); e.set (s); e.noteOn (1, false);
        points.assign ((size_t) n, 0);
        for (int i = 0; i < n; ++i)
        {
            if (i == (int) (n * hold / total)) e.noteOff();
            for (int k = 0; k < over; ++k) e.process();
            const double y = env == VP::aeAttack ? e.gain() : e.modulation();
            points[(size_t) i] = (float) (s.invert && env != VP::aeAttack ? 1.0 + y : y);
        }
    }

    void calcFilter()   // impulse response of the real filter, then its spectrum
    {
        const double fs = 96000; const int n = 4096;
        qe::VoiceFilter f; f.setType ((int) value (VP::fType), (int) value (VP::fSlope)); f.prepare (fs);
        if (fft.getSize() != n) fft.setSize (n);
        std::vector<std::complex<double>> x ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            f.setCoefficients (value (VP::fCut), value (VP::fCut), value (VP::fRes), 0, value (VP::fSat), value (VP::fMorph), fs);
            double l = i == 0 ? 0.01 : 0.0, r = l; f.process (l, r);
            x[(size_t) i] = l * 100.0 * (i > n * 3 / 4 ? 0.5 + 0.5 * std::cos (qe::kPi * (i - n * 0.75) / (n * 0.25)) : 1.0);
        }
        fft.forward (x.data());
        points.assign (260, 0);
        for (size_t i = 0; i < points.size(); ++i)
        {
            const double hz = 20 * std::pow (1000.0, (double) i / (double) (points.size() - 1)), b = hz / fs * n;
            const size_t k = (size_t) b; const double m = qe::lerp (std::abs (x[k]), std::abs (x[k + 1]), b - (double) k);
            points[i] = (float) ((20 * std::log10 (m + 1e-6) + 48) / 78);   // -48 to +30 dB
        }
    }

    void readScope()
    {
        constexpr int size = QexProcessor::scopeSize, n = 900;
        const int end = ctx.proc.scopePos.load (std::memory_order_acquire);
        auto at = [&] (int i) { return ctx.proc.scope[(size_t) ((end + i + size) % size)].load (std::memory_order_relaxed); };
        int start = 0;   // rising zero crossing keeps the picture steady
        for (int i = 0; i < size - n - 1; ++i) if (at (i) <= 0 && at (i + 1) > 0) { start = i; break; }
        points.resize ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i) points[(size_t) i] = 0.5f + 0.5f * at (start + i * 2);
    }

    Type type; EditContext& ctx; int env; juce::Colour colour;
    std::vector<float> points, last;
    qe::Fft fft;
};

//==============================================================================
template <typename C> C* Panel::place (C* c, int p, bool global, juce::Rectangle<int> r)
{
    controls.add (c); addAndMakeVisible (c); c->setBounds (r);
    if (! global) voiceControls[(size_t) p] = c;
    return c;
}
Knob* Panel::knob (int p, const char* label, juce::Colour col, int x, int y, int w, int h, bool global) { return place (new Knob (ctx, p, global, label, col), p, global, { x, y, w, h }); }
Menu* Panel::menu (int p, int x, int y, int w, bool global) { return place (new Menu (ctx, p, global), p, global, { x, y, w, 22 }); }
Switch* Panel::toggle (int p, const char* label, int x, int y, int w, bool global) { return place (new Switch (ctx, p, global, label), p, global, { x, y, w, 20 }); }

Panel::Panel (QexProcessor& p) : proc (p), ctx { p }, keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&theme);
    using namespace look;
    struct K { int p; const char* n; };
    auto row = [this] (std::initializer_list<K> ks, juce::Colour c, int x, int y, int w = 57) { for (auto& k : ks) { knob (k.p, k.n, c, x, y, w); x += w; } };

    // Top line
    for (auto& s : qe::starterPatches()) patches.addItem (s.name, patches.getNumItems() + 1);
    patches.setTitle ("Patch"); patches.onChange = [this] { if (patches.getSelectedItemIndex() >= 0) { proc.loadStarterPatch (patches.getSelectedItemIndex()); shownPatch = proc.patchName; } };
    addAndMakeVisible (patches); patches.setBounds (300, 14, 190, 24);
    openFile.setBounds (496, 14, 52, 24); saveFile.setBounds (552, 14, 52, 24);
    openFile.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Open patch", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.qexpatch");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
        { if (c.getResult().existsAsFile() && ! proc.loadPatchFile (c.getResult())) { message = "This is not a patch file."; messageTicks = 120; repaint(); } });
    };
    saveFile.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Save patch", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (proc.patchName + ".qexpatch"), "*.qexpatch");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& c)
        { const auto f = c.getResult(); if (f != juce::File() && ! proc.savePatchFile (f.withFileExtension ("qexpatch"))) { message = "The patch could not be saved there."; messageTicks = 120; repaint(); } });
    };
    addAndMakeVisible (openFile); addAndMakeVisible (saveFile);
    menu (GP::gMode, 700, 15, 86, true); knob (GP::gPoly, "Voices", zinc, 790, 0, 54, 52, true);
    menu (GP::gSteal, 850, 15, 100, true)->setTooltip ("Which voice gives way when all are busy");
    menu (GP::gPriority, 954, 15, 62, true)->setTooltip ("Which held key sounds in Mono and Unison");
    menu (GP::gQuality, 1020, 15, 86, true)->setTooltip ("Oversampling: Eco 1x, Normal 2x, High 4x, Ultra 8x");
    knob (GP::gVolume, "Volume", amber, 1116, 0, 62, 52, true);

    toggle (GP::gPlay, "Play", 616, 8, 78, true)->setTooltip ("Runs the sequencers without the host");
    toggle (GP::gFollow, "Host", 616, 29, 78, true)->setTooltip ("Sequencers run while the host plays");

    // Voice line
    for (int v = 0; v < qe::kNumVoices; ++v)
    {
        auto* b = voiceButtons.add (new VoiceButton (v, ctx));
        b->setBounds (22 + v * 58, 60, 54, 40); b->onClick = [this, v] { selectVoice (v); };
        addAndMakeVisible (b);
    }
    link.setToggleState (true, juce::dontSendNotification); link.onClick = [this] { ctx.linked = link.getToggleState(); };
    link.setTooltip ("On: every change goes to all eight voices. Off: only the selected voice changes.");
    link.setBounds (496, 60, 130, 20); addAndMakeVisible (link);
    copyAll.setBounds (500, 81, 100, 20); copyAll.onClick = [this] { proc.copyVoiceToAll (ctx.voice); }; addAndMakeVisible (copyAll);
    toggle (VP::vOn, "Voice on", 624, 70, 86);
    knob (VP::vLevel, "Level", zinc, 712, 55, 52, 51); knob (VP::vPan, "Pan", zinc, 764, 55, 52, 51); knob (VP::vTune, "Tune", zinc, 816, 55, 52, 51);
    knob (VP::glide, "Glide", zinc, 868, 55, 52, 51); menu (VP::glideMode, 924, 68, 82)->setTooltip ("When glide acts: never, on every note, or only on overlapping notes");

    // Oscillator A
    int x = 22, y = 112;
    sections.push_back ({ { x, y, 402, 196 }, "Oscillator A", amber });
    menu (VP::aWave, x + 110, y + 3, 104); menu (VP::aTable, x + 218, y + 3, 72);
    loadTable.setBounds (x + 293, y + 3, 50, 22); addAndMakeVisible (loadTable);
    loadTable.setTooltip ("Opens the wavetable editor: draw, import and export the User table");
    loadTable.onClick = [this] { showPage (6); };
    toggle (VP::aTrack, "Key", x + 346, y + 4, 56)->setTooltip ("On: follows the keyboard. Off: fixed frequency.");
    row ({ { VP::aLevel, "Level" }, { VP::aOct, "Octave" }, { VP::aSemi, "Semi" }, { VP::aFine, "Fine" }, { VP::aDetune, "Detune" }, { VP::aFreq, "Freq" }, { VP::aPan, "Pan" } }, amber, x, y + 38);
    row ({ { VP::aMorph, "Morph" }, { VP::aHarm, "Harmonics" }, { VP::aWtPos, "Table pos" }, { VP::aPW, "Width" }, { VP::aPhase, "Phase" }, { VP::aRand, "Rnd phase" } }, amber, x, y + 116);

    // Oscillator B
    x = 432;
    sections.push_back ({ { x, y, 402, 196 }, "Oscillator B", rust });
    menu (VP::bWave, x + 110, y + 3, 96); menu (VP::bMode, x + 210, y + 3, 104)->setTooltip ("How B acts on oscillator A");
    toggle (VP::bTrack, "Key", x + 346, y + 4, 56)->setTooltip ("On: follows the keyboard. Off: fixed frequency.");
    row ({ { VP::bAmount, "Amount" }, { VP::bDepth, "Depth" }, { VP::bRate, "Mod rate" }, { VP::bRatio, "Ratio" }, { VP::bFRatio, "Freq ratio" }, { VP::bFeed, "Feedback" }, { VP::bSync, "Sync" } }, rust, x, y + 38);
    row ({ { VP::bLevel, "Level" }, { VP::bOct, "Octave" }, { VP::bSemi, "Semi" }, { VP::bFine, "Fine" }, { VP::bFreq, "Freq" }, { VP::bPhase, "Phase" }, { VP::bPan, "Pan" } }, rust, x, y + 116);
    find (VP::bDepth)->setTooltip ("How far a built-in slow wave moves Amount. Mod rate sets its speed.");
    find (VP::bSync)->setTooltip ("How strongly each cycle of B restarts A");

    // Oscillator C. The lower row changes with the type.
    x = 842;
    sections.push_back ({ { x, y, 336, 196 }, "Oscillator C", verdigris });
    menu (VP::cType, x + 110, y + 3, 104); menu (VP::cNoise, x + 218, y + 3, 64); menu (VP::gSource, x + 218, y + 3, 64);
    toggle (VP::cTrack, "Key", x + 285, y + 4, 52)->setTooltip ("On: follows the keyboard. Off: fixed frequency.");
    row ({ { VP::cLevel, "Level" }, { VP::cOct, "Octave" }, { VP::cSemi, "Semi" }, { VP::cFine, "Fine" }, { VP::cFreq, "Freq" }, { VP::cPan, "Pan" } }, verdigris, x, y + 38, 56);
    row ({ { VP::rDecay, "Decay" }, { VP::rDamp, "Damping" }, { VP::rExcite, "Excite" }, { VP::rReso, "Resonance" }, { VP::rMat, "Material" }, { VP::rInharm, "Inharm" } }, verdigris, x, y + 116, 56);
    row ({ { VP::gSize, "Size" }, { VP::gDens, "Density" }, { VP::gPos, "Position" }, { VP::gPitch, "Pitch" }, { VP::gRand, "Random" }, { VP::gSpread, "Spread" } }, verdigris, x, y + 116, 46);
    menu (VP::gEnv, x + 276, y + 134, 60);
    row ({ { VP::sTilt, "Tilt" }, { VP::sBlur, "Blur" }, { VP::sPeak, "Peak" }, { VP::sStretch, "Stretch" } }, verdigris, x, y + 116, 56);
    row ({ { VP::fAmount, "Feedback" }, { VP::fTone, "Tone" } }, verdigris, x, y + 116, 56);
    row ({ { VP::dPart, "Partials" }, { VP::dTilt, "Tilt" }, { VP::dOdd, "Odd/even" } }, verdigris, x, y + 116, 56);

    // Routing
    x = 22; y = 318;
    sections.push_back ({ { x, y, 286, 190 }, "Routing", zinc });
    menu (VP::route, x + 130, y + 3, 156)->setTooltip ("Serial and Hybrid: each oscillator's level sets how hard it drives the next");
    row ({ { VP::lAB, "A > B" }, { VP::lBC, "B > C" }, { VP::lCA, "C > A" }, { VP::lAC, "A > C" } }, zinc, x, y + 34, 71);
    auto* scope = displays.add (new Display (Display::Scope, ctx, 0, amber)); scope->setBounds (x, y + 108, 286, 80); addAndMakeVisible (scope);

    // Filter
    x = 316;
    sections.push_back ({ { x, y, 518, 190 }, "Filter", bone });
    menu (VP::fType, x + 110, y + 3, 122); menu (VP::fSlope, x + 236, y + 3, 70);
    row ({ { VP::fCut, "Cutoff" }, { VP::fRes, "Resonance" }, { VP::fDrive, "Drive" }, { VP::fSat, "Saturation" }, { VP::fEnv, "Env" }, { VP::fKey, "Key track" }, { VP::fStereo, "Stereo" }, { VP::fMorph, "Character" } }, bone, x, y + 34, 64);
    auto* fd = displays.add (new Display (Display::Filter, ctx, 0, bone)); fd->setBounds (x, y + 108, 518, 80); addAndMakeVisible (fd);

    // Performance
    x = 842;
    sections.push_back ({ { x, y, 336, 190 }, "Performance", zinc });
    toggle (GP::gMpe, "MPE", x + 276, y + 4, 60, true);
    x -= 2;
    for (auto& k : std::initializer_list<K> { { GP::gUniDet, "Uni detune" }, { GP::gUniSpread, "Uni spread" }, { GP::gBend, "Bend" }, { GP::gMpeBend, "MPE bend" } }) { knob (k.p, k.n, zinc, x, y + 38, 84, 64, true); x += 84; }
    x = 840;
    for (auto& k : std::initializer_list<K> { { GP::gWheelB, "Wheel > B" }, { GP::gPressCut, "Press > cut" }, { GP::gSlideWt, "Slide > table" }, { GP::gTune, "Tuning A4" } }) { knob (k.p, k.n, zinc, x, y + 116, 84, 64, true); x += 84; }

    // Envelopes
    y = 518;
    const struct { int first; const char* n; juce::Colour c; } envs[] = { { VP::aeAttack, "Amp envelope", amber }, { VP::feAttack, "Filter envelope", bone }, { VP::meAttack, "Mod envelope", verdigris } };
    for (int e = 0; e < 3; ++e)
    {
        x = 22 + e * 389; const int f = envs[e].first; const auto c = envs[e].c;
        sections.push_back ({ { x, y, 378, 212 }, envs[e].n, c });
        menu (f + 6, x + 318, y + 3, 60)->setTooltip ("ADR has no sustain: the sound decays while the key is held");
        if (e == 2) menu (VP::meDest, x + 160, y + 3, 154)->setTooltip ("What this envelope controls");
        auto* d = displays.add (new Display (Display::Envelope, ctx, f, c)); d->setBounds (x, y + 32, 378, 72); addAndMakeVisible (d);
        row ({ { f, "Attack" }, { f + 1, "Decay" }, { f + 2, "Sustain" }, { f + 3, "Release" }, { f + 4, "Amount" }, { f + 5, "Velocity" } }, c, x, y + 110, 63);
        toggle (f + 7, "Retrigger", x, y + 184, 96); toggle (f + 8, "Legato", x + 100, y + 184, 84); toggle (f + 9, "Loop", x + 196, y + 184, 80); toggle (f + 10, "Invert", x + 288, y + 184, 80);
    }

    keyboard.setAvailableRange (24, 108); keyboard.setKeyWidth (1156.0f / 50.0f); keyboard.setOctaveForMiddleC (4); keyboard.setScrollButtonsVisible (false);
    keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, bone);
    keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff161718));
    keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, faded);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, amber);
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, amber.withAlpha (0.3f));
    keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (keyboard); keyboard.setBounds (22, 742, 1156, 100);

    // Everything between the voice line and the keyboard belongs to the Sound page.
    for (auto* c : getChildren()) if (c->getY() >= 108 && c->getBottom() <= 742) soundPage.add (c);
    modPage = std::make_unique<ModPage> (ctx); addChildComponent (*modPage); modPage->setBounds (0, 110, kWidth, 630);
    seqPage = std::make_unique<SeqPage> (ctx, [this] (int v) { selectVoice (v); }); addChildComponent (*seqPage); seqPage->setBounds (0, 110, kWidth, 630);
    fxPage = std::make_unique<FxPage> (ctx); addChildComponent (*fxPage); fxPage->setBounds (0, 110, kWidth, 630);
    voicePg = std::make_unique<VoicePage> (ctx, [this] (int v) { selectVoice (v); }); addChildComponent (*voicePg); voicePg->setBounds (0, 110, kWidth, 630);
    performPg = std::make_unique<PerformPage> (ctx); addChildComponent (*performPg); performPg->setBounds (0, 110, kWidth, 630);
    wavePg = std::make_unique<WavePage> (ctx); addChildComponent (*wavePg); wavePg->setBounds (0, 110, kWidth, 630);
    const char* names[] = { "Sound", "Mod", "Seq", "Effects", "Voice", "Perform" };
    for (int i = 0; i < 6; ++i) { auto& b = pageButtons[i]; b.setButtonText (names[i]); b.onClick = [this, i] { showPage (i); }; addAndMakeVisible (b); }
    for (int i = 0; i < 6; ++i) pageButtons[i].setBounds (1016 + (i % 3) * 54, 58 + (i / 3) * 24, 52, 22);

    setSize (kWidth, kHeight);
    showPage (0);
    timerCallback();
    startTimerHz (30);
}

Panel::~Panel() { stopTimer(); setLookAndFeel (nullptr); }

double Panel::value (int i) const { auto* p = proc.voiceParam (ctx.voice, i); return p->convertFrom0to1 (p->getValue()); }

void Panel::selectVoice (int v)
{
    ctx.voice = v;
    proc.setViewedVoice (v);
    modPage->rebindVoice(); seqPage->rebindVoice(); fxPage->rebindVoice(); voicePg->rebindVoice(); performPg->rebindVoice(); wavePg->rebindVoice();
    for (auto* c : controls) c->rebind();
    for (auto* b : voiceButtons) b->repaint();
    timerCallback();
}

void Panel::showPage (int p)
{
    page = p;
    for (auto* c : soundPage) c->setVisible (p == 0);
    modPage->setVisible (p == 1); seqPage->setVisible (p == 2); fxPage->setVisible (p == 3); voicePg->setVisible (p == 4); performPg->setVisible (p == 5); wavePg->setVisible (p == 6);
    for (int i = 0; i < 6; ++i) pageButtons[i].setColour (juce::TextButton::buttonColourId, i == p ? look::groove.brighter (0.15f) : look::steel);
    refreshPage();
}

void Panel::refreshPage()
{
    switch (page) { case 0: updateRelevance(); break; case 1: modPage->refresh(); break; case 2: seqPage->refresh(); break; case 3: fxPage->refresh(); break; case 4: voicePg->refresh(); break; case 5: performPg->refresh(); break; default: wavePg->refresh(); break; }
}

void Panel::updateLiveValues()
{
    const auto& live = proc.live();
    std::array<bool, qe::VP::count> v {}; std::array<bool, qe::GP::count> g {};
    for (auto& c : proc.mods.slots)
    {
        if (! c.active()) continue;
        if (qe::ModDst::isGlobal (c.dest)) g[(size_t) (c.dest - qe::ModDst::Global)] = true;
        else if (qe::ModDst::isVoice (c.dest) && ! c.isAudioRate() && (c.targetVoice == 0 || c.targetVoice == ctx.voice + 1)) v[(size_t) c.dest] = true;
    }
    for (const auto* set : { static_cast<const juce::OwnedArray<ParamControl>*> (&controls), &modPage->getControls(), &seqPage->getControls(), &fxPage->getControls(), &voicePg->getControls(), &performPg->getControls(), &wavePg->getControls() }) for (auto* c : *set)
        if (auto* k = dynamic_cast<Knob*> (c))
        {
            const int d = k->destination(); const bool global = qe::ModDst::isGlobal (d); const size_t i = (size_t) (global ? d - qe::ModDst::Global : d);
            const bool on = global ? g[i] : v[i] && k->voiceIndex() == ctx.voice;
            k->setLive (on ? k->param()->convertTo0to1 (global ? live.globalView ((int) i) : live.paramView ((int) i)) : -1.0f);
        }
}

void Panel::updateRelevance()
{
    using C = qe::OscillatorC; using A = qe::OscillatorA; using F = qe::VoiceFilter;
    const int wave = (int) value (VP::aWave), type = (int) value (VP::cType), filter = (int) value (VP::fType), mode = (int) value (VP::bMode), route = (int) value (VP::route);
    const bool usesTable = wave == A::WTable || (int) value (VP::bWave) == 4;
    find (VP::aTable)->setRelevant (usesTable); find (VP::aWtPos)->setRelevant (usesTable);
    find (VP::aPW)->setRelevant (wave == A::Pulse || wave == A::Wavefold || (value (VP::aMorph) > 0 && wave == A::Square));
    find (VP::aMorph)->setRelevant (wave != A::WTable);
    for (int i : { VP::aOct, VP::aSemi }) find (i)->setRelevant (true);
    find (VP::aFreq)->setRelevant (value (VP::aTrack) < 0.5); find (VP::bFreq)->setRelevant (value (VP::bTrack) < 0.5); find (VP::cFreq)->setRelevant (value (VP::cTrack) < 0.5);
    find (VP::bSync)->setRelevant (mode != qe::OscillatorB::Sync);   // that mode always syncs fully
    find (VP::bRate)->setRelevant (value (VP::bDepth) > 0);
    find (VP::fSlope)->setRelevant (filter == F::HighPass || filter == F::BandPass || filter == F::Notch);
    find (VP::fMorph)->setRelevant (filter == F::Comb || filter == F::Formant || filter == F::StateVar);
    find (VP::aLevel)->setRelevant (true);
    find (VP::aPan)->setRelevant (route == 0 || route == 3); find (VP::bPan)->setRelevant (route != 1);
    for (int e : { VP::aeAttack, VP::feAttack, VP::meAttack }) find (e + 2)->setRelevant (value (e + 6) < 0.5);

    auto only = [this] (std::initializer_list<int> ps, bool on) { for (int p : ps) find (p)->setVisible (on); };
    only ({ VP::cNoise }, type == C::Noise);
    only ({ VP::gSource, VP::gSize, VP::gDens, VP::gPos, VP::gPitch, VP::gRand, VP::gSpread, VP::gEnv }, type == C::Granular);
    only ({ VP::rDecay, VP::rDamp, VP::rExcite, VP::rReso, VP::rMat, VP::rInharm }, type == C::Resonator);
    only ({ VP::sTilt, VP::sBlur, VP::sPeak, VP::sStretch }, type == C::Spectral);
    only ({ VP::fAmount, VP::fTone }, type == C::Feedback);
    only ({ VP::dPart, VP::dTilt, VP::dOdd }, type == C::Additive);
}

void Panel::timerCallback()
{
    for (int v = 0; v < voiceButtons.size(); ++v) voiceButtons[v]->setLevel ((float) proc.voiceMeter (v));
    if (page == 0) for (auto* d : displays) d->refresh();
    refreshPage();
    updateLiveValues();
    // MIDI Learn is shown on every control, so a change redraws the panel.
    const auto midiNow = std::make_tuple (proc.learnMode, proc.isWaitingForController(), proc.numControllers()); if (midiNow != shownMidi) { shownMidi = midiNow; repaint(); }
    if (shownPatch != proc.patchName) { shownPatch = proc.patchName; patches.setText (shownPatch, juce::dontSendNotification); }
    if (messageTicks > 0 && --messageTicks == 0) repaint();
}

void Panel::paint (juce::Graphics& g)
{
    using namespace look;
    g.fillAll (steel);
    // Bamboo cheeks with a few grain lines
    for (int side : { 0, kWidth - 12 })
    {
        g.setColour (bamboo.darker (0.25f)); g.fillRect (side, 0, 12, kHeight);
        g.setColour (bamboo.darker (0.55f)); for (int gx : { 2, 5, 9 }) g.drawVerticalLine (side + gx, 0, (float) kHeight);
        for (int ky : { 210, 520, 780 }) { g.setColour (bamboo.darker (0.7f)); g.fillRect (side, ky, 12, 2); }
    }
    g.setColour (bone); g.setFont (print (20, true)); g.drawText (JucePlugin_Name, 22, 12, 270, 28, juce::Justification::centredLeft);
    if (messageTicks > 0) { g.setFont (print (12)); g.setColour (amber); g.drawText (message, 300, 37, 304, 14, juce::Justification::centredLeft, true); }
    g.setFont (print (12)); g.setColour (faded);
    for (auto [t, cx, w] : { std::tuple { "Play mode", 700, 86 }, { "Stealing", 850, 100 }, { "Priority", 954, 62 }, { "Quality", 1020, 86 }, { "Glide mode", 924, 82 } }) g.drawText (t, cx, juce::String (t) == "Glide mode" ? 91 : 37, w, 14, juce::Justification::centred);
    g.setColour (groove); g.drawHorizontalLine (53, 22, (float) kWidth - 22);
    if (page == 0) for (auto& s : sections)
    {
        // Engraved rule with the section name printed on it
        const auto r = s.area;
        g.setColour (groove); g.drawHorizontalLine (r.getY() - 4, (float) r.getX(), (float) r.getRight());
        g.setColour (s.colour); g.fillRect (r.getX(), r.getY() + 7, 4, 14);
        g.setColour (bone); g.setFont (print (14.5f, true)); g.drawText (s.title, r.getX() + 10, r.getY() + 3, 150, 22, juce::Justification::centredLeft);
    }
}

void Panel::resized() {}

void Panel::mouseDown (const juce::MouseEvent& e)
{
    if (! juce::Rectangle<int> (12, 4, 280, 46).contains (e.getPosition())) return;
    juce::PopupMenu m; m.addSectionHeader ("Size"); for (int p : { 75, 90, 100, 125, 150 }) m.addItem (p, juce::String (p) + "%", true, juce::roundToInt (proc.interfaceScale * 100) == p);
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer<Panel> (this)] (int p) { if (safe != nullptr && p > 0) if (auto* ed = safe->findParentComponentOfClass<QexEditor>()) ed->setSize (kWidth * p / 100, kHeight * p / 100); });
}

//==============================================================================
QexEditor::QexEditor (QexProcessor& p) : AudioProcessorEditor (p), panel (p)
{
    addAndMakeVisible (panel);
    setResizable (true, true);
    setResizeLimits (Panel::kWidth * 3 / 4, Panel::kHeight * 3 / 4, Panel::kWidth * 3 / 2, Panel::kHeight * 3 / 2);
    getConstrainer()->setFixedAspectRatio ((double) Panel::kWidth / Panel::kHeight);
    opened = true;
    const double scale = p.interfaceScale; setSize (juce::roundToInt (Panel::kWidth * scale), juce::roundToInt (Panel::kHeight * scale));
}

void QexEditor::resized()
{
    if (opened) panel.rememberScale ((double) getWidth() / Panel::kWidth);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) Panel::kWidth)); }
