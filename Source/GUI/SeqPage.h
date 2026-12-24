#pragma once
#include "Controls.h"

// Sequencer page: overview of all eight, a step editor for the selected one, and the arpeggiator.
class SeqPage final : public juce::Component
{
public:
    enum Lane { Note, Pitch, Velocity, Length, Chance, Ratchet, Value, numLanes };

    explicit SeqPage (EditContext& panelContext, std::function<void (int)> selectVoice);
    ~SeqPage() override;
    void refresh();
    void rebindVoice();
    void paint (juce::Graphics&) override;
    const juce::OwnedArray<ParamControl>& getControls() const { return controls; }
    qe::Sequence& sequence() { return ctx.proc.sequences.seq[(size_t) ctx.voice]; }
    void generate();

private:
    class Overview; class StepEditor;
    int intValue (int voiceParam, int voice) const { auto* p = ctx.proc.voiceParam (voice, voiceParam); return juce::roundToInt (p->convertFrom0to1 (p->getValue())); }

    EditContext& panel;
    EditContext ctx;          // sequences are always edited one voice at a time
    std::function<void (int)> onSelect;
    std::unique_ptr<Overview> overview; std::unique_ptr<StepEditor> editor;
    juce::OwnedArray<juce::TextButton> laneTabs;
    juce::TextButton generateButton { "Generate" }, clearButton { "Clear" }, copyButton { "Copy" }, pasteButton { "Paste" };
    juce::ToggleButton recordButton { "Record" };
    juce::ComboBox scale, root;
    qe::Sequence clipboard; bool hasClipboard = false;
    juce::OwnedArray<ParamControl> controls;
    std::map<int, ParamControl*> byParam;   // voice index, or 2000 + global index
    Lane lane = Note;
    int seenVersion = -1; Watch watch;
};
