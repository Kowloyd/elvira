#include "PerformPage.h"

using qe::VP; using qe::GP;

PerformPage::PerformPage (EditContext& p) : PageBase (p.proc), panel (p), ctx { p.proc, p.voice, false }
{
    using namespace look; auto& c = ctx;
    // Voices
    for (int v = 0; v < 8; ++v)
    {
        auto& own = *(each[(size_t) v] = std::make_unique<EditContext> (EditContext { proc, v, false })); const int x = 22 + v * 88;
        levels[(size_t) v] = put (new Fader (own, VP::vLevel, false, true, amber), VP::vLevel, false, { x, 42, 28, 114 }); levels[(size_t) v]->setTooltip ("Level of voice " + juce::String (v + 1));
        toggle (own, VP::vOn, false, "On", x + 27, 38, 58); toggle (own, VP::sqOn, false, "Seq", x + 27, 59, 58)->setTooltip ("This voice's sequencer"); toggle (own, VP::drOn, false, "Drone", x + 27, 80, 61)->setTooltip ("Drone on this voice"); knob (own, VP::vPan, false, "Pan", zinc, x + 32, 99, 46);
    }
    // Morph
    const int m = 748; toggle (c, GP::mphOn, true, "On", m + 90, 8, 50)->setTooltip ("The sound comes from A and B. Store both first."); morph = put (new Fader (c, GP::mph, true, false, verdigris), GP::mph, true, { m, 66, 430, 44 }); morph->setTooltip ("Hold Shift for fine movement. The bright mark shows the position after modulation.");
    storeA.setBounds (m, 118, 54, 24); recallA.setBounds (m + 58, 118, 58, 24); recallB.setBounds (m + 314, 118, 58, 24); storeB.setBounds (m + 376, 118, 54, 24);
    for (auto* b : { &storeA, &storeB }) { b->setTooltip ("Stores the present sound here"); b->onClick = [this, side = b == &storeB ? 1 : 0] { proc.storeMorph (side); }; } for (auto* b : { &recallA, &recallB }) { b->setTooltip ("Loads this sound for editing and switches Morph off"); b->onClick = [this, side = b == &recallB ? 1 : 0] { proc.recallMorph (side); }; }
    // Randomize
    style.addItemList ({ "Musical", "Adventurous" }, 1); style.setSelectedId (1, juce::dontSendNotification); style.setTitle ("Randomize style"); style.setTooltip ("Musical stays closer to familiar sounds. Adventurous also uses feedback, voice-to-voice wiring and separate voices."); style.setBounds (130, 170, 108, 22);
    amount.addItemList ({ "All new", "Half way", "Variation", "Nudge" }, 1); amount.setSelectedId (1, juce::dontSendNotification); amount.setTitle ("Randomize amount"); amount.setTooltip ("How far to move from the present sound"); amount.setBounds (244, 170, 96, 22);
    all.setBounds (350, 169, 96, 24); one.setBounds (450, 169, 86, 24); undo.setBounds (540, 169, 60, 24); undo.setTooltip ("Goes back, and forward again");
    all.onClick = [this] { randomize ((1u << qe::SoundPart::count) - 1, -1); }; one.onClick = [this] { randomize ((1u << qe::SoundPart::count) - 1, ctx.voice); }; undo.onClick = [this] { proc.undoRandomize(); };
    for (int i = 0; i < qe::SoundPart::count; ++i)
    {
        const int x = 22 + (i % 5) * 142, y = 206 + (i / 5) * 30; auto* b = parts.add (new juce::TextButton (qe::soundPartNames[i])); b->setBounds (x, y, 88, 23); b->setTooltip ("Randomizes only this part"); b->onClick = [this, i] { randomize (1u << i, -1); };
        auto* l = locks.add (new juce::ToggleButton ("Lock")); l->setBounds (x + 88, y + 2, 54, 20); l->setTitle (juce::String ("Lock ") + qe::soundPartNames[i]); l->onClick = [this, l, i] { if (l->getToggleState()) proc.lockedParts |= 1u << i; else proc.lockedParts &= ~(1u << i); }; addAndMakeVisible (b); addAndMakeVisible (l);
    }
    for (auto* b : std::initializer_list<juce::Component*> { &storeA, &storeB, &recallA, &recallB, &all, &one, &undo, &style, &amount }) addAndMakeVisible (b);
    // Macros and analog chain
    for (int i = 0; i < 4; ++i) { static const char* n[] = { "Macro 1", "Macro 2", "Macro 3", "Macro 4" }; knob (c, GP::gMacro1 + i, true, n[i], verdigris, m + 72 * i, 194, 70); }
    toggle (c, GP::tbOn, true, "Tube", m + 296, 176, 66); knob (c, GP::tbDrive, true, "Drive", rust, m + 296, 194, 64); toggle (c, GP::dsOn, true, "Dist", m + 366, 176, 66); knob (c, GP::dsDrive, true, "Drive", rust, m + 366, 194, 64);
    toggle (c, GP::mfOn, true, "Filter", m, 265, 66); menu (c, GP::mfMode, true, m, 288, 86); knob (c, GP::mfCut, true, "Cutoff", bone, m + 90, 256, 64); knob (c, GP::mfRes, true, "Reson.", bone, m + 154, 256, 64);
    toggle (c, GP::fbOn, true, "Feedback", m + 228, 265, 90); toggle (c, GP::drFreeze, true, "Freeze", 932, 394, 66)->setTooltip ("Holds the movement of all drones"); knob (c, GP::fbDamp, true, "Damping", zinc, m + 318, 256, 56); knob (c, GP::fbProtect, true, "Protect", zinc, m + 374, 256, 56);
    // Arpeggiator, chord, drones
    int y = 332; toggle (c, GP::arOn, true, "On", 140, y + 2, 50); menu (c, GP::arMode, true, 22, y + 32, 100); menu (c, GP::arDiv, true, 128, y + 32, 72); toggle (c, GP::arHold, true, "Hold", 22, y + 62, 62); toggle (c, GP::arLatch, true, "Latch", 86, y + 62, 66); toggle (c, GP::arSync, true, "Sync", 22, y + 86, 62);
    int x = 208; for (auto [q, n] : { std::pair { GP::arOct, "Octaves" }, { GP::arRate, "Rate" }, { GP::arGate, "Gate" }, { GP::arSwing, "Swing" } }) { knob (c, q, true, n, verdigris, x, y + 36, 58); x += 58; }
    x = 462; toggle (c, GP::chOn, true, "On", x + 80, y + 2, 50); menu (c, GP::chType, true, x, y + 32, 124); x = 592; for (auto [q, n] : { std::pair { GP::chInv, "Inversion" }, { GP::chSpread, "Spread" }, { GP::chStrum, "Strum" } }) { knob (c, q, true, n, verdigris, x, y + 36, 62); x += 62; }
    x = 800; menu (c, GP::drChord, true, x + 90, y + 1, 112); toggle (c, GP::drKeys, true, "Root from keys", x + 210, y + 2, 130); knob (c, GP::drRoot, true, "Root", amber, x, y + 36, 64); knob (c, GP::drEvolve, true, "Evolution", amber, x + 66, y + 36, 64); knob (c, GP::gnDensity, true, "Gen density", rust, x + 196, y + 36, 74); knob (c, GP::gnMutate, true, "Gen mutation", rust, x + 272, y + 36, 78);
    dynamic_cast<Knob*> (global (GP::drRoot))->format = [this] (float v) { return juce::MidiMessage::getMidiNoteName (juce::roundToInt (proc.globalParam (GP::drRoot)->convertFrom0to1 (v)), true, true, 4); };
    // Master effects
    for (int k = 0; k < qe::MFx::count; ++k) { const int b = GP::xHallOn + k * qe::kMasterFxParamCount, ex = 22 + k * 96; toggle (c, b, true, qe::masterFx[k].name, ex, 492, 96); knob (c, b + 6, true, "Mix", k <= qe::MFx::Dark ? verdigris : qe::MasterRack::isDelay (k) ? amber : juce::Colour (0xffc58ac2), ex + 8, 520, 70); }
    learn.setBounds (748, 458, 104, 20); learn.setTooltip ("While on: touch any control on any page, then move a knob or fader on your controller"); learn.onClick = [this] { if (learn.getToggleState()) proc.learnMode = true; else proc.cancelMidiLearn(); }; addAndMakeVisible (learn);
    forget.setBounds (1098, 456, 80, 24); forget.setTooltip ("Removes every learned controller"); forget.onClick = [this] { proc.forgetAllControllers(); }; addAndMakeVisible (forget);
    refresh();
}
PerformPage::~PerformPage() = default;

