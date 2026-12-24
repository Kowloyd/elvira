#pragma once
#include "Controls.h"
#include "../Effects/EffectTypes.h"

// Performance page: the controls for playing, gathered from all pages.
// Everything here drives the same parameters as the detailed pages.
class PerformPage final : public PageBase
{
public:
    explicit PerformPage (EditContext& panelContext);
    ~PerformPage() override;
    void refresh();
    void rebindVoice();
    void paint (juce::Graphics&) override;
    void randomize (unsigned parts, int voice);

private:
    EditContext& panel; EditContext ctx;
    std::array<std::unique_ptr<EditContext>, 8> each;   // one per voice strip
    Fader* morph = nullptr; std::array<Fader*, 8> levels {};
    juce::TextButton storeA { "Store" }, storeB { "Store" }, recallA { "Recall" }, recallB { "Recall" }, all { "Everything" }, one { "This voice" }, undo { "Undo" };
    juce::OwnedArray<juce::TextButton> parts; juce::OwnedArray<juce::ToggleButton> locks;
    juce::ComboBox style, amount;
    juce::ToggleButton learn { "MIDI Learn" }; juce::TextButton forget { "Forget all" };
    juce::String shown;
};
