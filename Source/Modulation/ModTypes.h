#pragma once
#include "../Core/Parameters.h"
#include "Lfo.h"
#include <atomic>

namespace qe
{
struct ModSrc
{
    enum : int { None, Lfo1, Lfo2, GLfo1, GLfo2, AmpEnv, FilterEnv, ModEnv, Random, SampleHold, NoteRandom, Follower,
                 Velocity, KeyTrack, Aftertouch, PitchBend, ModWheel, MpePressure, MpeSlide, MpePitch, Clock,
                 OscA, OscB, OscC, VoiceOut, Macro1, Macro2, Macro3, Macro4, SeqMod, SeqNote, SeqGate, SeqAccent, count };
};
struct ModSourceDef { const char* id; const char* name; bool bipolar; };
extern const std::array<ModSourceDef, ModSrc::count> modSources;

// Destination codes: a voice parameter index, or one of the ranges below.
struct ModDst
{
    enum : int { PitchA = 1000, PitchB, PitchC, Global = 2000, GlobalEnd = 2000 + (int) GP::count };
    static bool isPitch (int d)  { return d >= PitchA && d <= PitchC; }
    static bool isGlobal (int d) { return d >= Global && d < GlobalEnd; }
    static bool isVoice (int d)  { return d >= 0 && d < VP::count; }
    static const ParamDef* param (int d) { return isVoice (d) ? &voiceParams[(size_t) d] : isGlobal (d) ? &globalParams[(size_t) (d - Global)] : nullptr; }
    static bool valid (int d);
    static bool audioRate (int d);        // can follow an oscillator sample by sample
    static std::string id (int d);
    static std::string name (int d);
    static int fromId (const std::string&);   // -1 if unknown
};
constexpr double kPitchModRange = 48.0;   // semitones at 100 %

enum class ModPolarity { AsSource, Bipolar, Unipolar };

struct ModConnection
{
    bool on = false;
    int source = 0, dest = 0;
    int sourceVoice = 0;   // 0 = the voice being modulated, 1-8 = that voice
    int targetVoice = 0;   // 0 = all voices, 1-8 = one voice
    double amount = 0, offset = 0, curve = 0;       // -1..1
    double slew = 0;                                // seconds
    double sourceScale = 1, destScale = 1;          // 0..4
    bool invert = false;
    ModPolarity polarity = ModPolarity::AsSource;

    bool active() const { return on && source > 0 && source < ModSrc::count && ModDst::valid (dest); }
    bool isAudioRate() const { return source >= ModSrc::OscA && source <= ModSrc::VoiceOut && ModDst::audioRate (dest); }

    // Everything between the source value and Amount, except slew.
    double shape (double x, bool bipolar) const noexcept
    {
        if (polarity == ModPolarity::Bipolar && ! bipolar) { x = 2 * x - 1; bipolar = true; }
        else if (polarity == ModPolarity::Unipolar && bipolar) { x = 0.5 * (x + 1); bipolar = false; }
        x = clamp (x * sourceScale + offset, -1.0, 1.0);
        if (curve != 0) x = std::copysign (std::pow (std::abs (x), std::exp2 (curve * 3.0)), x);
        if (invert) x = bipolar ? -x : 1.0 - x;
        return x * destScale;
    }
};

// Everything the modulation page edits. Copied as a whole to the audio thread.
struct ModPatch
{
    static constexpr int kSlots = 192;
    std::array<ModConnection, kSlots> slots;
    std::array<std::array<float, kDrawnPoints>, 4> drawn;   // voice LFO 1, 2, global LFO 1, 2

    ModPatch() { for (auto& d : drawn) for (int i = 0; i < kDrawnPoints; ++i) d[(size_t) i] = (float) std::sin (kTwoPi * i / kDrawnPoints); }
    int firstFree() const { for (int i = 0; i < kSlots; ++i) if (! slots[(size_t) i].source) return i; return -1; }
};

// Lock-free hand-over of the newest value from one writer to one reader.
template <typename T>
class TripleBuffer
{
public:
    void write (const T& v) { buf[(size_t) w] = v; w = mid.exchange (w | 4, std::memory_order_acq_rel) & 3; }
    // Returns the new value, or nullptr if nothing changed.
    const T* read() noexcept
    {
        if (! (mid.load (std::memory_order_acquire) & 4)) return nullptr;
        r = mid.exchange (r, std::memory_order_acq_rel) & 3;
        return &buf[(size_t) r];
    }
private:
    std::array<T, 3> buf;
    int w = 0, r = 1;
    std::atomic<int> mid { 2 };
};

// Destinations that oscillator signals can reach sample by sample.
struct AudioTarget { enum : int { None = -1, PitchA, PitchB, PhaseA, PhaseB, LevelA, LevelB, LevelC, Width, Table, Morph, Harm, BAmount, Cutoff, Reso, VoiceLevel, VoicePan, count }; static int fromDest (int d); };

struct AudioConnection
{
    ModConnection c;
    int target = 0, sourceIndex = 0;    // 0-3: osc A, B, C, voice output
    int sourceVoice = -1;               // -1: this voice
    double amount = 0, amountStep = 0, slewCoef = 1;
    double* state = nullptr;
};

// Modulation passed to one voice for one control block.
struct VoiceMod
{
    const bool* modulated = nullptr;            // per voice parameter
    double pitch[3] {};                         // semitones: A, B, C
    AudioConnection* audio = nullptr; int audioCount = 0;
    int needs = 0;                              // oscillators that a cable or S&H listens to: 1 A, 2 B, 4 C
    bool writeTaps = false;
};
} // namespace qe
