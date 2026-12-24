#pragma once
#include "../MIDI/MidiState.h"
#include "../Modulation/ModulationMatrix.h"
#include "../Voices/Voice.h"
#include "../Voices/VoiceAllocator.h"
#include <atomic>

namespace qe
{
// The complete instrument. Independent of JUCE and of any interface.
// process() never allocates, locks or blocks.
class SynthEngine
{
public:
    SynthEngine();

    void prepare (double sampleRate);   // allocates; not for the audio thread
    void reset();

    // Audio thread. Events must be sorted by offset.
    void process (double* left, double* right, int numSamples, const Event* events, int numEvents);

    // Audio-thread parameter values. The host wrapper refreshes these before process().
    ParamSnapshot params;

    // Message thread. The table must outlive its use; see blockCount().
    void setUserWavetable (const Wavetable* t) noexcept { userTable.store (t, std::memory_order_release); }
    // Message thread: connections and drawn LFO shapes. Lock-free.
    void setModulation (const ModPatch& p) { modInbox.write (p); }
    // Audio thread, before process(): the host's tempo and song position.
    void setTransport (double bpm, double ppq, bool playing) noexcept { clock.setHost (bpm, ppq, playing); }
    unsigned blockCount() const noexcept { return blocks.load (std::memory_order_acquire); }

    int oversampling() const noexcept { return os; }
    double latencySamples() const noexcept { return Decimator::latency (os); }
    static int oversamplingFor (int quality, double sampleRate) noexcept;

    const Voice& voice (int i) const { return voices[(size_t) i]; }
    double voiceMeter (int i) const noexcept { return meters[(size_t) i].load (std::memory_order_relaxed); }
    // Live values for the interface
    float sourceView (int voice, int source) const noexcept { return srcView[(size_t) voice][(size_t) source].load (std::memory_order_relaxed); }
    float paramView (int param) const noexcept { return effView[(size_t) param].load (std::memory_order_relaxed); }   // of the viewed voice
    float globalView (int param) const noexcept { return effGlobalView[(size_t) param].load (std::memory_order_relaxed); }
    double tempoView() const noexcept { return bpmView.load (std::memory_order_relaxed); }
    std::atomic<int> viewedVoice { 0 };

    const ModulationMatrix& modulation() const { return matrix; }
    double sourceValue (int voice, int source) const { return sources[(size_t) voice][(size_t) source]; }
    const std::array<double, VP::count>& effective (int voice) const { return eff[(size_t) voice]; }
    const GlobalClock& getClock() const { return clock; }
    int activeVoices() const { int n = 0; for (auto& v : voices) n += v.isActive(); return n; }

private:
    void handleEvent (const Event&);
    void apply (const VoiceAllocator::Commands&);
    void updateQuality();
    void updateSources (int n);
    void setUnisonFor (int voice);
    VoiceAllocator::Config allocConfig() const;

    std::shared_ptr<const SharedTables> shared;
    std::array<Voice, kNumVoices> voices;
    std::array<Fft, 4> spectralFft;   // one plan per oversampling factor
    VoiceAllocator allocator;
    MidiState midi;
    GlobalClock clock;
    ModulationMatrix matrix;
    TripleBuffer<ModPatch> modInbox;
    std::array<std::array<float, kDrawnPoints>, 4> drawn {};
    std::array<std::array<Lfo, 2>, kNumVoices> lfos;
    std::array<Lfo, 2> globalLfos;
    struct Generators { double randomPos = 0, holdPos = 0, held = 0, noteRandom = 0, follow = 0; uint64_t seed = 1; };
    std::array<Generators, kNumVoices> gens;
    ModulationMatrix::SourceValues sources {};
    std::array<std::array<double, VP::count>, kNumVoices> eff {};
    std::array<double, GP::count> effGlobal {};
    std::array<VoiceMod, kNumVoices> voiceMod;
    std::array<unsigned, kNumVoices> seenStart {};
    struct UnisonSlot { int index = 0, count = 1; };
    std::array<UnisonSlot, kNumVoices> unison;
    Rng modRng;
    int leadVoice = 0, osPos = 0;
    std::array<std::array<std::atomic<float>, ModSrc::count>, kNumVoices> srcView {};
    std::array<std::atomic<float>, VP::count> effView {};
    std::array<std::atomic<float>, GP::count> effGlobalView {};
    std::atomic<double> bpmView { 120 };

    std::atomic<const Wavetable*> userTable { nullptr };
    std::atomic<unsigned> blocks { 0 };
    std::array<std::atomic<double>, kNumVoices> meters {};

    double fs = 48000, volume = 1, dcCoef = 0.999, dcX[2] {}, dcY[2] {};
    int os = 0, lastMode = 0;
};
} // namespace qe
