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

// Which voice the panel edits, and whether edits go to all eight.
struct EditContext { QexProcessor& proc; int voice = 0; bool linked = true; };

// Base for every panel control. It cannot exist without a parameter.
class ParamControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    ParamControl (EditContext& c, int paramIndex, bool isGlobal) : ctx (c), index (paramIndex), global (isGlobal) {}

    const qe::ParamDef& def() const { return global ? qe::globalParams[(size_t) index] : qe::voiceParams[(size_t) index]; }
    juce::RangedAudioParameter* param() const { return global ? ctx.proc.globalParam (index) : ctx.proc.voiceParam (ctx.voice, index); }

    // Call after the edited voice changes.
    void rebind()
    {
        attachment = std::make_unique<juce::ParameterAttachment> (*param(), [this] (float v) { show (v); });
        attachment->sendInitialUpdate();
    }

    // Dimmed: the parameter has no effect with the current settings. It stays editable.
    void setRelevant (bool r) { if (relevant != r) { relevant = r; setAlpha (r ? 1.0f : 0.32f); } }

protected:
    virtual void show (float value) = 0;

    void begin() { eachLinked ([] (auto* p) { p->beginChangeGesture(); }); attachment->beginGesture(); }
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
        g.setFont (look::print (11.5f));
        g.setColour (showValue ? look::amber : look::bone);
        juce::String t = text;
        if (showValue)
        {
            t = format ? format (param()->getValue()) : param()->getCurrentValueAsText();
            const juce::String unit (def().unit);
            if (unit.isNotEmpty() && t.length() + unit.length() < 9) t << " " << unit;
        }
        g.drawText (t, getLocalBounds().removeFromBottom (15), juce::Justification::centred, false);
    }
    void paintOverChildren (juce::Graphics& g) override
    {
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
        if (! e.mods.isPopupMenu() || ! qe::ModDst::valid (destination())) return;
        juce::PopupMenu m, add;
        for (int s = 1; s < qe::ModSrc::count; ++s) add.addItem (s, qe::modSources[(size_t) s].name);
        m.addSectionHeader (def().name); m.addSubMenu ("Modulate with", add);
        bool any = false;
        for (int i = 0; i < qe::ModPatch::kSlots; ++i)
        {
            const auto& c = ctx.proc.mods.slots[(size_t) i];
            if (c.source && c.dest == destination()) { if (! any) m.addSeparator(); any = true; m.addItem (1000 + i, "Remove " + juce::String (qe::modSources[(size_t) c.source].name)); }
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe = juce::Component::SafePointer<Knob> (this)] (int r)
        {
            if (safe == nullptr || r == 0) return;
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
