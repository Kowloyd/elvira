#pragma once
#include "../Performance/Harmony.h"
#include "../Performance/Morph.h"
#include <string>
#include <vector>

namespace qe
{
struct PresetCategory { const char* name; int count; };
inline constexpr PresetCategory presetCategories[] = { { "Experimental Drones", 40 }, { "Ambient Textures", 35 }, { "Cinematic", 35 }, { "Dark Industrial", 30 }, { "Rhythmic Sequences", 30 }, { "Polyphonic Synth", 30 },
    { "Organic & Resonator", 25 }, { "Noise & Glitch", 25 }, { "Sound Design", 30 }, { "Microtonal & Generative", 20 } };
inline constexpr int kNumPresetCategories = (int) std::size (presetCategories);

// One factory preset, written as a short recipe. Factory/README.txt describes the words of a recipe.
struct FactoryPreset { std::string name, tags, recipe; int category = 0; double volume = 0; };

// A complete sound, with the tuning that belongs to it.
struct FactorySound { SoundState sound; HarmonyData harmony; std::string scaleName; bool needsPlay = false; };

const std::vector<FactoryPreset>& factoryPresets();
// Returns an empty string, or the first word that was not understood.
std::string buildPreset (const std::string& recipe, FactorySound&);
std::string buildFactory (int index, FactorySound&);   // with its measured volume
} // namespace qe
