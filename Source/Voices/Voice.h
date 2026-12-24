#pragma once
#include "../Core/Decimator.h"
#include "../Core/Parameters.h"
#include "../Modulation/ModTypes.h"
#include "../Oscillators/OscillatorA.h"
#include "../Oscillators/OscillatorB.h"
#include "../Oscillators/OscillatorC.h"
#include "VoiceEnvelope.h"
#include "VoiceFilter.h"

namespace qe
{
// Performance values that reach a voice from its MIDI channel.
struct Expression { double bend = 0, pressure = 0, slide = 0, wheel = 0; };

// One complete voice: three oscillators, routing, mixer, filter and three envelopes.
class Voice
{
public:
    static constexpr int kMaxBlock = 32;
    using Values = std::array<double, VP::count>;

    void prepare (double baseRate, double maxRate, int index);
    void setOversampling (int factor, const Fft* spectralFft);

    // fresh: reset phases. Otherwise pitch changes in place (mono, unison, same-note repeats).
    void noteOn (int note, int channel, double velocity, bool fresh, bool overlapped, double glideFrom, bool asDrone = false);
    // A drone ignores the amp envelope and glide: the engine supplies pitch and level for every block.
    void setDrone (double pitchNow, double gainNow) { dronePitch = pitchNow; droneTo = gainNow; }
    bool isDrone() const { return drone || (pending.active && pending.drone); }
    // Fraction of a semitone for the next note, and a slide even when Glide Mode is off.
    void setNoteOptions (double offset, bool slide) { noteOffset = offset; forceSlide = slide; }
    // Reads the settings that act at note start. Call before noteOn().
    void latch (const Values&);
    void noteOff() { if (pending.active) pending.released = true; else { gate = false; amp.noteOff(); filt.noteOff(); mod.noteOff(); } }
    void kill();

    void setUnison (double detuneSemis, double pan, double gain) { uniDetune = detuneSemis; uniPan = pan; uniGain = gain; }

    // Renders up to kMaxBlock samples into this voice's own stereo buffer.
    // voices: the whole set, read for cross-voice audio. osPos: running oversampled position.
    void process (const Values&, const std::array<double, GP::count>&, const Expression&, const VoiceMod&, const Voice* voices, int osPos,
                  const Wavetable* user, const SharedTables*, int n);

    // Feedback entering this voice in the next block, or null.
    const double* feedbackOsc = nullptr; const double* feedbackFilter[2] {};

    bool isActive() const { return active; }
    bool isGated() const { return gate || (pending.active && ! pending.released); }
    int  getNote() const { return pending.active ? pending.note : note; }
    int  getChannel() const { return pending.active ? pending.channel : channel; }
    double getLevel() const { return drone ? droneGain : amp.getLevel(); }
    double getPitch() const { return pitch; }
    void setPolyPressure (double p) { polyPressure = p; }

    // Modulation sources, valid at the end of the last block
    unsigned getStartCount() const { return startCount; }
    double getVelocity() const { return velocity; }
    double getPolyPressure() const { return polyPressure; }
    double ampEnv() const { return active ? (drone ? droneGain : amp.modulation()) : 0.0; }
    double filterEnv() const { return active ? filt.modulation() : 0.0; }
    double modEnv() const { return active ? mod.modulation() : 0.0; }
    double tapNow (int i) const { return active ? last[(size_t) i] : 0.0; }   // osc A, B, C, output

    std::array<double, kMaxBlock> outL {}, outR {}, oscOut {};   // oscOut: mixer signal before the filter

private:
    void begin (int note, int channel, double velocity, bool fresh, bool overlapped, double glideFrom, bool asDrone);
    void updateControl (const Values&, const Wavetable*, const SharedTables*, const VoiceMod&, int n);
    void clearTaps() { if (tapsDirty) { for (auto& t : taps) t.fill (0); tapsDirty = false; } last.fill (0); }
    static VoiceEnvelope::Settings envSettings (const Values&, int first);

    struct Pending { bool active = false, released = false, fresh = true, drone = false; int note = 0, channel = 0; double velocity = 0, glideFrom = 0; } pending;

    double fs = 48000, fsOs = 96000;
    int os = 2;
    const Fft* fft = nullptr;

    bool active = false, gate = false, snap = true, liveGrains = false;
    int note = 60, channel = 0;
    double velocity = 1, pitch = 60, targetPitch = 60, glideStep = 0, polyPressure = 0;
    double uniDetune = 0, uniPan = 0, uniGain = 1, stealGain = 1, strikeScale = 1;

    Rng rng;
    OscillatorA oscA;
    OscillatorB oscB;
    OscillatorC oscC;
    VoiceFilter filter;
    VoiceEnvelope amp, filt, mod;
    Decimator dec;
    std::array<Memo, 5> memo; struct Pan { double at = 9, l = 1, r = 1; }; std::array<Pan, 4> pans;

    // Smoothed copies of the continuous parameters, advanced once per sample.
    Values cur {}, inc {};
    struct Mix { double a = 0, b = 0, c = 0, ab = 0, bc = 0, ca = 0, ac = 0; } mix, mixInc;
    OscillatorC::Settings cSet;
    double pitchMod[3] {}, pitchInc[3] {};

    // Oscillator history for other voices, read with a fixed delay of kMaxBlock samples.
    static constexpr int kTapSize = 1024;   // two blocks at 8x
    std::array<std::array<double, kTapSize>, 4> taps {};
    std::array<double, 4> last {};
    std::array<double, AudioTarget::count> slowMod {};   // audio-rate input to per-sample controls
    bool tapsDirty = false;
    unsigned startCount = 0;
    double noteOffset = 0;
    bool forceSlide = false;
    bool drone = false; double dronePitch = 36, droneGain = 0, droneTo = 0;
    double lastA = 0, lastC = 0, bLfo = 0, dcCoef = 0.999, freqC = 100;
    double exprBend = 0, exprPress = 0, exprSlide = 0, exprWheel = 0;
};
} // namespace qe
