#pragma once
#include "Controls.h"
#include <juce_gui_basics/juce_gui_basics.h>

// Modulation page: patchbay with cables, connection editor, LFOs and other generators.
class ModPage final : public juce::Component
{
public:
    explicit ModPage (EditContext&);
    ~ModPage() override;

    void refresh();          // called 30 times a second while visible
    const juce::OwnedArray<ParamControl>& getControls() const { return controls; }
    void rebindVoice();      // the edited voice changed
    void paint (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

    int selected() const { return selection; }
    void select (int slot);
    int connect (int source, int dest);   // returns the slot, or -1 when all are in use
    void removeSelected();

private:
    class Bay; class List; class LfoView; class Dial;
    void showLfo (int);
    void loadEditor();
    template <typename F> void edit (F f) { if (selection >= 0) { f (ctx.proc.mods.slots[(size_t) selection]); ctx.proc.commitModulation(); } }

    EditContext& ctx;
    int selection = -1, lfoShown = 0, seenVersion = -1;
    std::unique_ptr<Bay> bay; std::unique_ptr<List> list; std::unique_ptr<LfoView> lfoView;
    juce::OwnedArray<Dial> dials;
    juce::ComboBox fromVoice, toVoice, polarity;
    juce::ToggleButton enabled { "On" }, invert { "Invert" };
    juce::TextButton remove { "Remove" };
    juce::OwnedArray<juce::TextButton> tabs;
    std::array<juce::Array<ParamControl*>, 4> lfoControls;
    std::array<std::array<ParamControl*, qe::kLfoParamCount>, 4> lfoByParam {};
    juce::OwnedArray<ParamControl> controls;
    bool loading = false;
};
