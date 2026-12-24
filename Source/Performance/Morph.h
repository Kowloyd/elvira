#pragma once
#include "../Modulation/ModTypes.h"
#include "../Routing/MasterRouting.h"
#include "../Sequencer/SequenceData.h"

namespace qe
{
// One complete sound: everything that a patch holds.
struct SoundState { ParamSnapshot params; ModPatch mods; SequencePatch sequences; EffectOrder order = defaultOrder(); };

struct MorphPair { SoundState a, b; bool ready = false; };

// Settings of the instrument rather than of the sound. Morphing and randomizing leave them alone.
inline bool isSetup (int g) noexcept
{
    switch (g)
    {
        case GP::gQuality: case GP::gMpe: case GP::gMpeBend: case GP::gBend: case GP::gTune: case GP::gVolume: case GP::gClock: case GP::gBpm: case GP::gPlay: case GP::gFollow: case GP::gMidiOut:
        case GP::mphOn: case GP::mph: case GP::gMacro1: case GP::gMacro2: case GP::gMacro3: case GP::gMacro4: case GP::mtSystem: case GP::mtMap: case GP::mtRoot: return true;
        default: return false;
    }
}

// Calculates the sound between two states. Continuous values move smoothly, frequencies and
// times by ratio. Choices change once, at the middle; sequence steps change one after another.
class MorphEngine
{
public:
    static double between (const ParamDef& d, double a, double b, double t) noexcept
    {
        if (a == b) return a;
        if (d.kind == Kind::Int) return std::round (lerp (a, b, t));
        if (d.kind != Kind::Float) return t < 0.5 ? a : b;
        return d.centre > 0 && d.min > 0 && a > 0 ? a * std::pow (b / a, t) : lerp (a, b, t);
    }
    // side: which state's choices are in use (0 or 1). The engine changes it under a short fade.
    static void parameters (const MorphPair& m, double t, int side, ParamSnapshot& out) noexcept
    {
        auto mix = [t, side] (const ParamDef& d, double a, double b) { return a == b ? a : d.kind == Kind::Float || d.kind == Kind::Int ? between (d, a, b, t) : side ? b : a; };
        for (size_t v = 0; v < kNumVoices; ++v) for (size_t i = 0; i < VP::count; ++i) out.voice[v][i] = mix (voiceParams[i], m.a.params.voice[v][i], m.b.params.voice[v][i]);
        for (size_t i = 0; i < GP::count; ++i) if (! isSetup ((int) i)) out.global[i] = mix (globalParams[i], m.a.params.global[i], m.b.params.global[i]);
    }
    static bool sameWire (const ModConnection& a, const ModConnection& b) noexcept { return a.active() && b.active() && a.source == b.source && a.dest == b.dest && a.sourceVoice == b.sourceVoice && a.targetVoice == b.targetVoice; }
    // Amount of connection i on the side in use. Cables that exist on one side only fade out before the middle.
    static double amount (const MorphPair& m, double t, int side, size_t i) noexcept
    {
        const auto &a = m.a.mods.slots[i], &b = m.b.mods.slots[i];
        if (sameWire (a, b)) return lerp (a.amount, b.amount, t);
        return side ? b.amount * clamp (2 * t - 1, 0.0, 1.0) : a.amount * clamp (1 - 2 * t, 0.0, 1.0);
    }
    static void sequences (const MorphPair& m, double t, SequencePatch& out) noexcept
    {
        for (size_t q = 0; q < 8; ++q) for (size_t i = 0; i < kMaxSteps; ++i)
        {
            const double at = 0.03 + 0.94 * (hashRandom ((long long) (q * 64 + i), 17) * 0.5 + 0.5);
            out.seq[q].steps[i] = t < at ? m.a.sequences.seq[q].steps[i] : m.b.sequences.seq[q].steps[i];
        }
    }
};
} // namespace qe
