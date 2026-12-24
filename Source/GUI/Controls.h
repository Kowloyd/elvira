#pragma once
#include "Look.h"
#include "../Plugin/PluginProcessor.h"

// Adds a cable. Repeating the same one does nothing.
inline void quickConnect (QexProcessor& proc, int source, int dest, int targetVoice)
{
    for (auto& c : proc.mods.slots) if (c.source == source && c.dest == dest && c.targetVoice == targetVoice) return;
    const int slot = proc.mods.firstFree();
    if (slot < 0) return;
    qe::ModConnection c; c.on = true; c.source = source; c.dest = dest; c.amount = 0.25; c.targetVoice = targetVoice;
    proc.mods.slots[(size_t) slot] = c; proc.commitModulation();
}

// Notices whether anything that a drawing depends on has changed, so that still pictures are not drawn again.
class Watch
{
public:
    Watch& operator<< (double x) { sum = (sum ^ (juce::uint64) std::llround (x * 4096.0)) * 1099511628211ull; return *this; }
    bool changed() { const bool c = sum != last; last = sum; sum = 14695981039346656037ull; return c; }
private:
    juce::uint64 sum = 14695981039346656037ull, last = 0;
};

// Which voice the panel edits, and whether edits go to all eight.
struct EditContext { QexProcessor& proc; int voice = 0; bool linked = true; };

// Base for every panel control. It cannot exist without a parameter.
class ParamControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    ParamControl (EditContext& c, int paramIndex, bool isGlobal) : ctx (c), index (paramIndex), global (isGlobal) {}

    const qe::ParamDef& def() const { return global ? qe::globalParams[(size_t) index] : qe::voiceParams[(size_t) index]; }
    juce::RangedAudioParameter* param() const { return global ? ctx.proc.globalParam (index) : ctx.proc.voiceParam (ctx.voice, index); }

    int voiceIndex() const { return global ? -1 : ctx.voice; }

    // Call after the edited voice changes.
    void rebind()
    {
        attachment = std::make_unique<juce::ParameterAttachment> (*param(), [this] (float v) { show (v); });
        attachment->sendInitialUpdate();
    }

    // Dimmed: the parameter has no effect with the current settings. It stays editable.
    void setRelevant (bool r) { if (relevant != r) { relevant = r; setAlpha (r ? 1.0f : 0.42f); } }

protected:
    virtual void show (float value) = 0;

    // MIDI Learn: the control this one stands for, linked voices as one
    QexProcessor::MidiTarget midiTarget() const { return { index, global ? -1 : ctx.linked ? 0 : ctx.voice + 1 }; }
    void addMidiItems (juce::PopupMenu& m) const
    {
        const int cc = ctx.proc.controllerFor (index, global, ctx.voice); const auto t = midiTarget(); m.addSeparator();
        if (ctx.proc.isArmed (t.index, t.voice)) m.addItem (901, "Cancel MIDI Learn"); else m.addItem (900, "MIDI Learn");
        if (cc >= 0) m.addItem (902, "Forget controller " + juce::String (cc));
    }
    bool handleMidiItem (int r)
    {
        if (r == 900) ctx.proc.armMidi (midiTarget()); else if (r == 901) ctx.proc.cancelMidiLearn(); else if (r == 902) ctx.proc.forgetController (ctx.proc.controllerFor (index, global, ctx.voice)); else return false;
        repaint(); return true;
    }
    void showMidiMenu()
    {
        juce::PopupMenu m; m.addSectionHeader (def().name); addMidiItems (m);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe = juce::Component::SafePointer<ParamControl> (this)] (int r) { if (safe != nullptr) safe->handleMidiItem (r); });
    }
    // Frame while waiting for a controller; its number while MIDI Learn is on.
    void paintMidi (juce::Graphics& g) const
    {
        const auto t = midiTarget(); const bool armed = ctx.proc.isArmed (t.index, t.voice); if (! armed && ! ctx.proc.learnMode) return;
        const int cc = ctx.proc.controllerFor (index, global, ctx.voice); g.setColour (armed ? look::amber : look::verdigris.withAlpha (cc >= 0 ? 1.0f : 0.35f)); g.drawRect (getLocalBounds(), armed ? 2 : 1);
        if (cc >= 0) { const auto r = getLocalBounds().removeFromTop (14).removeFromRight (30); g.setColour (look::verdigris); g.fillRect (r); g.setColour (look::recess); g.setFont (look::print (11, true)); g.drawText ("CC" + juce::String (cc), r, juce::Justification::centred, false); }
    }
    void paintOverChildren (juce::Graphics& g) override { paintMidi (g); }
    void begin() { if (ctx.proc.learnMode) { ctx.proc.armMidi (midiTarget()); if (auto* p = getTopLevelComponent()) p->repaint(); } eachLinked ([] (auto* p) { p->beginChangeGesture(); }); attachment->beginGesture(); }
    void end()   { attachment->endGesture(); eachLinked ([] (auto* p) { p->endChangeGesture(); }); }
    void send (float v)
    {
        attachment->setValueAsPartOfGesture (v);
        eachLinked ([v] (auto* p) { p->setValueNotifyingHost (p->convertTo0to1 (v)); });
    }
    void sendComplete (float v) { begin(); send (v); end(); }

    EditContext& ctx;
    int index; bool global;

