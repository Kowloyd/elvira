#include "SynthEngine.h"

namespace qe
{
SynthEngine::SynthEngine() : shared (SharedTables::get()) {}

int SynthEngine::oversamplingFor (int quality, double sampleRate) noexcept
{
    int f = 1 << std::clamp (quality, 0, 3);
    // Above 384 kHz more oversampling costs CPU without audible benefit.
    while (f > 1 && sampleRate * f > 385000.0) f >>= 1;
    return f;
}

void SynthEngine::prepare (double sampleRate)
{
    fs = sampleRate;
    const double maxRate = fs * oversamplingFor (3, fs);
    for (int i = 0; i < 4; ++i)
        if (fs * (1 << i) <= maxRate + 1) spectralFft[(size_t) i].setSize (SpectralEngine::frameSize (fs * (1 << i)));
    for (int v = 0; v < kNumVoices; ++v) voices[(size_t) v].prepare (fs, maxRate, v);
    dcCoef = 1.0 - kTwoPi * 5.0 / fs;
    volume = std::pow (10.0, params.global[GP::gVolume] / 20.0);
    os = 0;
    updateQuality();
    clock.prepare (fs);
    if (! voiceFx) { voiceFx = std::make_unique<std::array<VoiceFxState, kNumVoices>>(); rackSettings = std::make_unique<MasterRack::Settings>(); }
    for (int v = 0; v < kNumVoices; ++v) for (int k = 0; k < 2; ++k) (*voiceFx)[(size_t) v].slot[k].prepare (fs, v * 2 + k);
    for (auto& a : analog) a.prepare (fs);
    rack.prepare (fs);
    feedback.prepare (fs);
    matrix.prepare (fs);
    for (size_t v = 0; v < kNumVoices; ++v)
    {
        lfos[v][0].setSeed (101 + v * 17); lfos[v][1].setSeed (907 + v * 31); gens[v].seed = 5003 + v * 13;
    }
    globalLfos[0].setSeed (71); globalLfos[1].setSeed (73);
    eff = params.voice; effGlobal = params.global;
    reset();
}

void SynthEngine::reset()
{
    for (auto& v : voices) v.kill();
    allocator.reset(); midi.reset();
    dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0;
    clock.reset(); matrix.reset();
    if (voiceFx) for (auto& f : *voiceFx) { for (auto& s : f.slot) s.reset(); f.quiet = 1e9; f.running = false; f.l.fill (0); f.r.fill (0); }
    for (auto& a : analog) a.reset();
    if (voiceFx) { rack.clear(); feedback.clear(); }
    for (auto& t : crossTap) for (auto& c : t) c.fill (0);
    for (auto& s : sources) s.fill (0);
    for (auto& l : lfos) for (auto& x : l) x.reset();
    for (auto& l : globalLfos) l.reset();
    for (size_t v = 0; v < kNumVoices; ++v) seenStart[v] = voices[v].getStartCount();
    osPos = 0;
    for (size_t v = 0; v < kNumVoices; ++v)
    {
        sequencers[v].setSeed (3001 + v * 97); sequencers[v].stop();
        ownerOf[v] = playingSeq[v] = seqNote[v] = seqNoteVoice[v] = -1; lastDiv[v] = lastSync[v] = -1; stepShown[v] = -1; freePos[v] = 0;
    }
    seqActive.fill (false); seqRunning = arpWasOn = false; arp.reset(); keyIsDown.fill (false); heldKeys = keyShift = 0; numOut = 0;
}

void SynthEngine::updateQuality()
{
    const int f = oversamplingFor ((int) params.global[GP::gQuality], fs);
    if (f == os) return;
    os = f;
    const size_t plan = f == 8 ? 3 : f == 4 ? 2 : f == 2 ? 1 : 0;
    for (auto& v : voices) v.setOversampling (f, &spectralFft[plan]);
}

VoiceAllocator::Config SynthEngine::allocConfig() const
{
    VoiceAllocator::Config c;
    c.mode = (int) params.global[GP::gMode]; c.voices = (int) params.global[GP::gPoly];
    c.steal = (int) params.global[GP::gSteal]; c.priority = (int) params.global[GP::gPriority];
    for (size_t v = 0; v < kNumVoices; ++v) c.enabled[v] = params.voice[v][VP::vOn] > 0.5 && ownerOf[v] < 0;
    return c;
}

void SynthEngine::apply (const VoiceAllocator::Commands& cmds, double offset)
{
    for (int i = 0; i < cmds.count; ++i)
    {
        const auto& c = cmds.list[(size_t) i];
        auto& v = voices[(size_t) c.voice];
        if (c.type == VoiceAllocator::Command::Release) { v.noteOff(); continue; }
        unison[(size_t) c.voice] = { c.uniIndex, c.uniCount };
        leadVoice = c.voice;
        auto start = params.voice[(size_t) c.voice];
        for (int p : { VP::glide, VP::aRand, VP::rExcite, VP::aeVel, VP::feVel, VP::meVel })   // read only at note start
            if (matrix.isModulated (c.voice, p)) start[(size_t) p] = eff[(size_t) c.voice][(size_t) p];
        v.latch (start);
        v.setNoteOptions (offset, false);
        v.noteOn (c.note, c.channel, c.velocity, c.fresh, c.overlapped, c.glideFrom);
    }
}

// Runs every block, so unison detune and spread react while notes are held.
void SynthEngine::setUnisonFor (int voice)
{
    const auto u = unison[(size_t) voice];
    if (u.count < 2) { voices[(size_t) voice].setUnison (0, 0, 1); return; }
    const double x = 2.0 * u.index / (u.count - 1) - 1.0;    // -1..1 across the stack
    const double side = (u.index & 1) ? 1.0 : -1.0;          // alternate sides
    voices[(size_t) voice].setUnison (x * effGlobal[GP::gUniDet] * 0.01, side * std::abs (x) * effGlobal[GP::gUniSpread], 1.0 / std::sqrt ((double) u.count));
}

// Calculates every modulation source at the end of a block, for use in the next one.
void SynthEngine::updateSources (int n)
{
    const double dt = n / fs;
    const bool mpe = params.global[GP::gMpe] > 0.5;
    double g[2];
    for (size_t k = 0; k < 2; ++k)
    {
        const int first = k == 0 ? GP::gl1Wave : GP::gl2Wave, rate = first + Lfo::PRate;
        const bool rm = matrix.isGlobalModulated (rate);
        globalLfos[k].rateScale = rm ? effGlobal[(size_t) rate] / params.global[(size_t) rate] : 1.0;
        g[k] = globalLfos[k].process (effGlobal.data() + first, rm, clock, drawn[2 + k].data(), n, fs);
    }
    const double beatPhase = wrap01 (clock.beats());

    for (size_t v = 0; v < kNumVoices; ++v)
    {
        auto& s = sources[v]; auto& gen = gens[v]; const auto& p = eff[v]; const auto& vc = voices[v];
        for (size_t k = 0; k < 2; ++k)
        {
            const int first = k == 0 ? VP::l1Wave : VP::l2Wave, rate = first + Lfo::PRate;
            const bool rm = matrix.isModulated ((int) v, rate);
            lfos[v][k].rateScale = rm ? p[(size_t) rate] / params.voice[v][(size_t) rate] : 1.0;
            s[ModSrc::Lfo1 + k] = lfos[v][k].process (p.data() + first, rm, clock, drawn[k].data(), n, fs);
            matrix.lfoUnipolar[v][k] = p[(size_t) (first + Lfo::PUni)] > 0.5;
            s[ModSrc::GLfo1 + k] = g[k];
            matrix.lfoUnipolar[v][2 + k] = effGlobal[k == 0 ? GP::gl1Uni : GP::gl2Uni] > 0.5;
        }
        s[ModSrc::AmpEnv] = vc.ampEnv(); s[ModSrc::FilterEnv] = vc.filterEnv(); s[ModSrc::ModEnv] = vc.modEnv();
        for (size_t k = 0; k < 4; ++k) s[ModSrc::OscA + k] = clamp (vc.tapNow ((int) k), -1.0, 1.0);

        // Random walk between held values; Smoothness sets how much of each step is a glide.
        gen.randomPos += p[VP::rndRate] * dt;
        {
            const double c = std::floor (gen.randomPos), t = gen.randomPos - c, w = p[VP::rndSmooth];
            const double x = w > 0 ? clamp (t / w, 0.0, 1.0) : 1.0;
            s[ModSrc::Random] = lerp (hashRandom ((long long) c - 1, gen.seed), hashRandom ((long long) c, gen.seed), 0.5 - 0.5 * std::cos (kPi * x));
        }
        gen.holdPos += p[VP::shRate] * dt;
        if (gen.holdPos >= 1.0)
        {
            gen.holdPos -= std::floor (gen.holdPos);
            static constexpr int map[8] = { 0, ModSrc::Lfo1, ModSrc::Lfo2, ModSrc::ModEnv, ModSrc::OscA, ModSrc::OscB, ModSrc::OscC, ModSrc::VoiceOut };
            const int in = (int) p[VP::shSource];
            gen.held = in == 0 ? modRng.bi() : s[(size_t) map[in]];
        }
        s[ModSrc::SampleHold] = gen.held;
        s[ModSrc::NoteRandom] = gen.noteRandom;

        double peak = 0;
        if (vc.isActive()) for (int i = 0; i < n; ++i) peak = std::max (peak, std::abs (vc.outL[(size_t) i] + vc.outR[(size_t) i]) * 0.5);
        gen.follow += (std::min (peak, 1.0) - gen.follow) * (1.0 - std::exp (-dt / (peak > gen.follow ? p[VP::folAttack] : p[VP::folRelease])));
        s[ModSrc::Follower] = gen.follow;

        const auto& own = midi.raw (vc.getChannel()); const auto& ch = mpe ? midi.raw (0) : own;
        s[ModSrc::Velocity] = vc.getVelocity();
        s[ModSrc::KeyTrack] = clamp ((vc.getPitch() - 60.0) / 60.0, -1.0, 1.0);
        s[ModSrc::Aftertouch] = std::max (ch.pressure, vc.getPolyPressure());
        s[ModSrc::PitchBend] = ch.bend; s[ModSrc::ModWheel] = ch.wheel;
        s[ModSrc::MpePressure] = mpe ? own.pressure : 0; s[ModSrc::MpeSlide] = mpe ? own.slide : 0; s[ModSrc::MpePitch] = mpe ? own.bend : 0;
        s[ModSrc::Clock] = beatPhase;
        for (size_t k = 0; k < 4; ++k) s[ModSrc::Macro1 + k] = params.global[GP::gMacro1 + k];
    }
}

void SynthEngine::handleEvent (const Event& e)
{
    VoiceAllocator::Commands cmds;
    const auto cfg = allocConfig();
    switch (e.type)
    {
        case Event::NoteOn:
        case Event::NoteOff:  noteFromKeyboard (e); return;
        case Event::AllOff:   allocator.allNotesOff (cmds); arp.clearKeys(); keyIsDown.fill (false); heldKeys = 0; break;
        case Event::ClockTick:     clock.midiTick(); return;
        case Event::ClockStart:    clock.midiStart(); return;
        case Event::ClockContinue: clock.midiContinue(); return;
        case Event::ClockStop:     clock.midiStop(); return;
        case Event::PolyPressure:
            for (auto& v : voices) if (v.isActive() && v.getNote() == e.number && v.getChannel() == e.channel) v.setPolyPressure (e.value);
            break;
        case Event::Controller:
            if (e.number == 64)
            {
                if (cfg.mode == VoiceAllocator::Poly && params.global[GP::gMpe] > 0.5 && e.channel == 0)
                    for (int ch = 0; ch < 16; ++ch) allocator.sustain (ch, e.value >= 0.5, cfg, cmds);   // MPE master pedal
                else allocator.sustain (e.channel, e.value >= 0.5, cfg, cmds);
            }
            else if (e.number == 120 || e.number == 123) { allocator.allNotesOff (cmds); arp.clearKeys(); keyIsDown.fill (false); heldKeys = 0; }
            [[fallthrough]];
        default: midi.handle (e); break;
    }
    apply (cmds);
}

//==============================================================================
void SynthEngine::emit (bool on, int note, int channel, double velocity)
{
    if (numOut < kMaxMidiOut) outEvents[(size_t) numOut++] = { on ? Event::NoteOn : Event::NoteOff, blockPos, channel, note, velocity };
}

VoiceAllocator::Config SynthEngine::arpConfig() const
{
    auto c = allocConfig();
    for (size_t v = 0; v < kNumVoices; ++v) c.enabled[v] = c.enabled[v] && params.voice[v][VP::vArp] > 0.5;
    return c;
}

void SynthEngine::playNote (bool on, int note, int channel, double velocity, double offset, bool fromArp)
{
    VoiceAllocator::Commands cmds;
    const auto cfg = fromArp ? arpConfig() : allocConfig();
    if (on)
    {
        std::array<VoiceAllocator::VoiceInfo, kNumVoices> info;
        for (size_t v = 0; v < kNumVoices; ++v) info[v] = { voices[v].isActive(), voices[v].getLevel() };
        allocator.noteOn (note, channel, velocity, cfg, info, cmds);
    }
    else allocator.noteOff (note, channel, cfg, cmds);
    apply (cmds, offset);
}

void SynthEngine::noteFromKeyboard (const Event& e)
{
    const bool on = e.type == Event::NoteOn;
    auto& down = keyIsDown[(size_t) e.number];
    if (on && ! down) { down = true; ++heldKeys; } else if (! on && down) { down = false; --heldKeys; }
    if (on) keyShift = e.number - 60;
    record (e);

    if (params.global[GP::arOn] > 0.5)
    {
        const auto s = arpSettings();
        if (! on) { arp.keyUp (e.number, s); return; }
        // Without a running transport the pattern starts with the key, not on a hidden grid.
        if (arp.keyDown (e.number, e.channel, e.value, s) && ! (clock.isRunning() && params.global[GP::arSync] > 0.5)) { arpOrigin = clock.beats(); arpFree = 0; arp.locate (0, s); }
        else if (clock.isRunning()) arpOrigin = 0;
        return;
    }
    // Keys that only steer sequencers make no sound of their own.
    bool steering = false;
    for (size_t v = 0; v < kNumVoices; ++v) steering |= seqActive[v] && params.voice[v][VP::sqKeys] > 0.5;
    if (on && steering) return;
    playNote (on, e.number, e.channel, e.value, 0, false);
}

StepSequencer::Settings SynthEngine::sequencerSettings (int i) const
{
    const auto& p = params.voice[(size_t) i]; const auto& m = eff[(size_t) i];
    StepSequencer::Settings s;
    s.mode = (int) p[VP::sqMode]; s.length = (int) p[VP::sqLength]; s.repeat = (int) p[VP::sqRepeat]; s.pulses = (int) p[VP::sqPulses]; s.rotate = (int) p[VP::sqRotate];
    s.transpose = (int) p[VP::sqTrans] + (p[VP::sqKeys] > 0.5 ? keyShift : 0);
    s.swing = m[VP::sqSwing]; s.skip = m[VP::sqSkip]; s.variation = m[VP::sqVar]; s.gate = m[VP::sqGate];
    s.probability = p[VP::sqKeys] > 1.5 && heldKeys == 0 ? 0.0 : m[VP::sqProb];
    return s;
}

ArpeggiatorEngine::Settings SynthEngine::arpSettings() const
{
    const auto& p = params.global; const auto& m = effGlobal;
    ArpeggiatorEngine::Settings s;
    s.mode = (int) p[GP::arMode]; s.octaves = (int) p[GP::arOct]; s.ratchet = (int) p[GP::arRatchet]; s.repeat = (int) p[GP::arRepeat]; s.accentEvery = (int) p[GP::arAccent];
    s.transpose = (int) p[GP::arTrans] + ((int) p[GP::arSeq] == 1 && seqActive[0] ? (int) std::lround (sources[0][ModSrc::SeqNote] * 60.0) : 0);
    s.backward = p[GP::arBack] > 0.5; s.hold = p[GP::arHold] > 0.5; s.latch = p[GP::arLatch] > 0.5;
    s.gate = m[GP::arGate]; s.swing = m[GP::arSwing]; s.velocity = m[GP::arVel]; s.probability = m[GP::arProb];
    return s;
}

// Sequencers reserve the voices they play, so the keyboard never steals them.
void SynthEngine::updateOwnership()
{
    for (int v = 0; v < kNumVoices; ++v)
    {
        int owner = -1;
        for (int s = 0; s < kNumVoices; ++s)
        {
            if (! seqActive[(size_t) s]) continue;
            const int t = (int) params.voice[(size_t) s][VP::sqTarget];
            if ((t == 0 ? s : t - 1) == v && t != 9) owner = s;
        }
        if ((owner >= 0) != (ownerOf[(size_t) v] >= 0)) { allocator.forget (v); voices[(size_t) v].noteOff(); playingSeq[(size_t) v] = -1; }
        ownerOf[(size_t) v] = owner;
    }
}

void SynthEngine::sequencerNote (int seq, const StepSequencer::Hit& h)
{
    auto& src = sources[(size_t) seq];
    const bool toMidi = params.global[GP::gMidiOut] > 1.5;
    auto& sounding = seqNote[(size_t) seq]; auto& where = seqNoteVoice[(size_t) seq];

    // End the note before. A slide keeps the voice sounding instead.
    auto finish = [&] (bool keepVoice)
    {
        if (sounding < 0) return;
        if (toMidi) emit (false, sounding, seq, 0);
        if (where == 8) playNote (false, sounding, 0, 0, 0, false);
        else if (! keepVoice && where >= 0 && playingSeq[(size_t) where] == seq) { voices[(size_t) where].noteOff(); playingSeq[(size_t) where] = -1; }
        sounding = -1;
    };
    if (! h.on) { finish (false); src[ModSrc::SeqGate] = 0; return; }

    const int t = (int) params.voice[(size_t) seq][VP::sqTarget];
    const int v = t == 0 ? seq : t - 1;
    const bool slide = h.glide && sounding >= 0 && where == v && t != 9;
    finish (slide);
    src[ModSrc::SeqGate] = 1; src[ModSrc::SeqAccent] = h.accent ? 1 : 0;
    if (toMidi) emit (true, h.note, seq, h.velocity);
    sounding = h.note;
    if (t == 9) { where = 8; playNote (true, h.note, 0, h.velocity, h.pitch, false); return; }
    where = v;
    if (params.voice[(size_t) v][VP::vOn] < 0.5) return;
    auto& vc = voices[(size_t) v];
    unison[(size_t) v] = { 0, 1 }; leadVoice = v; playingSeq[(size_t) v] = seq;
    auto start = params.voice[(size_t) v];
    for (int p : { VP::glide, VP::aRand, VP::rExcite, VP::aeVel, VP::feVel, VP::meVel }) if (matrix.isModulated (v, p)) start[(size_t) p] = eff[(size_t) v][(size_t) p];
    vc.latch (start);
    vc.setNoteOptions (h.pitch, slide);
    vc.noteOn (h.note, 0, h.velocity, ! vc.isActive(), slide, vc.getPitch());
}

void SynthEngine::runSequencers()
{
    const bool run = params.global[GP::gPlay] > 0.5 || (params.global[GP::gFollow] > 0.5 && clock.isRunning());
    const bool jumped = clock.jumps() != seenJumps;
    seenJumps = clock.jumps();
    if (run && (! seqRunning || jumped))
    {
        // With a transport, step 1 lies at song start. Without one, it is now.
        seqOrigin = clock.isRunning() ? 0.0 : clock.beats();
        freePos.fill (0);
    }
    bool changed = false;
    for (size_t i = 0; i < kNumVoices; ++i)
    {
        const bool on = run && params.voice[i][VP::sqOn] > 0.5;
        const int div = (int) params.voice[i][VP::sqDiv], sync = (int) params.voice[i][VP::sqSync];
        if (on && (! seqActive[i] || jumped || ! seqRunning || div != lastDiv[i] || sync != lastSync[i]))
        {
            if (! seqActive[i] && params.voice[i][VP::sqSync] < 0.5) freePos[i] = 0;
            sequencers[i].locate (sequencerPosition ((int) i), sequencerSettings ((int) i));
            StepSequencer::Hit end; sequencerNote ((int) i, end);
        }
        if (! on && seqActive[i])
        {
            StepSequencer::Hit end; sequencerNote ((int) i, end); sequencers[i].stop();
            sources[i][ModSrc::SeqMod] = sources[i][ModSrc::SeqNote] = sources[i][ModSrc::SeqAccent] = 0;
        }
        changed |= on != seqActive[i];
        seqActive[i] = on; lastDiv[i] = div; lastSync[i] = sync;
        stepShown[i].store (on ? sequencers[i].currentStep() : -1, std::memory_order_relaxed);
    }
    seqRunning = run;
    updateOwnership();

    const bool arpOn = params.global[GP::arOn] > 0.5, arpFollows = (int) params.global[GP::arSeq] == 2 && seqActive[0];
    const bool held = params.global[GP::arHold] > 0.5 || params.global[GP::arLatch] > 0.5;
    auto arpOut = [this] (const ArpeggiatorEngine::Out& o) { playNote (o.on, o.note, o.channel, o.velocity, 0, true); if (params.global[GP::gMidiOut] > 0.5) emit (o.on, o.note, o.channel, o.velocity); };
    if (arpWasHeld && ! held) arp.dropReleased();
    arpWasHeld = held;
    if (arpOn)   // before the sequencers, which may start arpeggio steps
    {
        const auto s = arpSettings();
        const int div = (int) params.global[GP::arDiv], sync = (int) params.global[GP::arSync];
        if (jumped || div != lastArpDiv || sync != lastArpSync)
        {
            arp.silence (arpOut);
            if (clock.isRunning()) arpOrigin = 0;
            arp.locate (arpPosition(), s); lastArpDiv = div; lastArpSync = sync;
        }
    }

    for (int i = 0; i < kNumVoices; ++i)
    {
        if (! seqActive[(size_t) i]) continue;
        const auto s = sequencerSettings (i);
        sequencers[(size_t) i].run (sequencerPosition (i), s, sequences.seq[(size_t) i],
            [&] (const StepSequencer::Hit& h)
            {
                sequencerNote (i, h);
                if (i == 0 && h.on && arpOn && arpFollows) arp.step (arpPosition(), 1.0, arpSettings());
            },
            [&] (const StepSequencer::Resolved& r)
            {
                if (r.sends) sources[(size_t) i][ModSrc::SeqMod] = r.data->mod;
                if (r.plays) sources[(size_t) i][ModSrc::SeqNote] = clamp ((r.note - 60) / 60.0, -1.0, 1.0);
                else if (r.sends) sources[(size_t) i][ModSrc::SeqAccent] = 0;
            });
        stepShown[(size_t) i].store (sequencers[(size_t) i].currentStep(), std::memory_order_relaxed);
    }

    if (arpOn)
    {
        const auto s = arpSettings();
        if (! arp.hasKeys()) arp.locate (arpPosition() + 1e-6, s);   // the grid passes while nothing is held
        arp.run (arpPosition(), s, ! arpFollows, arpOut);
    }
}

int SynthEngine::samplesToNextStep (int limit) const
{
    auto wait = [&limit] (double distance, double speed) { if (speed > 0 && distance < limit * speed) limit = std::max (1, (int) std::ceil (distance / speed - 1e-6)); };
    for (int i = 0; i < kNumVoices; ++i)
        if (seqActive[(size_t) i]) wait (sequencers[(size_t) i].nextTime (sequencerSettings (i)) - sequencerPosition (i), sequencerSpeed (i));
    if (arpWasOn) wait (arp.nextTime (arpSettings(), ! ((int) params.global[GP::arSeq] == 2 && seqActive[0])) - arpPosition(), arpSpeed());
    return limit;
}

// Running: a key is stored at the nearest step. Stopped: each key fills the next step.
void SynthEngine::record (const Event& e)
{
    const int s = recordSequence.load (std::memory_order_relaxed);
    if (s != lastRecordSeq) { lastRecordSeq = s; recordCursor = 0; for (auto& k : recordKeys) k.step = -1; }
    if (s < 0 || s >= kNumVoices) return;
    auto push = [this] (const Recorded& r)
    {
        const unsigned w = recWrite.load (std::memory_order_relaxed);
        if (w - recRead.load (std::memory_order_acquire) >= recorded.size()) return;
        recorded[w % recorded.size()] = r; recWrite.store (w + 1, std::memory_order_release);
    };
    auto& k = recordKeys[(size_t) e.number];
    const int length = (int) params.voice[(size_t) s][VP::sqLength];
    const bool running = seqActive[(size_t) s];
    if (e.type == Event::NoteOn)
    {
        k.velocity = (float) e.value; k.pos = running ? sequencerPosition (s) : 0;
        if (running)
        {
            const long long n = (long long) std::floor (k.pos + 0.5) / std::max (1, (int) params.voice[(size_t) s][VP::sqRepeat]);
            k.step = StepSequencer::order (n, (int) params.voice[(size_t) s][VP::sqMode] == StepSequencer::Random ? 0 : (int) params.voice[(size_t) s][VP::sqMode], length, 0);
        }
        else { k.step = recordCursor; recordCursor = (recordCursor + 1) % length; }
        push ({ s, k.step, e.number, k.velocity, 0.6f });
    }
    else if (k.step >= 0)
    {
        if (running) push ({ s, k.step, e.number, k.velocity, (float) clamp (sequencerPosition (s) - k.pos, 0.05, 1.0) });
        k.step = -1;
    }
}

bool SynthEngine::popRecorded (Recorded& r) noexcept
{
    const unsigned i = recRead.load (std::memory_order_relaxed);
    if (i == recWrite.load (std::memory_order_acquire)) return false;
    r = recorded[i % recorded.size()]; recRead.store (i + 1, std::memory_order_release);
    return true;
}

//==============================================================================
FxTime SynthEngine::fxTime (bool sync, int division) const noexcept
{
    FxTime t; t.fs = fs; t.sync = sync; t.divisionBeats = GlobalClock::divisionBeats (division); t.divisionSeconds = t.divisionBeats * 60.0 / clock.bpm(); t.beats = blockBeat;
    return t;
}

static double gainOf (double db) noexcept { return db == 0.0 ? 1.0 : std::pow (10.0, db / 20.0); }

// Runs the two effect slots of a voice. They keep sounding after the voice has ended.
void SynthEngine::runVoiceEffects (int v, int n)
{
    auto& f = (*voiceFx)[(size_t) v]; auto& vc = voices[(size_t) v]; const auto& p = eff[(size_t) v]; const auto& raw = params.voice[(size_t) v];
    FxSettings s[2];
    for (int k = 0; k < 2; ++k) s[k].type = (int) raw[(size_t) (k ? VP::x2Type : VP::x1Type)];
    double fbL[Voice::kMaxBlock], fbR[Voice::kMaxBlock]; const bool fb = feedback.read (FeedbackMatrix::ToVoiceFx, v, fbL, fbR);
    const bool cross = (int) params.global[GP::gRoute] == RoutingMode::CrossVoice;

    if (vc.isActive()) { f.running = true; f.quiet = 0; }
    const bool plain = f.slot[0].isIdle (s[0]) && f.slot[1].isIdle (s[1]) && ! fb && ! cross;
    if (plain) { f.running = vc.isActive(); return; }   // the voice's own buffer is used directly
    if (! f.running && ! fb && ! cross) return;

    double inL[Voice::kMaxBlock], inR[Voice::kMaxBlock], peak = 0;
    for (int i = 0; i < n; ++i) { inL[i] = vc.isActive() || f.running ? vc.outL[(size_t) i] : 0; inR[i] = vc.isActive() || f.running ? vc.outR[(size_t) i] : 0; if (fb) { inL[i] += fbL[i]; inR[i] += fbR[i]; } }
    if (cross)
    {
        // Each voice also receives the processed sound of the voice before it.
        const auto& from = crossTap[(size_t) ((v + kNumVoices - 1) % kNumVoices)]; const double a = effGlobal[GP::gCross] * 0.9;
        for (int i = 0; i < n; ++i) { const size_t k = (size_t) ((crossPos + i - Voice::kMaxBlock) & 127); inL[i] += a * softSat (from[0][k]); inR[i] += a * softSat (from[1][k]); }
    }
    for (int k = 0; k < 2; ++k)
    {
        if (f.slot[k].isIdle (s[k])) continue;
        const size_t b = (size_t) (k ? VP::x2Type : VP::x1Type);
        for (size_t i = 0; i < 4; ++i) s[k].p[i] = p[b + 1 + i];
        s[k].mix = p[b + 5]; s[k].in = gainOf (p[b + 6]); s[k].out = gainOf (p[b + 7]); s[k].bypass = raw[b + 8] > 0.5; s[k].time = fxTime (raw[b + 9] > 0.5, (int) raw[b + 10]);
    }
    if (raw[VP::xRoute] > 0.5 && ! f.slot[0].isIdle (s[0]) && ! f.slot[1].isIdle (s[1]))
    {
        double l2[Voice::kMaxBlock], r2[Voice::kMaxBlock]; std::copy (inL, inL + n, l2); std::copy (inR, inR + n, r2);
        f.slot[0].process (s[0], inL, inR, n); f.slot[1].process (s[1], l2, r2, n);
        for (int i = 0; i < n; ++i) { inL[i] = 0.5 * (inL[i] + l2[i]); inR[i] = 0.5 * (inR[i] + r2[i]); }
    }
    else for (int k = 0; k < 2; ++k) f.slot[k].process (s[k], inL, inR, n);

    for (int i = 0; i < n; ++i)
    {
        if (! std::isfinite (inL[i] + inR[i])) { for (auto& e : f.slot) e.reset(); std::fill (inL, inL + n, 0.0); std::fill (inR, inR + n, 0.0); break; }
        inL[i] = clamp (inL[i], -16.0, 16.0); inR[i] = clamp (inR[i], -16.0, 16.0); peak = std::max ({ peak, std::abs (inL[i]), std::abs (inR[i]) });
    }
    f.quiet = peak > 1e-5 || vc.isActive() || fb || cross ? 0 : f.quiet + n;
    f.running = f.quiet < 4.6 * fs;   // longer than the longest pause between two echoes
    std::copy (inL, inL + n, f.l.begin()); std::copy (inR, inR + n, f.r.begin());
    if (cross) for (int i = 0; i < n; ++i) { const size_t k = (size_t) ((crossPos + i) & 127); crossTap[(size_t) v][0][k] = inL[i]; crossTap[(size_t) v][1][k] = inR[i]; }
}

AnalogChain::Settings SynthEngine::analogSettings() const
{
    const auto& p = effGlobal; const auto& raw = params.global; AnalogChain::Settings s;
    s.tubeOn = raw[GP::tbOn] > 0.5; s.distOn = raw[GP::dsOn] > 0.5; s.filterOn = raw[GP::mfOn] > 0.5;
    s.tubeType = (int) raw[GP::tbType]; s.distMode = (int) raw[GP::dsMode]; s.filterMode = (int) raw[GP::mfMode]; s.filterSides = (int) raw[GP::mfSides];
    s.tubeIn = gainOf (p[GP::tbIn]); s.tubeDrive = p[GP::tbDrive]; s.tubeBias = p[GP::tbBias]; s.tubeHarm = p[GP::tbHarm]; s.tubeAsym = p[GP::tbAsym]; s.tubeSag = p[GP::tbSag]; s.tubeOut = gainOf (p[GP::tbOut]); s.tubeMix = p[GP::tbMix];
    s.distDrive = p[GP::dsDrive]; s.distTone = p[GP::dsTone]; s.distSpread = p[GP::dsSpread]; s.distOut = gainOf (p[GP::dsOut]); s.distMix = p[GP::dsMix];
    s.cutoff = p[GP::mfCut]; s.reso = p[GP::mfRes]; s.filterDrive = p[GP::mfDrive]; s.spread = p[GP::mfSpread]; s.modulation = p[GP::mfMod] * 4.0 * sources[0][ModSrc::GLfo1];
    return s;
}

// Buses in, main output out. With nothing switched on this only adds the buses.
void SynthEngine::runMaster (double* l, double* r, int n)
{
    auto L = [this] (int b) { return bus[(size_t) (2 * b)].data(); }; auto R = [this] (int b) { return bus[(size_t) (2 * b + 1)].data(); };
    const auto s = analogSettings();
    analog[0].process (s, L (VoiceChain::Full), R (VoiceChain::Full), n);
    analog[1].process (s, L (VoiceChain::AnalogOnly), R (VoiceChain::AnalogOnly), n);

    double x[2][Voice::kMaxBlock], fb[2][Voice::kMaxBlock], fbD[2][Voice::kMaxBlock], fbG[2][Voice::kMaxBlock], outD[2][Voice::kMaxBlock], outG[2][Voice::kMaxBlock];
    for (int i = 0; i < n; ++i) { x[0][i] = L (0)[i] + L (1)[i]; x[1][i] = R (0)[i] + R (1)[i]; }
    if (feedback.read (FeedbackMatrix::ToMaster, 0, fb[0], fb[1])) for (int i = 0; i < n; ++i) { x[0][i] += fb[0][i]; x[1][i] += fb[1][i]; }
    const double* extraD[2] = { fbD[0], fbD[1] }; const double* extraG[2] = { fbG[0], fbG[1] }; double* dOut[2] = { outD[0], outD[1] }; double* gOut[2] = { outG[0], outG[1] };
    const bool hasD = feedback.read (FeedbackMatrix::ToDelays, 0, fbD[0], fbD[1]), hasG = feedback.read (FeedbackMatrix::ToGrains, 0, fbG[0], fbG[1]);

    auto& rs = *rackSettings; rs.mode = (int) params.global[GP::gRoute];
    for (int k = 0; k < MFx::count; ++k)
    {
        const size_t b = (size_t) (GP::xHallOn + k * kMasterFxParamCount); auto& m = rs.m[(size_t) k];
        m.on = params.global[b] > 0.5; if (! m.on) continue;
        for (size_t i = 0; i < 5; ++i) m.p[i] = effGlobal[b + 1 + i];
        m.mix = effGlobal[b + 6]; m.in = gainOf (effGlobal[b + 7]); m.out = gainOf (effGlobal[b + 8]); m.time = fxTime (params.global[b + 9] > 0.5, (int) params.global[b + 10]);
    }
    rack.process (rs, x[0], x[1], n, hasD ? extraD : nullptr, hasG ? extraG : nullptr, dOut, gOut);
    for (int i = 0; i < n; ++i)
    {
        if (! std::isfinite (x[0][i] + x[1][i])) { rack.clear(); feedback.clear(); for (auto& a : analog) a.reset(); for (auto& c : x) std::fill (c, c + n, 0.0); break; }
        x[0][i] = clamp (x[0][i], -32.0, 32.0); x[1][i] = clamp (x[1][i], -32.0, 32.0);
    }
    feedback.capture (FeedbackMatrix::Master, 0, x[0], x[1]); feedback.capture (FeedbackMatrix::Delays, 0, outD[0], outD[1]); feedback.capture (FeedbackMatrix::Grains, 0, outG[0], outG[1]);
    for (int i = 0; i < n; ++i) { l[i] = x[0][i] + L (2)[i] + L (3)[i]; r[i] = x[1][i] + R (2)[i] + R (3)[i]; }
}

void SynthEngine::process (double* left, double* right, int numSamples, const Event* events, int numEvents, double* const* voiceOuts)
{
    const ScopedFlushDenormals noDenormals;
    updateQuality();
    if (const auto* m = modInbox.read()) { matrix.compile (*m); drawn = m->drawn; }
    if (const auto* q = seqInbox.read()) sequences = *q;
    if (const auto* o = orderInbox.read()) rack.setOrder (*o);
    numOut = 0;
    clock.beginBlock ((int) params.global[GP::gClock], params.global[GP::gBpm]);

    // The arpeggiator takes over or gives back the keyboard before this block's first key.
    if (const bool arpOn = params.global[GP::arOn] > 0.5; arpOn != arpWasOn)
    {
        blockPos = 0;
        arp.silence ([this] (const ArpeggiatorEngine::Out& o) { if (params.global[GP::gMidiOut] > 0.5) emit (false, o.note, o.channel, 0); });
        arp.clearKeys();
        VoiceAllocator::Commands cmds;
        allocator.allNotesOff (cmds);
        apply (cmds);
        arpWasOn = arpOn;
    }

    if ((int) params.global[GP::gMode] != lastMode)
    {
        // A new play mode changes note ownership, so nothing may stay held.
        lastMode = (int) params.global[GP::gMode];
        blockPos = 0;
        arp.silence ([this] (const ArpeggiatorEngine::Out& o) { if (params.global[GP::gMidiOut] > 0.5) emit (false, o.note, o.channel, 0); });
        VoiceAllocator::Commands cmds;
        allocator.allNotesOff (cmds);
        apply (cmds);
        allocator.reset(); arp.reset();
    }

    const Wavetable* user = userTable.load (std::memory_order_acquire);
    const double volCoef = 1.0 - std::exp (-1.0 / (0.01 * fs));
    int pos = 0, ev = 0;

    while (pos < numSamples)
    {
        blockPos = pos;
        while (ev < numEvents && events[ev].offset <= pos) handleEvent (events[ev++]);
        runSequencers();
        int n = std::min (Voice::kMaxBlock, numSamples - pos);
        if (ev < numEvents) n = std::min (n, events[ev].offset - pos);   // blocks split at events: sample-accurate MIDI
        n = samplesToNextStep (n);

        std::fill (left + pos, left + pos + n, 0.0);
        std::fill (right + pos, right + pos + n, 0.0);
        blockBeat = clock.beats();
        clock.setInternalTempo (effGlobal[GP::gBpm]);
        for (int v = 0; v < kNumVoices; ++v) freePos[(size_t) v] += eff[(size_t) v][VP::sqRate] * n / fs;
        arpFree += effGlobal[GP::arRate] * n / fs;
        clock.advance (n);

        // Note-dependent sources must be right before the first sample of a note.
        for (size_t v = 0; v < kNumVoices; ++v)
        {
            if (seenStart[v] == voices[v].getStartCount()) continue;
            seenStart[v] = voices[v].getStartCount();
            gens[v].noteRandom = modRng.bi();
            for (size_t k = 0; k < 2; ++k)
            {
                lfos[v][k].noteStart (params.voice[v].data() + (k == 0 ? VP::l1Wave : VP::l2Wave));
                globalLfos[k].noteStart (params.global.data() + (k == 0 ? GP::gl1Wave : GP::gl2Wave));
            }
            matrix.noteStart ((int) v);
            const auto& own = midi.raw (voices[v].getChannel()); const auto& ch = params.global[GP::gMpe] > 0.5 ? midi.raw (0) : own;
            auto& s = sources[v];
            s[ModSrc::Velocity] = voices[v].getVelocity(); s[ModSrc::KeyTrack] = clamp ((voices[v].getNote() - 60.0) / 60.0, -1.0, 1.0);
            s[ModSrc::NoteRandom] = gens[v].noteRandom; s[ModSrc::AmpEnv] = s[ModSrc::FilterEnv] = s[ModSrc::ModEnv] = 0;
            s[ModSrc::PitchBend] = ch.bend; s[ModSrc::ModWheel] = ch.wheel; s[ModSrc::Aftertouch] = ch.pressure;
            for (size_t k = 0; k < 4; ++k) s[ModSrc::Macro1 + k] = params.global[GP::gMacro1 + k];
            for (size_t k = 0; k < 2; ++k)   // value at the LFO's start, without moving it
                s[ModSrc::Lfo1 + k] = lfos[v][k].process (params.voice[v].data() + (k == 0 ? VP::l1Wave : VP::l2Wave), false, clock, drawn[k].data(), 0, fs);
        }
        matrix.processGlobal (params.global, effGlobal, sources, leadVoice, n);
        const double target = std::pow (10.0, effGlobal[GP::gVolume] / 20.0) * 0.32;

        feedbackSettings.on = params.global[GP::fbOn] > 0.5;
        if (feedbackSettings.on)
        {
            for (int s = 0; s < FeedbackMatrix::numSources; ++s) for (int d = 0; d < FeedbackMatrix::numDests; ++d) feedbackSettings.amount[s][d] = effGlobal[(size_t) (GP::fOscOsc + s * FeedbackMatrix::numDests + d)];
            feedbackSettings.cutoff = effGlobal[GP::fbCut]; feedbackSettings.damping = effGlobal[GP::fbDamp]; feedbackSettings.delayMs = effGlobal[GP::fbTime]; feedbackSettings.protection = effGlobal[GP::fbProtect];
        }
        feedback.begin (feedbackSettings, n);
        for (auto& b : bus) std::fill (b.begin(), b.begin() + n, 0.0);
        if (voiceOuts) for (int c = 0; c < 2 * kNumVoices; ++c) if (voiceOuts[c]) std::fill (voiceOuts[c] + pos, voiceOuts[c] + pos + n, 0.0);

        for (size_t v = 0; v < kNumVoices; ++v)
        {
            auto& vc = voices[v];
            matrix.processVoice ((int) v, params.voice[v], eff[v], sources, voiceMod[v], n);
            const bool sounding = vc.isActive();
            if (! sounding) { meters[v].store (0, std::memory_order_relaxed); vc.outL.fill (0); vc.outR.fill (0); vc.oscOut.fill (0); }
            else
            {
                double fo[2][Voice::kMaxBlock], ff[2][Voice::kMaxBlock];
                vc.feedbackOsc = feedback.read (FeedbackMatrix::ToOsc, (int) v, fo[0], fo[1]) ? fo[0] : nullptr;
                const bool toFilter = feedback.read (FeedbackMatrix::ToFilter, (int) v, ff[0], ff[1]);
                vc.feedbackFilter[0] = toFilter ? ff[0] : nullptr; vc.feedbackFilter[1] = toFilter ? ff[1] : nullptr;
                setUnisonFor ((int) v);
                vc.process (eff[v], effGlobal, midi.forChannel (vc.getChannel(), params.global), voiceMod[v], voices.data(), osPos, user, shared.get(), n);
                vc.feedbackOsc = vc.feedbackFilter[0] = vc.feedbackFilter[1] = nullptr;
                meters[v].store (vc.getLevel(), std::memory_order_relaxed);
            }
            runVoiceEffects ((int) v, n);
            auto& f = (*voiceFx)[v];
            const bool direct = f.slot[0].current() == Fx::Off && f.slot[1].current() == Fx::Off && ! feedback.needs (FeedbackMatrix::ToVoiceFx) && (int) params.global[GP::gRoute] != RoutingMode::CrossVoice;
            if (direct && ! sounding) { feedback.capture (FeedbackMatrix::Osc, (int) v, vc.oscOut.data(), vc.oscOut.data()); feedback.capture (FeedbackMatrix::Filter, (int) v, vc.outL.data(), vc.outR.data()); feedback.capture (FeedbackMatrix::VoiceFx, (int) v, vc.outL.data(), vc.outR.data()); continue; }
            if (! direct && ! f.running) { f.l.fill (0); f.r.fill (0); }
            const double* vl = direct ? vc.outL.data() : f.l.data(); const double* vr = direct ? vc.outR.data() : f.r.data();
            feedback.capture (FeedbackMatrix::Osc, (int) v, vc.oscOut.data(), vc.oscOut.data());
            feedback.capture (FeedbackMatrix::Filter, (int) v, vc.outL.data(), vc.outR.data());
            feedback.capture (FeedbackMatrix::VoiceFx, (int) v, vl, vr);

            int chain = (int) params.voice[v][VP::vChain];
            double* own[2] = { voiceOuts ? voiceOuts[2 * v] : nullptr, voiceOuts ? voiceOuts[2 * v + 1] : nullptr };
            if (chain == VoiceChain::OwnOutput && own[0] == nullptr) chain = VoiceChain::Direct;
            if (chain == VoiceChain::OwnOutput)
            {
                for (int i = 0; i < n; ++i) { own[0][pos + i] = clamp (vl[i] * volume, -1.0, 1.0); if (own[1]) own[1][pos + i] = clamp (vr[i] * volume, -1.0, 1.0); }
                continue;
            }
            double* bl = bus[(size_t) (2 * chain)].data(); double* br = bus[(size_t) (2 * chain + 1)].data();
            if (params.global[GP::gDual] > 0.5) { double* side = (v & 1) ? br : bl; for (int i = 0; i < n; ++i) side[i] += 0.70710678 * (vl[i] + vr[i]); }   // odd voices left, even voices right
            else for (int i = 0; i < n; ++i) { bl[i] += vl[i]; br[i] += vr[i]; }
        }
        if (feedback.isActive())
        {
            double al[Voice::kMaxBlock], ar[Voice::kMaxBlock];
            for (int i = 0; i < n; ++i) { al[i] = ar[i] = 0; for (int b = 0; b < 4; ++b) { al[i] += bus[(size_t) (2 * b)][(size_t) i]; ar[i] += bus[(size_t) (2 * b + 1)][(size_t) i]; } }
            feedback.capture (FeedbackMatrix::AllVoices, 0, al, ar);
        }
        crossPos = (crossPos + n) & 127;
        runMaster (left + pos, right + pos, n);
        feedback.end();
        osPos = (osPos + n * os) & 0xFFFFF;
        updateSources (n);

        for (int i = pos; i < pos + n; ++i)
        {
            volume += (target - volume) * volCoef;
            double* out[2] = { left + i, right + i };
            for (int c = 0; c < 2; ++c)
            {
                const double x = *out[c] * volume;
                const double y = x - dcX[c] + dcCoef * dcY[c];
                dcX[c] = x; dcY[c] = y;
                // Safety limiter: exactly linear below 0.8, never above 1.0.
                const double a = std::abs (y);
                *out[c] = a <= 0.8 ? y : std::copysign (0.8 + 0.2 * softSat ((a - 0.8) * 5.0), y);
            }
        }
        pos += n;
    }
    while (ev < numEvents) handleEvent (events[ev++]);

    for (size_t v = 0; v < kNumVoices; ++v) for (size_t i = 0; i < ModSrc::count; ++i) srcView[v][i].store ((float) sources[v][i], std::memory_order_relaxed);
    const size_t seen = (size_t) std::clamp (viewedVoice.load (std::memory_order_relaxed), 0, kNumVoices - 1);
    for (size_t i = 0; i < VP::count; ++i) effView[i].store ((float) eff[seen][i], std::memory_order_relaxed);
    for (size_t i = 0; i < GP::count; ++i) effGlobalView[i].store ((float) effGlobal[i], std::memory_order_relaxed);
    bpmView.store (clock.bpm(), std::memory_order_relaxed);
    blocks.fetch_add (1, std::memory_order_release);
}
} // namespace qe
