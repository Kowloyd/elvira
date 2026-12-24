#pragma once
#include "Controls.h"
#include "../Oscillators/WavetableEditing.h"

// Wavetable editor for the User table: draw a cycle, set its harmonics, arrange frames.
class WavePage final : public PageBase
{
public:
    explicit WavePage (EditContext& panelContext);
    ~WavePage() override;
    void refresh();
    void rebindVoice() { for (auto* c : controls) c->rebind(); repaint(); }
    void paint (juce::Graphics&) override;

    // Also used by the buttons
    void start (int source);            // 0 to 4: factory table, 5: one sine
    void importFile (const juce::File&);
    void useInOscillator();
    void addFrame (bool copy);
    void deleteFrame();
    void moveFrame (int direction);
    void undo (bool back);
    void applyShape (qe::WaveEdit::Shape);
    void applyProcess (qe::WaveEdit::Process);
    void blend();
    int selected() const { return frame; }

private:
    class Canvas; class Bars; class Stack; class Strip;
    friend class Canvas; friend class Bars; friend class Stack; friend class Strip;
    void remember();                    // before a change
    void changed();                     // after it
    bool ready();                       // makes sure there is a table to edit
    int count() const { return (int) table.size(); }
    bool inUse() const;

    EditContext& ctx;
    qe::WaveEdit::Table table;          // the editor's copy
    juce::String shownName; int frame = 0, noise = 1;
    std::vector<qe::WaveEdit::Table> past, future;
    std::unique_ptr<Canvas> canvas; std::unique_ptr<Bars> bars; std::unique_ptr<Stack> stack; std::unique_ptr<Strip> strip;
    juce::OwnedArray<juce::TextButton> buttons;
    juce::TextButton *undoButton = nullptr, *redoButton = nullptr, *useButton = nullptr, *deleteButton = nullptr, *blendButton = nullptr;
    juce::ToggleButton allFrames { "All frames" };
    juce::ComboBox source;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message; bool mine = false;
};