private:
    template <typename F> void eachLinked (F f)
    {
        if (global || ! ctx.linked) return;
        for (int v = 0; v < qe::kNumVoices; ++v) if (v != ctx.voice) f (ctx.proc.voiceParam (v, index));
    }
    std::unique_ptr<juce::ParameterAttachment> attachment;
    bool relevant = true;
};

class Knob final : public ParamControl
{
public:
    Knob (EditContext& c, int i, bool g, juce::String label, juce::Colour accent) : ParamControl (c, i, g), text (std::move (label))
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
        const auto range = param()->getNormalisableRange();
        slider.setNormalisableRange ({ range.start, range.end, range.interval, range.skew });
        slider.setDoubleClickReturnValue (true, def().def);
        slider.setMouseDragSensitivity (180);
        slider.setTitle (def().name);
        slider.onDragStart = [this] { dragging = true; begin(); };
        slider.onDragEnd = [this] { dragging = false; end(); repaint(); };
        slider.onValueChange = [this]
        {
            if (dragging) send ((float) slider.getValue()); else sendComplete ((float) slider.getValue());
            repaint();
        };
        slider.addMouseListener (this, false);
        addAndMakeVisible (slider);
        rebind();
    }
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedBottom (15)); }
    void paint (juce::Graphics& g) override
    {
        const bool showValue = dragging || slider.isMouseOver() || slider.hasKeyboardFocus (true);
        g.setFont (look::print (12.5f));
        g.setColour (showValue ? look::amber : look::bone);
        juce::String t = text;
        if (showValue)
        {
            t = format ? format (param()->getValue()) : param()->getCurrentValueAsText();
            const juce::String unit (def().unit);
            if (unit.isNotEmpty() && t.length() + unit.length() < 9) t << " " << unit;
        }
        g.drawFittedText (t, getLocalBounds().removeFromBottom (15), juce::Justification::centred, 1, 0.75f);
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        paintMidi (g);
        if (live < 0) return;
        // Modulation: arc from the knob's setting to the value in use now
        const auto area = slider.getBounds().toFloat(); const auto rp = slider.getRotaryParameters();
        const float r = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 1.6f, a = rp.startAngleRadians + param()->getValue() * (rp.endAngleRadians - rp.startAngleRadians), b = rp.startAngleRadians + live * (rp.endAngleRadians - rp.startAngleRadians);
        juce::Path p; p.addCentredArc (area.getCentreX(), area.getCentreY(), r, r, 0, juce::jmin (a, b) - 0.02f, juce::jmax (a, b) + 0.02f, true);
        g.setColour (look::verdigris.brighter (0.3f)); g.strokePath (p, juce::PathStrokeType (2.6f));
    }
    // Normalised value after modulation, or -1 when nothing is connected.
    void setLive (float v) { if (std::abs (v - live) > 0.002f) { live = v; repaint(); } }
    // Effect controls change their name and unit with the selected effect.
    std::function<juce::String (float)> format;
    void setLabel (const juce::String& s) { if (text != s) { text = s; repaint(); } }
    int destination() const { return global ? (int) qe::ModDst::Global + index : index; }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu()) return;
        if (! qe::ModDst::valid (destination())) { showMidiMenu(); return; }
        juce::PopupMenu m, add;
        for (int s = 1; s < qe::ModSrc::count; ++s) add.addItem (s, qe::modSources[(size_t) s].name);
        m.addSectionHeader (def().name); m.addSubMenu ("Modulate with", add);
        bool any = false;
        for (int i = 0; i < qe::ModPatch::kSlots; ++i)
        {
            const auto& c = ctx.proc.mods.slots[(size_t) i];
            if (c.source && c.dest == destination()) { if (! any) m.addSeparator(); any = true; m.addItem (1000 + i, "Remove " + juce::String (qe::modSources[(size_t) c.source].name)); }
        }
        addMidiItems (m);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe = juce::Component::SafePointer<Knob> (this)] (int r)
        {
            if (safe == nullptr || r == 0 || safe->handleMidiItem (r)) return;
            auto& ctx = safe->ctx;
            if (r >= 1000) { ctx.proc.mods.slots[(size_t) (r - 1000)] = {}; ctx.proc.commitModulation(); }
            else quickConnect (ctx.proc, r, safe->destination(), safe->global || ctx.linked ? 0 : ctx.voice + 1);
        });
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }

