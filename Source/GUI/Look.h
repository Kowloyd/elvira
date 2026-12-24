#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// All graphics are drawn in code. Colours name physical things on the panel.
namespace look
{
const juce::Colour steel   { 0xff25282a };   // front panel
const juce::Colour recess  { 0xff181a1b };   // displays, menus, slots
const juce::Colour groove  { 0xff3a3f41 };   // engraved lines
const juce::Colour bone    { 0xffe4dcc8 };   // printed labels
const juce::Colour faded   { 0xffa39d8e };   // secondary print
const juce::Colour amber   { 0xfff0a13a };   // LEDs and oscillator A
const juce::Colour rust    { 0xffe0684a };   // oscillator B
const juce::Colour verdigris { 0xff62b8a0 }; // oscillator C
const juce::Colour zinc    { 0xffb9c0c2 };   // shared sections
const juce::Colour bamboo  { 0xffb48a50 };   // side cheeks

inline juce::Font print (float h, bool bold = false) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }

class Theme final : public juce::LookAndFeel_V4
{
public:
    Theme()
    {
        setColour (juce::ComboBox::backgroundColourId, recess);
        setColour (juce::ComboBox::textColourId, bone);
        setColour (juce::ComboBox::outlineColourId, groove);
        setColour (juce::ComboBox::arrowColourId, faded);
        setColour (juce::PopupMenu::backgroundColourId, recess);
        setColour (juce::PopupMenu::textColourId, bone);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, groove);
        setColour (juce::PopupMenu::highlightedTextColourId, bone);
        setColour (juce::TextButton::buttonColourId, steel.brighter (0.08f));
        setColour (juce::TextButton::textColourOffId, bone);
        setColour (juce::ListBox::backgroundColourId, recess); setColour (juce::ListBox::outlineColourId, groove);
        setColour (juce::TextEditor::backgroundColourId, recess); setColour (juce::TextEditor::outlineColourId, groove); setColour (juce::TextEditor::focusedOutlineColourId, bone); setColour (juce::TextEditor::textColourId, bone); setColour (juce::TextEditor::highlightColourId, bamboo.withAlpha (0.5f)); setColour (juce::TextEditor::highlightedTextColourId, bone); setColour (juce::CaretComponent::caretColourId, amber);
        setColour (juce::ScrollBar::thumbColourId, groove.brighter (0.25f)); setColour (juce::Label::textWhenEditingColourId, bone);
        setColour (juce::TooltipWindow::backgroundColourId, recess);
        setColour (juce::TooltipWindow::textColourId, bone);
        setColour (juce::TooltipWindow::outlineColourId, groove);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
        const float d = juce::jmin (area.getWidth(), area.getHeight()) - 6.0f, r = d * 0.5f;
        const auto c = area.getCentre();
        const float angle = a0 + pos * (a1 - a0);
        const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);

        // Printed scale: eleven ticks
        for (int i = 0; i <= 10; ++i)
        {
            const float t = a0 + (a1 - a0) * (float) i / 10.0f;
            const bool end = i == 0 || i == 5 || i == 10;
            g.setColour (end ? bone.withAlpha (0.8f) : faded.withAlpha (0.45f));
            g.drawLine ({ c.getPointOnCircumference (r + 0.5f, t), c.getPointOnCircumference (r + (end ? 3.0f : 2.2f), t) }, 1.0f);
        }
        // Black skirt, knurled edge, metal cap
        g.setColour (juce::Colour (0xff0e0f10)); g.fillEllipse (juce::Rectangle<float> (d - 5, d - 5).withCentre (c));
        g.setColour (juce::Colour (0xff2f3335));
        for (int i = 0; i < 24; ++i) { const float t = angle + juce::MathConstants<float>::twoPi * (float) i / 24.0f; g.drawLine ({ c.getPointOnCircumference (r - 5.0f, t), c.getPointOnCircumference (r - 2.8f, t) }, 1.0f); }
        const auto cap = juce::Rectangle<float> (d * 0.56f, d * 0.56f).withCentre (c);
        g.setColour (juce::Colour (0xff4a5052)); g.fillEllipse (cap);
        g.setColour (juce::Colour (0xff6d7577)); g.drawEllipse (cap.reduced (0.5f), 1.0f);
        g.setColour (accent);
        g.drawLine ({ c.getPointOnCircumference (r * 0.18f, angle), c.getPointOnCircumference (r - 3.0f, angle) }, 2.4f);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b) override
    {
        g.setColour (recess); g.fillRect (0, 0, w, h);
        g.setColour (b.hasKeyboardFocus (true) ? bone : groove); g.drawRect (0, 0, w, h, 1);
        juce::Path p; const float cx = (float) w - 10, cy = (float) h * 0.5f;
        p.addTriangle (cx - 3.5f, cy - 2, cx + 3.5f, cy - 2, cx, cy + 3);
        g.setColour (faded); g.fillPath (p);
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return print (13.0f); }
    void positionComboBoxText (juce::ComboBox& b, juce::Label& l) override { l.setBounds (4, 0, b.getWidth() - 20, b.getHeight()); l.setFont (print (13.0f)); }
    juce::Font getPopupMenuFont() override { return print (14.0f); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down) override
    {
        g.setColour (down ? recess : over ? c.brighter (0.12f) : c); g.fillRect (b.getLocalBounds());
        g.setColour (b.hasKeyboardFocus (true) ? bone : groove.brighter (0.2f)); g.drawRect (b.getLocalBounds(), 1);
    }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return print (13.0f); }

    // Slide switch with an LED
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        const auto r = b.getLocalBounds().toFloat();
        const bool on = b.getToggleState();
        auto slot = juce::Rectangle<float> (3, r.getCentreY() - 5, 20, 10);
        g.setColour (recess); g.fillRect (slot);
        g.setColour (b.hasKeyboardFocus (true) ? bone : groove); g.drawRect (slot, 1);
        g.setColour (on ? amber : faded.withAlpha (over ? 0.9f : 0.6f)); g.fillRect (on ? slot.removeFromRight (10).reduced (2) : slot.removeFromLeft (10).reduced (2));
        g.setColour (on ? bone : faded); g.setFont (print (12.5f));
        g.drawFittedText (b.getButtonText(), r.withTrimmedLeft (27).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
    }
};
} // namespace look
