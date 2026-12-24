#pragma once
#include "../MIDI/MidiState.h"
#include "../Modulation/ModulationMatrix.h"
#include "../Voices/Voice.h"
#include "../Voices/VoiceAllocator.h"
#include "../Sequencer/StepSequencer.h"
#include "../Arpeggiator/ArpeggiatorEngine.h"
#include "../MasterProcessing/AnalogChain.h"
#include "../MasterProcessing/FeedbackMatrix.h"
#include "../Routing/MasterRouting.h"
#include "../Performance/Generative.h"
#include "../Performance/Harmony.h"
#include "../Performance/Morph.h"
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
    // voiceOuts: 16 channel pointers (left and right of each voice) for voices routed to
    // their own output, or null; those voices then join the main output.
    void process (double* left, double* right, int numSamples, const Event* events, int numEvents, double* const* voiceOuts = nullptr);

    // Message thread: custom scale and chord memory; the two states of the morph.
    void setHarmony (const HarmonyData& h) { harmonyInbox.write (h); }
    void setMorph (const MorphPair& m) { morphInbox->write (m); }
    double morphView() const noexcept { return morphShown.load (std::memory_order_relaxed); }

    // Message thread: order of the master modules.
    void setEffectOrder (const EffectOrder& o) { orderInbox.write (o); }

    // Audio-thread parameter values. The host wrapper refreshes these before process().
    ParamSnapshot params;

    // Message thread. The table must outlive its use; see blockCount().
    void setUserWavetable (const Wavetable* t) noexcept { userTable.store (t, std::memory_order_release); }
    // Message thread: connections and drawn LFO shapes. Lock-free.
    void setModulation (const ModPatch& p) { modInbox.write (p); }
    // Audio thread, before process(): the host's tempo and song position.
    void setTransport (double bpm, double ppq, bool playing) noexcept { clock.setHost (bpm, ppq, playing); }
    void continueTransport() noexcept { clock.continueHost(); }
    void setSequences (const SequencePatch& p) { seqInbox.write (p); }

    // Notes made by the arpeggiator and sequencers in the last process() call.
    static constexpr int kMaxMidiOut = 512;
    const Event* midiOut() const noexcept { return outEvents.data(); }
    int midiOutCount() const noexcept { return numOut; }

    // Recording: notes played on the keyboard, with the step they belong to.
    struct Recorded { int sequence, step, note; float velocity, length; };
    std::atomic<int> recordSequence { -1 };
    bool popRecorded (Recorded&) noexcept;
    int stepView (int seq) const noexcept { return stepShown[(size_t) seq].load (std::memory_order_relaxed); }   // -1 when stopped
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
    void releaseKeyboard (VoiceAllocator::Commands&);
    void apply (const VoiceAllocator::Commands&, double offset = 0);
    void updateQuality();
    void updateSources (int n);
    void setUnisonFor (int voice);
    void runMaster (double* l, double* r, int n);
    void runVoiceEffects (int voice, int n);
    FxTime fxTime (bool sync, int division) const noexcept;
    AnalogChain::Settings analogSettings() const;
    void noteFromKeyboard (const Event&);
    void playNote (bool on, int note, int channel, double velocity, double offset, bool arp);
    VoiceAllocator::Config arpConfig() const;
    void runSequencers();
    int samplesToNextStep (int limit) const;
    void updateOwnership();
    void keyIn (bool on, int note, int channel, double velocity);
    void independentNote (bool on, int note, int channel, double velocity);
    void startVoice (int voice, int note, int channel, double velocity, bool overlapped, double offset);
    void updateDrones (int n);
    void updateMorph (int n);
    void updateHarmony();
    void updateGenerative (int voice);
    double tuned (int note) const noexcept { return tuning.isPlain() ? 0.0 : tuning.pitch (note) - note; }
    int playMode() const { return (int) params.global[GP::gMode]; }
    bool isGenerative (int v) const { return playMode() == 7 && params.voice[(size_t) v][VP::vOn] > 0.5 && params.voice[(size_t) v][VP::sqOn] < 0.5 && ! drones[(size_t) v].owned; }
    int stepDivision (int v) const { return (int) (isGenerative (v) ? params.global[GP::gnDiv] : params.voice[(size_t) v][VP::sqDiv]); }
    double stepBeats (int v) const { return GlobalClock::divisionBeats (stepDivision (v)) * (isGenerative (v) ? Generative::speeds[v & 7] : 1.0); }
    bool stepSynced (int v) const { return isGenerative (v) || params.voice[(size_t) v][VP::sqSync] > 0.5; }
    void sequencerNote (int seq, const StepSequencer::Hit&);
    void emit (bool on, int note, int channel, double velocity);
    StepSequencer::Settings sequencerSettings (int seq) const;
    ArpeggiatorEngine::Settings arpSettings() const;
    double sequencerPosition (int seq) const { return stepSynced (seq) ? (clock.beats() - seqOrigin) / stepBeats (seq) : freePos[(size_t) seq]; }
    double sequencerSpeed (int seq) const { return stepSynced (seq) ? clock.bpm() / 60.0 / fs / stepBeats (seq) : eff[(size_t) seq][VP::sqRate] / fs; }
    double arpPosition() const { return params.global[GP::arSync] > 0.5 ? (clock.beats() - arpOrigin) / GlobalClock::divisionBeats ((int) params.global[GP::arDiv]) : arpFree; }
    double arpSpeed() const { return params.global[GP::arSync] > 0.5 ? clock.bpm() / 60.0 / fs / GlobalClock::divisionBeats ((int) params.global[GP::arDiv]) : effGlobal[GP::arRate] / fs; }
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

    // Effects, routing and feedback
    struct VoiceFxState { EffectUnit slot[2]; double quiet = 1e9; bool running = false; std::array<double, Voice::kMaxBlock> l {}, r {}; };
    std::unique_ptr<std::array<VoiceFxState, kNumVoices>> voiceFx;
    std::array<AnalogChain, 2> analog;
    MasterRack rack;
    std::unique_ptr<MasterRack::Settings> rackSettings;
    FeedbackMatrix feedback;
    FeedbackMatrix::Settings feedbackSettings;
    TripleBuffer<EffectOrder> orderInbox;
    double blockBeat = 0;
    std::array<std::array<std::array<double, 128>, 2>, kNumVoices> crossTap {};   // recent output of each voice, read 32 samples late by the next one
    int crossPos = 0;
    std::array<std::array<double, Voice::kMaxBlock>, 10> bus {};   // five stereo buses, indexed by VoiceChain

    // Harmony, drones, independent voices and morph
    TripleBuffer<HarmonyData> harmonyInbox; HarmonyData harmony; Tuning tuning; int tuningKey = -1;
    struct ChordKey { ChordEngine::Chord chord; }; std::array<ChordKey, 128> chordOf {}; std::array<int, 128> chordUses {};
    struct Strum { int wait = 0, note = 0, channel = 0, key = 0; double velocity = 0; }; std::array<Strum, 64> strums; int numStrums = 0;
    struct DroneVoice { bool owned = false, sounding = false; double fade = 0, level = 0, drift = 0, move = 0, shift = 0, sequence = 0; }; std::array<DroneVoice, kNumVoices> drones; double evolveClock = 0;
    struct Solo { std::array<int, 16> note {}; std::array<double, 16> velocity {}; int count = 0; bool hanging = false; }; std::array<Solo, kNumVoices> solos; std::array<bool, 16> soloPedal {};
    std::array<Sequence, kNumVoices> generated; std::array<long long, kNumVoices> generatedLap {}; std::array<double, kNumVoices> generatedKey {};
    std::unique_ptr<TripleBuffer<MorphPair>> morphInbox = std::make_unique<TripleBuffer<MorphPair>>(); const MorphPair* morph = nullptr;
    std::unique_ptr<ParamSnapshot> hostParams = std::make_unique<ParamSnapshot>(); ModPatch userMods; SequencePatch userSequences; EffectOrder userOrder = defaultOrder();
    bool morphing = false; int morphSide = 0; double morphAt = 0, morphDone = -1, dip = 1; std::atomic<double> morphShown { 0 };

    // Sequencers and arpeggiator
    TripleBuffer<SequencePatch> seqInbox;
    SequencePatch sequences;
    std::array<StepSequencer, kNumVoices> sequencers;
    ArpeggiatorEngine arp;
    std::array<double, kNumVoices> freePos {};
    std::array<bool, kNumVoices> seqActive {};        // running and switched on
    std::array<int, kNumVoices> ownerOf {};           // sequencer that holds this voice, -1 = keyboard
    std::array<int, kNumVoices> playingSeq {};        // sequencer whose note sounds on this voice
    std::array<int, kNumVoices> seqNote {}, seqNoteVoice {};   // sounding note and voice per sequencer; -1 none, 8 allocator
    std::array<int, kNumVoices> lastDiv {}, lastSync {};
    double seqOrigin = 0, arpOrigin = 0, arpFree = 0;
    bool seqRunning = false, arpWasOn = false, arpWasHeld = false;
    int lastArpDiv = -1, lastArpSync = -1;
    unsigned seenJumps = 0;
    int keyShift = 0, heldKeys = 0, blockPos = 0;
    std::array<bool, 128> keyIsDown {};
    std::array<Event, kMaxMidiOut> outEvents;
    int numOut = 0;
    std::array<std::atomic<int>, kNumVoices> stepShown {};

    struct RecordKey { int step = -1; double pos = 0; float velocity = 0; };
    std::array<RecordKey, 128> recordKeys;
    std::array<Recorded, 256> recorded;
    std::atomic<unsigned> recWrite { 0 }, recRead { 0 };
    int recordCursor = 0, lastRecordSeq = -1;
    void record (const Event&);

    std::atomic<const Wavetable*> userTable { nullptr };
    std::atomic<unsigned> blocks { 0 };
    std::array<std::atomic<double>, kNumVoices> meters {};

    double fs = 48000, volume = 1, dcCoef = 0.999, dcX[2] {}, dcY[2] {};
    int os = 0, lastMode = 0;
};
} // namespace qe