private:
    void show (float v) override { slider.setValue (v, juce::dontSendNotification); repaint(); }
    juce::Slider slider; juce::String text; bool dragging = false; float live = -1;
};

class Menu final : public ParamControl
{
public:
    Menu (EditContext& c, int i, bool g) : ParamControl (c, i, g)
    {
        int id = 1;
        for (auto& s : qe::splitChoices (def().choices)) box.addItem (s, id++);
        box.setTitle (def().name);
        box.onChange = [this] { sendComplete ((float) box.getSelectedItemIndex()); if (onUserChange) onUserChange (box.getSelectedItemIndex()); };
        addAndMakeVisible (box);
        rebind();
    }
    std::function<void (int)> onUserChange;   // chosen by hand, not by automation or a patch
    void resized() override { box.setBounds (getLocalBounds()); }
private:
    void show (float v) override { box.setSelectedItemIndex (juce::roundToInt (v), juce::dontSendNotification); }
    juce::ComboBox box;
};

class Switch final : public ParamControl
{
public:
    Switch (EditContext& c, int i, bool g, const juce::String& label) : ParamControl (c, i, g)
    {
        button.setButtonText (label); button.setTitle (def().name);
        button.onClick = [this] { sendComplete (button.getToggleState() ? 1.0f : 0.0f); };
        addAndMakeVisible (button);
        rebind();
    }
    void resized() override { button.setBounds (getLocalBounds()); }
private:
    void show (float v) override { button.setToggleState (v > 0.5f, juce::dontSendNotification); }
    juce::ToggleButton button;
};

