#pragma once
#include "../GUI/ModPage.h"
#include "../GUI/SeqPage.h"
#include "../GUI/FxPage.h"
#include "../GUI/VoicePage.h"
#include "../GUI/PerformPage.h"
#include "../GUI/WavePage.h"
#include "../GUI/PresetPage.h"
#include <juce_audio_utils/juce_audio_utils.h>

// Working panel: Sound, Modulation, Sequencer, Effects, Voice and Performance pages. It is laid out at 1200 x 850 and scales 75-150 %.
class Panel final : public juce::Component, private juce::Timer
{
public:
    static constexpr int kWidth = 1200, kHeight = 850;
    explicit Panel (QexProcessor&);
    ~Panel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void showPage (int);   // 0 sound, 1 modulation, 2 sequencer, 3 effects, 4 voice, 5 performance, 6 wavetable editor, 7 presets
    ModPage& modulationPage() { return *modPage; }
    FxPage& effectsPage() { return *fxPage; }
    SeqPage& sequencerPage() { return *seqPage; }
    VoicePage& voicePage() { return *voicePg; }
    void refreshNow() { timerCallback(); }
    PresetPage& presetPage() { return *presetPg; }
    WavePage& wavePage() { return *wavePg; }
    void mouseDown (const juce::MouseEvent&) override;   // the name opens the size menu
    void rememberScale (double s) { proc.interfaceScale = s; }
    PerformPage& performPage() { return *performPg; }

private:
    struct Section { juce::Rectangle<int> area; juce::String title; juce::Colour colour; };
    class VoiceButton;
    class Display;

    void timerCallback() override;
    void selectVoice (int);
    void updateRelevance();
    ParamControl* find (int voiceParamIndex) const { return voiceControls[(size_t) voiceParamIndex]; }
    double value (int voiceParamIndex) const;

    Knob* knob (int p, const char* label, juce::Colour, int x, int y, int w = 57, int h = 64, bool global = false);
    Menu* menu (int p, int x, int y, int w, bool global = false);
    Switch* toggle (int p, const char* label, int x, int y, int w, bool global = false);
    template <typename C> C* place (C*, int p, bool global, juce::Rectangle<int>);

    QexProcessor& proc;
    EditContext ctx;
    look::Theme theme;
    std::vector<Section> sections;
    void updateLiveValues();
    juce::OwnedArray<ParamControl> controls;
    juce::Array<juce::Component*> soundPage;
    std::unique_ptr<ModPage> modPage;
    std::unique_ptr<SeqPage> seqPage;
    std::unique_ptr<FxPage> fxPage;
    std::unique_ptr<VoicePage> voicePg;
    std::unique_ptr<PerformPage> performPg;
    std::unique_ptr<WavePage> wavePg;
    std::unique_ptr<PresetPage> presetPg;
    std::tuple<bool, bool, int> shownMidi { false, false, 0 };
    juce::TextButton pageButtons[6];
    void refreshPage();
    int page = 0;
    std::array<ParamControl*, qe::VP::count> voiceControls {};
    juce::OwnedArray<VoiceButton> voiceButtons;
    juce::OwnedArray<Display> displays;
    juce::ToggleButton link { "Edit all voices" };
    juce::TextButton copyAll { "Copy to all" }, loadTable { "Edit" }, saveFile { "Save" }, patchButton { "Init" }, previous { "<" }, following { ">" };
    juce::MidiKeyboardComponent keyboard;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this, 600 };
    juce::String shownPatch, message;
    int messageTicks = 0;
};

class QexEditor final : public juce::AudioProcessorEditor
{
public:
    explicit QexEditor (QexProcessor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (look::steel); }
    Panel& getPanel() { return panel; }
private:
    bool opened = false;
    Panel panel;
};
