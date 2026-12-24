#pragma once
#include "Controls.h"

// Voice page: drones, chords, tuning, generative voices and the key zones of all eight voices.
class VoicePage final : public PageBase
{
public:
    explicit VoicePage (EditContext& panelContext, std::function<void (int)> selectVoice);
    ~VoicePage() override;
    void refresh();
    void rebindVoice();
    void paint (juce::Graphics&) override;
    juce::String message;   // last scale import

private:
    class Zones;
    EditContext& panel; EditContext ctx;   // zones and drones are edited one voice at a time
    std::function<void (int)> onSelect;
    std::unique_ptr<Zones> zones;
    juce::TextButton learn { "Learn" }, load { "Import .scl" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String shownTexts; Watch watch;
};
