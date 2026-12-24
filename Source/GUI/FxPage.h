#pragma once
#include "Controls.h"
#include "../Effects/EffectTypes.h"

// Effects page: two slots of the selected voice, analog chain, master rack, feedback matrix
// and a drawing of the signal path as it is now.
class FxPage final : public juce::Component
{
public:
    explicit FxPage (EditContext&);
    ~FxPage() override;
    void refresh();
    void rebindVoice();
    void paint (juce::Graphics&) override;
    const juce::OwnedArray<ParamControl>& getControls() const { return controls; }
    void showModule (int);
    void moveModule (int direction);

private:
    class Rack; class Flow; class Cell;
    int voiceInt (int p) const { auto* q = ctx.proc.voiceParam (ctx.voice, p); return juce::roundToInt (q->convertFrom0to1 (q->getValue())); }
    int globalInt (int p) const { auto* q = ctx.proc.globalParam (p); return juce::roundToInt (q->convertFrom0to1 (q->getValue())); }
    static int moduleParam (int module, int k) { return qe::GP::xHallOn + module * qe::kMasterFxParamCount + k; }
    void updateSlotLabels();

    EditContext& ctx;
    juce::OwnedArray<ParamControl> controls;
    std::map<int, ParamControl*> byParam;          // voice index, or 2000 + global index
    std::array<std::array<Knob*, 4>, 2> slotKnobs {};
    std::array<int, 2> shownType { -1, -1 };
    std::unique_ptr<Rack> rack; std::unique_ptr<Flow> flow;
    juce::TextButton left { "<" }, right { ">" };
    int module = 0; Watch watch;
};
