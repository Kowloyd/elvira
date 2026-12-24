#pragma once
#include "Harmony.h"
#include "Morph.h"
#include <atomic>
#include <memory>

namespace qe
{
// Parts of the sound that can be locked or randomized on their own.
struct SoundPart { enum : int { None = -1, Oscillators, Wavetables, Filters, Envelopes, Lfos, Modulation, Sequencers, Arpeggiator, VoiceEffects, MasterEffects, Routing, Feedback, Drones, count }; };
inline constexpr const char* soundPartNames[SoundPart::count] = { "Oscillators", "Wavetables", "Filters", "Envelopes", "LFOs", "Modulation", "Sequencers", "Arp + chord", "Voice FX", "Master FX", "Routing", "Feedback", "Drones" };
int partOfVoiceParam (int) noexcept;
int partOfGlobalParam (int) noexcept;

struct RandomRequest
{
    enum Style { Global, Creative };
    Style style = Creative;
    unsigned parts = (1u << SoundPart::count) - 1;   // bit per SoundPart; locked parts are left out
    int voice = -1;                                   // -1: whole instrument, else only this voice
    double amount = 1;                                // 1: new, below: partway from the current sound
    uint64_t seed = 1;
};

struct RandomResult { bool changed = false; int attempts = 0; double rmsDb = -200; };

// Changes state within musical limits. Each candidate is played by a real engine; silent,
// overloaded or unstable ones are rejected. After eight failures the sound stays as it was.
// Takes up to a few seconds: not for the audio thread.
RandomResult randomizeSound (SoundState& state, const HarmonyData&, const RandomRequest&, const std::atomic<bool>* stop = nullptr);

// Loudness of a sound over a short phrase, and its peak. Used by the randomizer and the tests.
struct Audition { double rmsDb = -200, peak = 0, crest = 0; bool finite = true; };
Audition auditionSound (const SoundState&, const HarmonyData&, double seconds = 1.6);
} // namespace qe