// A slide control: vertical for levels, horizontal for the morph.
class Fader final : public ParamControl
{
public:
    Fader (EditContext& c, int i, bool g, bool isVertical, juce::Colour col) : ParamControl (c, i, g), vertical (isVertical), colour (col)
    {
        setTitle (def().name); setWantsKeyboardFocus (true); rebind();
    }
    void setLive (float v) { if (std::abs (v - live) > 0.002f) { live = v; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat(); const auto slot = vertical ? r.withSizeKeepingCentre (8, r.getHeight() - 14) : r.withSizeKeepingCentre (r.getWidth() - 24, 10);
        g.setColour (look::faded.withAlpha (0.5f));
        for (int i = 0; i <= 10; ++i) { const float t = (float) i / 10, len = i % 5 == 0 ? 6.0f : 3.0f; if (vertical) { const float y = slot.getY() + t * slot.getHeight(); g.drawLine (slot.getRight() + 4, y, slot.getRight() + 4 + len, y); } else { const float x = slot.getX() + t * slot.getWidth(); g.drawLine (x, slot.getBottom() + 4, x, slot.getBottom() + 4 + len); } }
        g.setColour (look::recess); g.fillRect (slot); g.setColour (look::groove); g.drawRect (slot, 1);
        auto at = [&] (float v) { return vertical ? juce::Point<float> (slot.getCentreX(), slot.getBottom() - v * slot.getHeight()) : juce::Point<float> (slot.getX() + v * slot.getWidth(), slot.getCentreY()); };
        const auto p = at (value); g.setColour (colour.withAlpha (0.6f)); g.fillRect (vertical ? slot.withTop (p.y).reduced (2, 1) : slot.withRight (p.x).reduced (1, 2));
        if (live >= 0) { const auto q = at (live); g.setColour (look::verdigris.brighter (0.3f)); g.fillRect (juce::Rectangle<float> (vertical ? 18.0f : 3.0f, vertical ? 3.0f : 18.0f).withCentre (q)); }
        const auto cap = juce::Rectangle<float> (vertical ? 24.0f : 14.0f, vertical ? 13.0f : 26.0f).withCentre (p);
        g.setColour (juce::Colour (0xff4a5052)); g.fillRect (cap); g.setColour (hasKeyboardFocus (true) || isMouseOver() ? look::bone : juce::Colour (0xff6d7577)); g.drawRect (cap, 1);
        g.setColour (colour); g.fillRect (vertical ? cap.withSizeKeepingCentre (16, 2) : cap.withSizeKeepingCentre (2, 18));
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { menu = e.mods.isPopupMenu(); if (menu) { showMidiMenu(); return; } start = value; begin(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (menu) return;
        const float d = vertical ? -(float) e.getDistanceFromDragStartY() / ((float) getHeight() - 14) : (float) e.getDistanceFromDragStartX() / ((float) getWidth() - 24);
        sendUnit (start + d * (e.mods.isShiftDown() ? 0.2f : 1.0f));
    }
    void mouseUp (const juce::MouseEvent&) override { if (! menu) end(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { sendComplete ((float) def().def); }
    bool keyPressed (const juce::KeyPress& k) override
    {
        const float d = k == juce::KeyPress::upKey || k == juce::KeyPress::rightKey ? 0.02f : k == juce::KeyPress::downKey || k == juce::KeyPress::leftKey ? -0.02f : 0.0f;
        if (d == 0.0f) return false;
        begin(); sendUnit (value + d); end(); return true;
    }
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }
private:
    void sendUnit (float u) { send (param()->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, u))); }
    void show (float v) override { value = param()->convertTo0to1 (v); repaint(); }
    bool vertical, menu = false; juce::Colour colour; float value = 0, start = 0, live = -1;
};

// Shared by the pages: control placement, section titles, the panel's cheeks.
class PageBase : public juce::Component
{
public:
    const juce::OwnedArray<ParamControl>& getControls() const { return controls; }
protected:
    explicit PageBase (QexProcessor& p) : proc (p) { setOpaque (true); }
    template <typename C> C* put (C* c, int p, bool g, juce::Rectangle<int> r) { controls.add (c); addAndMakeVisible (c); c->setBounds (r); byParam[g ? 2000 + p : p] = c; return c; }
    Knob* knob (EditContext& c, int p, bool g, const char* n, juce::Colour col, int x, int y, int w = 58) { return put (new Knob (c, p, g, n, col), p, g, { x, y, w, 60 }); }
    Menu* menu (EditContext& c, int p, bool g, int x, int y, int w) { return put (new Menu (c, p, g), p, g, { x, y, w, 22 }); }
    Switch* toggle (EditContext& c, int p, bool g, const char* n, int x, int y, int w) { return put (new Switch (c, p, g, n), p, g, { x, y, w, 20 }); }
    ParamControl* voice (int p) { return byParam.at (p); }
    ParamControl* global (int p) { return byParam.at (2000 + p); }
    float globalValue (int p) const { auto* q = proc.globalParam (p); return q->convertFrom0to1 (q->getValue()); }
    float voiceValue (int v, int p) const { auto* q = proc.voiceParam (v, p); return q->convertFrom0to1 (q->getValue()); }

    void paintPanel (juce::Graphics& g) const
    {
        g.fillAll (look::steel);
        for (int side : { 0, getWidth() - 12 }) { g.setColour (look::bamboo.darker (0.25f)); g.fillRect (side, 0, 12, getHeight()); g.setColour (look::bamboo.darker (0.55f)); for (int gx : { 2, 5, 9 }) g.drawVerticalLine (side + gx, 0, (float) getHeight()); }
    }
    static void title (juce::Graphics& g, const juce::String& t, int x, int y, juce::Colour c, int w = 200) { g.setColour (c); g.fillRect (x, y + 5, 4, 14); g.setColour (look::bone); g.setFont (look::print (14.5f, true)); g.drawText (t, x + 10, y, w, 24, juce::Justification::centredLeft); }
    static void label (juce::Graphics& g, const juce::String& t, int x, int y, int w = 120) { g.setFont (look::print (12.5f)); g.setColour (look::faded); g.drawText (t, x, y, w, 15, juce::Justification::centredLeft); }

    QexProcessor& proc;
    juce::OwnedArray<ParamControl> controls;
    std::map<int, ParamControl*> byParam;   // voice index, or 2000 + global index
};