void PerformPage::randomize (unsigned what, int v)
{
    qe::RandomRequest q; q.parts = what; q.voice = v; q.style = style.getSelectedId() == 2 ? qe::RandomRequest::Creative : qe::RandomRequest::Global;
    static constexpr double amounts[] = { 1, 0.5, 0.25, 0.1 }; q.amount = amounts[juce::jlimit (0, 3, amount.getSelectedItemIndex())]; q.seed = (uint64_t) juce::Random::getSystemRandom().nextInt64(); proc.randomize (q);
}

void PerformPage::rebindVoice() { ctx.voice = panel.voice; one.setButtonText ("Voice " + juce::String (ctx.voice + 1)); }

void PerformPage::refresh()
{
    learn.setToggleState (proc.learnMode, juce::dontSendNotification); forget.setEnabled (proc.numControllers() > 0);
    const bool busy = proc.isRandomizing(), ready = proc.hasMorph (0) && proc.hasMorph (1);
    for (auto* b : parts) b->setEnabled (! busy); all.setEnabled (! busy); one.setEnabled (! busy); undo.setEnabled (! busy && proc.canUndoRandomize()); one.setButtonText ("Voice " + juce::String (ctx.voice + 1));
    for (int i = 0; i < locks.size(); ++i) locks[i]->setToggleState ((proc.lockedParts >> i) & 1, juce::dontSendNotification);
    recallA.setEnabled (proc.hasMorph (0)); recallB.setEnabled (proc.hasMorph (1)); global (GP::mphOn)->setRelevant (ready); global (GP::mph)->setRelevant (ready && globalValue (GP::mphOn) > 0.5f);
    bool wired = false; for (auto& w : proc.mods.slots) wired |= w.active() && w.dest == qe::ModDst::Global + (int) GP::mph; morph->setLive (wired && ready && globalValue (GP::mphOn) > 0.5f ? (float) proc.live().morphView() : -1.0f);
    global (GP::arRate)->setRelevant (globalValue (GP::arSync) < 0.5f); global (GP::arDiv)->setRelevant (globalValue (GP::arSync) > 0.5f); global (GP::drRoot)->setRelevant (globalValue (GP::drChord) > 0.5f && globalValue (GP::drKeys) < 0.5f);
    for (int p : { GP::gnDensity, GP::gnMutate }) global (p)->setRelevant (juce::roundToInt (globalValue (GP::gMode)) == 7);
    const auto now = juce::String (proc.numControllers()) + (proc.isWaitingForController() ? "w" : "") + (proc.learnMode ? "l" : "") + proc.randomMessage + proc.morphName (0) + "|" + proc.morphName (1) + (ready ? "1" : "0") + (globalValue (GP::mphOn) > 0.5f ? "1" : "0"); if (now != shown) { shown = now; repaint(); }
}

