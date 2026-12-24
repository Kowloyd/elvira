#pragma once
#include "../Modulation/ModTypes.h"
#include "../Sequencer/SequenceData.h"
#include <string>
#include <vector>

namespace qe
{
// Small working bank for the phases before the factory presets. The 300 factory presets belong to phase 8.
struct Patch
{
    struct Setting { const char* id; double value; };
    const char* name;
    std::vector<Setting> voice;    // applied to all eight voices
    std::vector<Setting> global;
    std::vector<std::vector<Setting>> perVoice {};   // entry i applies to voice i
    struct Wire { int source; const char* dest; double amount; int from = 0, to = 0; double slew = 0; };
    std::vector<Wire> wires {};
    SequencePatch (*sequences)() = nullptr;
};

const std::vector<Patch>& starterPatches();
void applyPatch (const Patch&, ParamSnapshot&);
ModPatch patchWiring (const Patch&);
int findVoiceParam (const std::string& id);
int findGlobalParam (const std::string& id);
} // namespace qe
