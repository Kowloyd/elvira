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
    for (auto& s : sources) s.fill (0);
    for (auto& l : lfos) for (auto& x : l) x.reset();
    for (auto& l : globalLfos) l.reset();
    for (size_t v = 0; v < kNumVoices; ++v) seenStart[v] = voices[v].getStartCount();
    osPos = 0;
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
    for (size_t v = 0; v < kNumVoices; ++v) c.enabled[v] = params.voice[v][VP::vOn] > 0.5;
    return c;
}

void SynthEngine::apply (const VoiceAllocator::Commands& cmds)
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
        {
            std::array<VoiceAllocator::VoiceInfo, kNumVoices> info;
            for (size_t v = 0; v < kNumVoices; ++v) info[v] = { voices[v].isActive(), voices[v].getLevel() };
            allocator.noteOn (e.number, e.channel, e.value, cfg, info, cmds);
            break;
        }
        case Event::NoteOff:  allocator.noteOff (e.number, e.channel, cfg, cmds); break;
        case Event::AllOff:   allocator.allNotesOff (cmds); break;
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
            else if (e.number == 120 || e.number == 123) allocator.allNotesOff (cmds);
            [[fallthrough]];
        default: midi.handle (e); break;
    }
    apply (cmds);
}

void SynthEngine::process (double* left, double* right, int numSamples, const Event* events, int numEvents)
{
    const ScopedFlushDenormals noDenormals;
    updateQuality();
    if (const auto* m = modInbox.read()) { matrix.compile (*m); drawn = m->drawn; }
    clock.beginBlock ((int) params.global[GP::gClock], params.global[GP::gBpm]);

    if ((int) params.global[GP::gMode] != lastMode)
    {
        // A new play mode changes note ownership, so nothing may stay held.
        lastMode = (int) params.global[GP::gMode];
        VoiceAllocator::Commands cmds;
        allocator.allNotesOff (cmds);
        apply (cmds);
        allocator.reset();
    }

    const Wavetable* user = userTable.load (std::memory_order_acquire);
    const double volCoef = 1.0 - std::exp (-1.0 / (0.01 * fs));
    int pos = 0, ev = 0;

    while (pos < numSamples)
    {
        while (ev < numEvents && events[ev].offset <= pos) handleEvent (events[ev++]);
        int n = std::min (Voice::kMaxBlock, numSamples - pos);
        if (ev < numEvents) n = std::min (n, events[ev].offset - pos);   // blocks split at events: sample-accurate MIDI

        std::fill (left + pos, left + pos + n, 0.0);
        std::fill (right + pos, right + pos + n, 0.0);
        clock.setInternalTempo (effGlobal[GP::gBpm]);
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

        for (size_t v = 0; v < kNumVoices; ++v)
        {
            auto& vc = voices[v];
            matrix.processVoice ((int) v, params.voice[v], eff[v], sources, voiceMod[v], n);
            if (! vc.isActive()) { meters[v].store (0, std::memory_order_relaxed); continue; }
            setUnisonFor ((int) v);
            vc.process (eff[v], effGlobal, midi.forChannel (vc.getChannel(), params.global), voiceMod[v], voices.data(), osPos, user, shared.get(), n);
            for (int i = 0; i < n; ++i) { left[pos + i] += vc.outL[(size_t) i]; right[pos + i] += vc.outR[(size_t) i]; }
            meters[v].store (vc.getLevel(), std::memory_order_relaxed);
        }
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