void PerformPage::paint (juce::Graphics& g)
{
    using namespace look; paintPanel (g); const int m = 748, y = 332;
    title (g, "Voices", 22, 6, amber); title (g, "Morph", m, 6, verdigris, 70); title (g, "Randomize", 22, 168, rust, 90); title (g, "Macros", m, 168, verdigris, 100); title (g, "Arpeggiator", 22, y, verdigris, 100); title (g, "Chord", 462, y, verdigris, 60); title (g, "Drones", 800, y, amber, 70); title (g, "Master effects", 22, 456, verdigris);
    g.setColour (groove); g.drawHorizontalLine (160, 22, 1178); g.drawHorizontalLine (322, 22, 1178); g.drawHorizontalLine (450, 22, 1178); g.drawVerticalLine (735, 6, 316); g.drawVerticalLine (448, 332, 444); g.drawVerticalLine (787, 332, 444);
    for (int v = 0; v < 8; ++v) { g.setFont (print (13, true)); g.setColour (v == ctx.voice ? amber : bone); g.drawText (juce::String (v + 1), 22 + v * 88 + 4, 28, 20, 14, juce::Justification::centred); }
    auto name = [this] (int s) { return proc.hasMorph (s) ? proc.morphName (s) : juce::String ("empty"); }; g.setFont (print (13)); g.setColour (proc.hasMorph (0) ? bone : faded); g.drawText ("A: " + name (0), m, 44, 210, 18, juce::Justification::centredLeft, true); g.setColour (proc.hasMorph (1) ? bone : faded); g.drawText (name (1) + " :B", m + 220, 44, 210, 18, juce::Justification::centredRight, true);
    g.setFont (print (12.5f)); g.setColour (faded); const bool ready = proc.hasMorph (0) && proc.hasMorph (1); g.drawText (! ready ? "Store a sound in A and in B" : globalValue (GP::mphOn) > 0.5f ? "Sound knobs rest while Morph is on" : "Ready. Switch Morph on.", m + 148, 10, 282, 18, juce::Justification::centredRight);
    g.setColour (amber); g.drawText (proc.randomMessage, 448, 268, 280, 20, juce::Justification::centredLeft, true); g.setColour (faded); g.drawText ("Every result is played and checked before you hear it.", 22, 298, 500, 18, juce::Justification::centredLeft);
    const int n = proc.numControllers(); g.setColour (proc.isWaitingForController() ? amber : faded); g.drawText (proc.isWaitingForController() ? "Now move a controller" : proc.learnMode ? "Touch a control" : n == 0 ? "No controllers learned" : juce::String (n) + (n == 1 ? " controller learned" : " controllers learned"), 858, 459, 230, 18, juce::Justification::centredLeft);
}
