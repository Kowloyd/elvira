#pragma once
#include "ModTypes.h"

namespace qe
{
// Runs up to 192 connections. When the patch changes it is compiled to short lists
// per voice, so unused slots cost nothing. All sources come from the previous control
// block (at most 32 samples), which makes cross-voice modulation independent of voice order.
class ModulationMatrix
{
public:
    using SourceValues = std::array<std::array<double, ModSrc::count>, kNumVoices>;

    void prepare (double sampleRate) noexcept { fs = sampleRate; reset(); }
    void reset() noexcept { for (auto& s : slewState) s.fill (0); for (auto& s : smoothBase) s.fill (0); snap.fill (true); audioState = {}; }
    void compile (const ModPatch&) noexcept;
    // Changes one amount without recompiling, for morphing.
    void setAmount (int slot, double value) noexcept;
    void noteStart (int voice) noexcept { snap[(size_t) voice] = true; }

    void processGlobal (const std::array<double, GP::count>& in, std::array<double, GP::count>& out, const SourceValues&, int leadVoice, int n) noexcept;
    void processVoice (int voice, const std::array<double, VP::count>& in, std::array<double, VP::count>& out, const SourceValues&, VoiceMod&, int n) noexcept;

    bool isModulated (int voice, int param) const noexcept { return modulated[(size_t) voice][(size_t) param]; }
    bool isGlobalModulated (int param) const noexcept { return globalModulated[(size_t) param]; }
    bool usesTaps() const noexcept { return taps; }
    int activeCount() const noexcept { return numActive; }

    // Sources whose range is switched by an LFO's Unipolar control.
    std::array<std::array<bool, 4>, kNumVoices> lfoUnipolar {};

private:
    double evaluate (int slot, int voice, const SourceValues&, int n) noexcept;
    bool isBipolar (int source, size_t voice) const noexcept;
    static double applyTo (const ParamDef&, double base, double mod) noexcept;

    struct List { std::array<short, ModPatch::kSlots> slot; int count = 0; void add (int s) noexcept { slot[(size_t) count++] = (short) s; } };
    static constexpr int kMaxAudio = 48;

    std::array<ModConnection, ModPatch::kSlots> slots;
    std::array<double, ModPatch::kSlots> amount {};
    std::array<bool, ModPatch::kSlots> amountTouched {};
    std::array<List, kNumVoices> control;
    List global;
    std::array<std::array<AudioConnection, kMaxAudio>, kNumVoices> audio;
    std::array<int, kNumVoices> audioCount {};
    std::array<std::array<short, VP::count>, kNumVoices> dests {};
    std::array<int, kNumVoices> destCount {};
    std::array<std::array<bool, VP::count>, kNumVoices> modulated {};
    std::array<bool, GP::count> globalModulated {};
    std::array<bool, kNumVoices> needC {};

    std::array<std::array<double, kNumVoices + 1>, ModPatch::kSlots> slewState {};
    std::array<std::array<double, VP::count>, kNumVoices> smoothBase {}, sum {};
    std::array<std::array<double, ModPatch::kSlots>, kNumVoices> audioState {};
    std::array<double, GP::count> globalSum {};
    std::array<bool, kNumVoices> snap {};
    double fs = 48000;
    int numActive = 0;
    bool taps = false;
};
} // namespace qe
