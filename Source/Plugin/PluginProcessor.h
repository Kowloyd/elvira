#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Core/SynthEngine.h"
#include "Oscillators/WavetableEditing.h"
#include "Performance/Randomizer.h"
#include "Presets/PresetManager.h"

class QexProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    QexProcessor();
    ~QexProcessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { resetRequested = true; }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    bool supportsDoublePrecisionProcessing() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool supportsMPE() const override { return true; }
    double getTailLengthSeconds() const override { return 30.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Current sound"; }   // the presets live in the browser; hosts want a name
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Interface side (message thread)
    juce::RangedAudioParameter* voiceParam (int voice, int index) const { return voicePtr[(size_t) voice][(size_t) index]; }
    juce::RangedAudioParameter* globalParam (int index) const { return globalPtr[(size_t) index]; }
    void loadStarterPatch (int index);
    void loadFactoryPreset (int index);
    PresetManager presets { *this };
    juce::String presetKey;                       // the preset that was loaded last, see PresetManager::Entry::key()
    juce::ValueTree presetState() { return createState (false); }
    juce::ValueTree factoryState (int index);     // a factory preset in the form of a patch file
    void rememberSound();                         // for the way back, see undoRandomize()
    void copyVoiceToAll (int voice);
    juce::String loadUserWavetable (const juce::File&);   // returns an error text, or empty
    bool savePatchFile (const juce::File&);
    bool loadPatchFile (const juce::File&);
    double voiceMeter (int v) const { return engine.voiceMeter (v); }

    // Modulation patch. Edit the copy, then call commitModulation().
    qe::ModPatch mods;
    void commitModulation (bool tellHost = true);
    int modVersion = 0;   // counts changes, so views know when to refresh

    // Sequences: edit the copy, then call commitSequences().
    qe::SequencePatch sequences;
    void commitSequences (bool tellHost = true);
    int seqVersion = 0;
    qe::EffectOrder effectOrder = qe::defaultOrder();
    void commitEffectOrder (bool tellHost = true);
    void setRecording (int sequence);   // -1 stops

    // Custom scale and chord memory: edit the copy, then call commitHarmony().
    qe::HarmonyData harmony;
    juce::String scaleName;
    void commitHarmony (bool tellHost = true);
    juce::String loadScale (const juce::File&);   // Scala .scl; returns an error text, or empty
    void learnChord (bool);                       // collects the next chord played, until all keys are up
    bool isLearningChord() const { return learning; }

    // The sound as one object: all parameters, connections, sequences and the effect order.
    void captureSound (qe::SoundState&) const;
    void applySound (const qe::SoundState&);      // leaves the instrument's own settings alone

    // Morph between two stored sounds
    void storeMorph (int side);                   // 0: A, 1: B
    void recallMorph (int side);
    bool hasMorph (int side) const { return morphStored[(size_t) side]; }
    juce::String morphName (int side) const { return morphNames[(size_t) side]; }

    // Randomize runs on its own thread and is applied when a good result was found.
    unsigned lockedParts = 0;                     // bit per qe::SoundPart
    void randomize (qe::RandomRequest);           // locked parts are taken out here
    bool isRandomizing() const { return randomJob.isThreadRunning(); }
    void undoRandomize();                         // back and forth between the last two sounds
    bool canUndoRandomize() const { return undoSound != nullptr; }
    juce::String randomMessage;
    const qe::SynthEngine& live() const { return engine; }
    void setViewedVoice (int v) { engine.viewedVoice = v; }

    // User wavetable. The editor changes the frames, then calls userTableEdited().
    const qe::WaveEdit::Table& userFrames() const { return frames; }
    void setUserTable (qe::WaveEdit::Table, const juce::String& name);
    bool flushUserTable (bool force = false);     // hands pending edits to the audio thread; false while it is busy
    bool exportUserWavetable (const juce::File&) const;

    // MIDI Learn. A controller drives one control or, for linked voices, the same one of all eight.
    struct MidiTarget { int index = -1; int voice = 0; };   // voice: -1 global, 0 all voices, 1 to 8 one voice
    bool learnMode = false;                       // on: touching a control arms it
    void armMidi (MidiTarget);
    void cancelMidiLearn();
    bool isArmed (int index, int voice) const { return armed.index == index && armed.voice == voice; }
    bool isWaitingForController() const { return armed.index >= 0; }
    int controllerFor (int index, bool global, int voice) const;   // -1: none
    void forgetController (int cc);
    void forgetAllControllers();
    int numControllers() const;
    static bool canLearn (int cc) { return cc >= 0 && cc < 120 && cc != 64; }   // the pedal and channel mode messages keep their job
    double interfaceScale = 1.0;                  // remembered with the project

    juce::String patchName { "Init" };
    juce::String wavetableName;

    // Recent mono output for the interface's scope, written by the audio thread.
    static constexpr int scopeSize = 2048;
    std::array<std::atomic<float>, scopeSize> scope {};
    std::atomic<int> scopePos { 0 };

    juce::MidiKeyboardState keyboardState;

private:
    template <typename T> void render (juce::AudioBuffer<T>&, juce::MidiBuffer&);
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static juce::String voiceId (int voice, int index) { return "v" + juce::String (voice + 1) + "_" + qe::voiceParams[(size_t) index].id; }
    juce::ValueTree createState (bool project);
    void applyState (const juce::ValueTree&, bool project);
    static juce::ValueTree sequencesToTree (const qe::SequencePatch&);
    static qe::SequencePatch sequencesFromTree (const juce::ValueTree&);
    static juce::ValueTree soundToTree (const qe::SoundState&, const juce::Identifier&);
    static void soundFromTree (const juce::ValueTree&, qe::SoundState&);
    static juce::ValueTree harmonyToTree (const qe::HarmonyData&, const juce::String& scaleName);
    static juce::String orderToText (const qe::EffectOrder&);
    static qe::EffectOrder orderFromText (const juce::String&);
    void commitMorph();
    void pollChord();
    void pollMidi();
    void updateTimer();
    void timerCallback() override;
    static juce::ValueTree modsToTree (const qe::ModPatch&);
    static qe::ModPatch modsFromTree (const juce::ValueTree&);

    qe::SynthEngine engine;
    juce::AudioProcessorValueTreeState apvts;
    std::array<std::array<juce::RangedAudioParameter*, qe::VP::count>, qe::kNumVoices> voicePtr {};
    std::array<juce::RangedAudioParameter*, qe::GP::count> globalPtr {};
    std::array<std::array<std::atomic<float>*, qe::VP::count>, qe::kNumVoices> voiceRaw {};
    std::array<std::atomic<float>*, qe::GP::count> globalRaw {};

    std::vector<double> scratchL, scratchR;
    std::array<std::vector<double>, 2 * qe::kNumVoices> voiceScratch;
    std::vector<qe::Event> events;
    juce::MidiBuffer midiOutput;
    std::atomic<bool> resetRequested { false };
    int reportedLatency = -1;

    struct LatencyUpdate final : juce::AsyncUpdater
    {
        explicit LatencyUpdate (QexProcessor& p) : owner (p) {}
        void handleAsyncUpdate() override { owner.setLatencySamples (value.load()); }
        QexProcessor& owner; std::atomic<int> value { 0 };
    } latencyUpdate { *this };

    std::unique_ptr<qe::MorphPair> morph = std::make_unique<qe::MorphPair>();
    std::array<bool, 2> morphStored {}; std::array<juce::String, 2> morphNames;
    std::unique_ptr<qe::SoundState> undoSound; juce::String undoName;
    bool learning = false; std::array<bool, 128> learned {};

    struct RandomJob final : juce::Thread, juce::AsyncUpdater
    {
        explicit RandomJob (QexProcessor& p) : juce::Thread ("Randomize"), owner (p) {}
        void run() override { result = qe::randomizeSound (*sound, harmony, request, &stop); if (! stop) triggerAsyncUpdate(); }
        void handleAsyncUpdate() override { owner.randomizeFinished(); }
        QexProcessor& owner; std::unique_ptr<qe::SoundState> sound; qe::HarmonyData harmony; qe::RandomRequest request; qe::RandomResult result; std::atomic<bool> stop { false };
    } randomJob { *this };
    void randomizeFinished();

    // The table in use, plus replaced ones kept until the audio thread has moved on.
    struct Retired { std::shared_ptr<qe::Wavetable> table; unsigned atBlock; };
    std::shared_ptr<qe::Wavetable> userTable;
    std::vector<Retired> retired;
    qe::WaveEdit::Table frames; bool framesDirty = false;

    std::array<std::atomic<int>, 128> ccIn;       // newest value per controller from the audio thread, -1: nothing new
    std::array<MidiTarget, 128> ccMap {}; std::array<int, 128> ccIdle {};   // ticks since the last movement, 0: at rest
    MidiTarget armed;
    template <typename F> void eachTarget (const MidiTarget& t, F f) { if (t.index < 0) return; if (t.voice < 0) f (globalParam (t.index)); else for (int v = 0; v < qe::kNumVoices; ++v) if (t.voice == 0 || t.voice == v + 1) f (voiceParam (v, t.index)); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (QexProcessor)
};
