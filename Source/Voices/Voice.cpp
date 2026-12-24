#include "Voice.h"

namespace qe
{
// Parameters read every sample. All of them are smoothed.
static constexpr int kSmoothed[] = {
    VP::aFine, VP::aDetune, VP::aFreq, VP::aPhase, VP::aPan, VP::aPW, VP::aWtPos, VP::aMorph, VP::aHarm,
    VP::bAmount, VP::bRatio, VP::bFRatio, VP::bFeed, VP::bDepth, VP::bPhase, VP::bSync, VP::bFine, VP::bFreq, VP::bPan,
    VP::cFine, VP::cFreq, VP::cPan, VP::vLevel, VP::vPan, VP::vTune,
    VP::fCut, VP::fRes, VP::fDrive, VP::fSat, VP::fEnv, VP::fKey, VP::fStereo, VP::fMorph
};

void Voice::prepare (double baseRate, double maxRate, int index)
{
    fs = baseRate;
    rng.seed ((uint64_t) index + 1);
    oscC.prepare (baseRate, maxRate);
    filter.prepare (maxRate);
    for (auto* e : { &amp, &filt, &mod }) e->setSampleRate (fs);
    kill();
}

void Voice::setOversampling (int factor, const Fft* f)
{
    os = factor; fsOs = fs * factor; fft = f;
    dcCoef = 1.0 - kTwoPi * 10.0 / fsOs;
    dec.setFactor (factor);
    filter.reset();
    if (active) oscC.start (0, 0, liveGrains, rng, fft);
}

void Voice::kill()
{
    active = gate = false; pending = {}; drone = false; droneGain = droneTo = 0; stealGain = 1; polyPressure = 0; lastA = lastC = 0;
    for (auto* e : { &amp, &filt, &mod }) e->kill();
    filter.reset(); dec.reset();
    clearTaps(); slowMod.fill (0);
}

void Voice::latch (const Values& p)
{
    cur[VP::glide] = p[VP::glide]; cur[VP::glideMode] = p[VP::glideMode]; cur[VP::aRand] = p[VP::aRand];
    strikeScale = 1.0 - p[VP::rExcite];
    liveGrains = (int) p[VP::cType] == OscillatorC::Granular && (int) p[VP::gSource] == 3;
    amp.set (envSettings (p, VP::aeAttack));
    filt.set (envSettings (p, VP::feAttack));
    mod.set (envSettings (p, VP::meAttack));
}

void Voice::noteOn (int n, int ch, double vel, bool fresh, bool overlapped, double glideFrom, bool asDrone)
{
    if (active && fresh && getLevel() > 1e-3)
    {
        // Stolen while sounding: fade out for 3 ms first, then start the new note.
        pending = { true, false, true, asDrone, n, ch, vel, glideFrom };
        return;
    }
    begin (n, ch, vel, fresh || ! active, overlapped, glideFrom, asDrone);
}

void Voice::begin (int n, int ch, double vel, bool fresh, bool overlapped, double glideFrom, bool asDrone)
{
    drone = asDrone; droneGain = 0;
    note = n; channel = ch; velocity = std::pow (clamp (vel, 0.0, 1.0), 1.4);
    pending.active = false; stealGain = 1; polyPressure = 0;
    targetPitch = n + noteOffset;

    const int mode = forceSlide ? 1 : (int) cur[VP::glideMode];
    const double time = forceSlide ? std::max (cur[VP::glide], 0.03) : cur[VP::glide];
    forceSlide = false;
    if (mode != 0 && time > 0.001 && glideFrom >= 0 && (mode == 1 || overlapped))
    {
        pitch = fresh ? glideFrom : pitch;
        glideStep = (targetPitch - pitch) / (time * fs);   // constant time, linear in semitones
    }
    else { pitch = targetPitch; glideStep = 0; }

    if (fresh)
    {
        for (auto* e : { &amp, &filt, &mod }) e->kill();
        filter.reset(); dec.reset();
        lastA = lastC = 0; bLfo = 0;
        const double r = cur[VP::aRand];
        oscA.reset (r * rng.uni());
        oscB.reset (r * rng.uni());
        oscC.start (r * rng.uni(), strikeScale * velocity, liveGrains, rng, fft);
        snap = true;
    }
    else if (! overlapped) oscC.retrigger (strikeScale * velocity, rng);

    for (auto* e : { &amp, &filt, &mod }) e->noteOn (velocity, overlapped);
    active = gate = true;
    ++startCount;
}

VoiceEnvelope::Settings Voice::envSettings (const Values& p, int f)
{
    auto v = [&] (int i) { return p[(size_t) (f + i)]; };
    VoiceEnvelope::Settings s;
    s.a = v (0); s.d = v (1); s.s = v (2); s.r = v (3); s.amount = v (4); s.vel = v (5);
    s.adr = v (6) > 0.5; s.retrig = v (7) > 0.5; s.legato = v (8) > 0.5; s.loop = v (9) > 0.5; s.invert = v (10) > 0.5;
    return s;
}

void Voice::updateControl (const Values& p, const Wavetable* user, const SharedTables* sh, const VoiceMod& m, int n)
{
    const double coef = snap ? 1.0 : 1.0 - std::exp (-n / (fs * 0.004));   // 4 ms smoothing
    const double inv = 1.0 / n;
    // Modulated values are already smooth, so they reach their target within the block.
    auto ramp = [&] (double& value, double& step, double target, bool modulated)
    {
        // A knob that stands still arrives (within -140 dB), so that nothing below is calculated twice.
        if (snap || (! modulated && std::abs (target - value) <= 1e-7 * std::max (1.0, std::abs (target)))) { value = target; step = 0; }
        else step = (target - value) * (modulated ? 1.0 : coef) * inv;
    };
    for (int i : kSmoothed) ramp (cur[(size_t) i], inc[(size_t) i], p[(size_t) i], m.modulated[i]);
    for (int i = 0; i < 3; ++i) ramp (pitchMod[i], pitchInc[i], m.pitch[i], true);

    // In the serial modes each stage's level sets how hard it drives the next stage.
    const int route = (int) p[VP::route];
    const double A = p[VP::aLevel], B = p[VP::bLevel], C = p[VP::cLevel];
    Mix t { A, B, C, p[VP::lAB], p[VP::lBC], p[VP::lCA], p[VP::lAC] };
    if (route == 1) { t.a = 0; t.b = 0; t.ab += A; t.bc += B; }
    if (route == 2) { t.a = 0; t.ab += A; }
    if (route == 3) { t.ab += 0.4 * A; t.bc += 0.4 * B; t.ca += 0.4 * C; }
    const bool* q = m.modulated;
    ramp (mix.a, mixInc.a, t.a, q[VP::aLevel]); ramp (mix.b, mixInc.b, t.b, q[VP::bLevel]); ramp (mix.c, mixInc.c, t.c, q[VP::cLevel]);
    ramp (mix.ab, mixInc.ab, t.ab, q[VP::lAB] || q[VP::aLevel]); ramp (mix.bc, mixInc.bc, t.bc, q[VP::lBC] || q[VP::bLevel]);
    ramp (mix.ca, mixInc.ca, t.ca, q[VP::lCA] || q[VP::cLevel]); ramp (mix.ac, mixInc.ac, t.ac, q[VP::lAC]);
    if (snap) for (auto& x : inc) x = 0;

    const int tableIndex = (int) p[VP::aTable];
    const Wavetable* table = tableIndex < 5 ? &sh->factory[tableIndex] : user;
    oscA.setShape ((int) p[VP::aWave], table, sh);
    oscB.setShape ((int) p[VP::bWave], table, sh);
    filter.setType ((int) p[VP::fType], (int) p[VP::fSlope]);
    if (snap) filter.reset();   // a new note starts with the selected filter, not a crossfade

    cSet.type = (int) p[VP::cType]; cSet.noise = (int) p[VP::cNoise];
    cSet.reso = { p[VP::rDecay], p[VP::rDamp], p[VP::rExcite], p[VP::rReso], p[VP::rMat], p[VP::rInharm] };
    cSet.grain = { (int) p[VP::gSource], (int) p[VP::gEnv], p[VP::gSize], p[VP::gDens], p[VP::gPos], 1.0, p[VP::gRand], p[VP::gSpread] };
    cSet.spec = { p[VP::sTilt], p[VP::sBlur], p[VP::sPeak], p[VP::sStretch] };
    cSet.fbAmount = p[VP::fAmount]; cSet.fbTone = p[VP::fTone];
    cSet.partials = (int) p[VP::dPart]; cSet.addTilt = p[VP::dTilt]; cSet.addOdd = p[VP::dOdd];
}

void Voice::process (const Values& p, const std::array<double, GP::count>& g, const Expression& ex, const VoiceMod& vm, const Voice* voices, int osPos,
                     const Wavetable* user, const SharedTables* sh, int n)
{
    latch (p);
    if (pending.active && ! active)
    {
        const auto q = pending;
        begin (q.note, q.channel, q.velocity, true, false, q.glideFrom, q.drone);
        if (q.released) noteOff();
    }
    if (! active) { outL.fill (0); outR.fill (0); oscOut.fill (0); return; }

    const bool first = snap;
    updateControl (p, user, sh, vm, n);
    snap = false;

    const double ec = first ? 1.0 : 1.0 - std::exp (-n / (fs * 0.006));
    exprBend  += (ex.bend - exprBend) * (first ? 1.0 : 1.0 - std::exp (-n / (fs * 0.002)));
    exprPress += (std::max (ex.pressure, polyPressure) - exprPress) * ec;
    exprSlide += (ex.slide - exprSlide) * ec;
    exprWheel += (ex.wheel - exprWheel) * ec;

    const double tuneA4 = g[GP::gTune];
    const double octA = p[VP::aOct] * 12 + p[VP::aSemi], octB = p[VP::bOct] * 12 + p[VP::bSemi], octC = p[VP::cOct] * 12 + p[VP::cSemi];
    const bool trA = p[VP::aTrack] > 0.5, trB = p[VP::bTrack] > 0.5, trC = p[VP::cTrack] > 0.5;
    const int bMode = (int) p[VP::bMode], meDest = (int) p[VP::meDest];
    const double lfoInc = p[VP::bRate] / fs;
    const double wheel = exprWheel * g[GP::gWheelB], press = exprPress * g[GP::gPressCut], slide = exprSlide * g[GP::gSlideWt];
    const double invOs = 1.0 / os;
    auto exp2 = [] (double x) noexcept { return fastExp2 (x); };
    const double fadeStep = 1.0 / (0.003 * fs);
    const bool cMod = mix.bc + mix.ac + mixInc.bc * n + mixInc.ac * n > 1e-9;

    const double me0 = mod.modulation();   // used by the once-per-block updates below
    {
        const double semis = pitch + p[VP::vTune] + uniDetune + exprBend;
        const double common = meDest == 0 ? me0 * 24.0 : 0.0;
        auto hz = [&] (bool track, double base, double oct, double fine) { return track ? tuneA4 * std::exp2 ((semis - 69 + common + oct + fine * 0.01) / 12.0) : base * std::exp2 ((oct + fine * 0.01 + common) / 12.0); };
        freqC = clamp (hz (trC, cur[VP::cFreq], octC, cur[VP::cFine] + pitchMod[2] * 100.0) * (meDest == 8 ? std::exp2 (me0 * 2.0) : 1.0), 1.0, 20000.0);
        double grainStep;
        if (cSet.grain.source == 3)
        {
            const double fa = hz (trA, cur[VP::aFreq], octA, cur[VP::aFine] + pitchMod[0] * 100.0);
            grainStep = clamp (freqC / std::max (fa, 1.0), 0.0625, 16.0) * fs;
        }
        else grainStep = freqC / SharedTables::kGrainRoot * SharedTables::kGrainRate;
        grainStep *= std::exp2 (p[VP::gPitch] / 12.0) / fsOs;
        oscC.update (cSet, freqC / fsOs, fsOs, grainStep, sh);

        if ((int) p[VP::aWave] == OscillatorA::Additive)
        {
            const double fa = hz (trA, cur[VP::aFreq], octA, cur[VP::aFine] + pitchMod[0] * 100.0);
            oscA.updateAdditive (clamp (cur[VP::aHarm] + (meDest == 5 ? me0 : 0), 0.0, 1.0), clamp (cur[VP::aMorph] + (meDest == 6 ? me0 : 0), 0.0, 1.0), fa / fsOs);
        }
    }

    V2 buf[8];
    // An oscillator that nobody hears only keeps its place in the cycle.
    int moving[std::size (kSmoothed)], numMoving = 0; for (int k : kSmoothed) if (inc[(size_t) k] != 0) moving[numMoving++] = k;
    auto on = [&] (int k) { return cur[(size_t) k] != 0 || inc[(size_t) k] != 0; };
    const bool useB = vm.audioCount > 0 || (vm.needs & 2) != 0 || mix.b != 0 || mixInc.b != 0 || mix.bc != 0 || mixInc.bc != 0 || bMode == OscillatorB::Sync || on (VP::bSync) || on (VP::bAmount) || wheel != 0 || meDest == 1;
    const bool useA = vm.audioCount > 0 || (vm.needs & 1) != 0 || mix.a != 0 || mixInc.a != 0 || mix.ac != 0 || mixInc.ac != 0 || (useB && (mix.ab != 0 || mixInc.ab != 0 || bMode == OscillatorB::CrossMod)) || cSet.grain.source == 3;
    const double droneStep = (dronePitch - (first ? dronePitch : pitch)) / n, droneInc = (droneTo - droneGain) / n;
    if (drone) { glideStep = 0; if (first) pitch = dronePitch; }
    const bool audioMod = vm.audioCount > 0;
    const int tapMask = kTapSize - 1, tapDelay = kMaxBlock * os;
    std::array<double, AudioTarget::count> am {};
    if (! audioMod) slowMod.fill (0);
    for (int i = 0; i < vm.audioCount; ++i)
    {
        auto& a = vm.audio[i];
        a.slewCoef = a.c.slew > 0 ? 1.0 - std::exp (-1.0 / (a.c.slew * fsOs)) : 1.0;
        if (first) *a.state = 0;
    }
    for (int i = 0; i < n; ++i)
    {
        for (int k = 0; k < numMoving; ++k) { const auto m = (size_t) moving[k]; cur[m] += inc[m]; }
        mix.a += mixInc.a; mix.b += mixInc.b; mix.c += mixInc.c; mix.ab += mixInc.ab; mix.bc += mixInc.bc; mix.ca += mixInc.ca; mix.ac += mixInc.ac;

        for (int k = 0; k < 3; ++k) pitchMod[k] += pitchInc[k];

        if (drone) { pitch += droneStep; droneGain += droneInc; }
        if (glideStep != 0)
        {
            pitch += glideStep;
            if ((glideStep > 0) == (pitch >= targetPitch)) { pitch = targetPitch; glideStep = 0; }
        }

        amp.process(); filt.process(); mod.process();
        const double me = mod.modulation(), fe = filt.modulation();
        const double ampGain = drone ? droneGain : amp.gain();

        // Pitch
        const double semis = pitch + cur[VP::vTune] + uniDetune + exprBend + (meDest == 0 ? me * 24.0 : 0.0);
        const double keyHz = tuneA4 * memo[0] ((semis - 69.0) / 12.0, exp2);
        double fA = (trA ? keyHz : cur[VP::aFreq]) * memo[1] ((octA + cur[VP::aFine] * 0.01 + (meDest == 2 ? me * 24.0 : 0.0) + pitchMod[0]) / 12.0, exp2) + cur[VP::aDetune];
        double fB = (trB ? keyHz : cur[VP::bFreq]) * memo[2] ((octB + cur[VP::bFine] * 0.01 + pitchMod[1]) / 12.0, exp2) * cur[VP::bRatio] * cur[VP::bFRatio];
        const double incA = clamp (fA / fsOs, 0.0, 0.45), incB = clamp (fB / fsOs, 0.0, 0.45);

        // Modulation amount, with its own slow modulator (Depth and Rate)
        bLfo = wrap01 (bLfo + lfoInc);
        double amt = cur[VP::bAmount] + wheel + (meDest == 1 ? me : 0.0) + slowMod[AudioTarget::BAmount];
        if (cur[VP::bDepth] > 0) amt *= 1.0 - cur[VP::bDepth] * (0.5 - 0.5 * fastCos (bLfo));
        amt = clamp (amt, 0.0, 1.0);
        const double amt2 = amt * amt;

        OscillatorA::Input in;
        in.wtPos = clamp (cur[VP::aWtPos] + slide + (meDest == 3 ? me : 0.0), 0.0, 1.0);
        in.pw    = clamp (cur[VP::aPW] + (meDest == 4 ? me * 0.48 : 0.0), 0.02, 0.98);
        in.harm  = clamp (cur[VP::aHarm] + (meDest == 5 ? me : 0.0), 0.0, 1.0);
        in.morph = clamp (cur[VP::aMorph] + (meDest == 6 ? me : 0.0), 0.0, 1.0);
        in.syncAmount = bMode == OscillatorB::Sync ? 1.0 : cur[VP::bSync];

        // Filter
        double oct = slowMod[AudioTarget::Cutoff] * 9.97 + cur[VP::fEnv] * fe + press + cur[VP::fKey] * (semis - 60.0) / 12.0;
        const double cut = cur[VP::fCut] * memo[3] (clamp (oct, -12.0, 12.0), exp2);
        const double st = cur[VP::fStereo];
        double cL = cut, cR = cut;
        if (st != 0) { const double q = memo[4] (st, exp2); cL = cut / q; cR = cut * q; }
        filter.setCoefficients (cL, cR, cur[VP::fRes] + (meDest == 7 ? me : 0.0) + slowMod[AudioTarget::Reso], cur[VP::fDrive], cur[VP::fSat], cur[VP::fMorph], fsOs);

        // Mixer gains, constant power, unity in the centre
        auto pan = [] (Pan& m, double x, double& l, double& r) { x = clamp (x, -1.0, 1.0); if (x != m.at) { m.at = x; if (x == 0) m.l = m.r = 1; else { const double a = (x + 1) * kPi / 4; m.l = 1.41421356 * fastCos (a / kTwoPi); m.r = 1.41421356 * fastSin (a / kTwoPi); } } l = m.l; r = m.r; };
        double aL, aR, bL, bR, cLg, cRg;
        pan (pans[0], cur[VP::aPan], aL, aR); pan (pans[1], cur[VP::bPan], bL, bR); pan (pans[2], cur[VP::cPan], cLg, cRg);
        double gA = mix.a, gB = mix.b, gC = std::max (0.0, mix.c + (meDest == 9 ? me : 0.0));

        const double wtMid = in.wtPos, pwMid = in.pw, morphMid = in.morph, harmMid = in.harm, gA0 = gA, gB0 = gB, gC0 = gC;
        double wtBase = wtMid, pwBase = pwMid, morphBase = morphMid, pmA = 0, pmB = 0, rateA = 1, rateB = 1;
        std::array<double, AudioTarget::count> slowSum {};
        const double fbPm = feedbackOsc ? feedbackOsc[i] * 0.8 : 0.0;
        double preFilter = 0;

        for (int k = 0; k < os; ++k)
        {
            if (audioMod)
            {
                am.fill (0);
                for (int q = 0; q < vm.audioCount; ++q)
                {
                    auto& a = vm.audio[q];
                    const double x = a.sourceVoice < 0 ? last[(size_t) a.sourceIndex]
                                                       : voices[a.sourceVoice].taps[(size_t) a.sourceIndex][(size_t) ((osPos + i * os + k - tapDelay) & tapMask)];
                    double y = a.c.shape (x, true);
                    if (a.slewCoef < 1.0) { *a.state += (y - *a.state) * a.slewCoef; y = *a.state; }
                    am[(size_t) a.target] += y * a.amount;
                }
                using T = AudioTarget;
                rateA = am[T::PitchA] != 0 ? fastExp2 (clamp (am[T::PitchA], -2.0, 2.0) * kPitchModRange / 12.0) : 1.0;
                rateB = am[T::PitchB] != 0 ? fastExp2 (clamp (am[T::PitchB], -2.0, 2.0) * kPitchModRange / 12.0) : 1.0;
                pmA = am[T::PhaseA]; pmB = am[T::PhaseB];
                gA = clamp (gA0 + am[T::LevelA], 0.0, 1.25); gB = clamp (gB0 + am[T::LevelB], 0.0, 1.25); gC = clamp (gC0 + am[T::LevelC], 0.0, 1.25);
                in.wtPos = wtBase = clamp (wtMid + am[T::Table], 0.0, 1.0); in.pw = pwBase = clamp (pwMid + am[T::Width], 0.02, 0.98);
                in.morph = morphBase = clamp (morphMid + am[T::Morph], 0.0, 1.0); in.harm = clamp (harmMid + am[T::Harm], 0.0, 1.0);
                for (int t = T::BAmount; t < T::count; ++t) slowSum[(size_t) t] += am[(size_t) t] * invOs;
            }

            // B first: it is A's modulator and sync master.
            const double crossPm = bMode == OscillatorB::CrossMod ? amt2 * 0.6 * lastA : 0.0;
            const double b = ! useB ? oscB.skip (std::min (incB * rateB, 0.45), cur[VP::bPhase] + pmB) : oscB.process (std::min (incB * rateB, 0.45), cur[VP::bPhase] + pmB + fbPm + crossPm + mix.ab * mix.ab * 1.2 * lastA, cur[VP::bFeed], wtBase);

            in.inc = std::min (incA * rateA, 0.45);
            in.pm = cur[VP::aPhase] + pmA + fbPm + mix.ca * mix.ca * 1.2 * lastC;
            in.syncNow = oscB.wrapped; in.syncFrac = oscB.wrapFrac;
            double ring = 0;
            switch (bMode)
            {
                case OscillatorB::LinearFM: in.inc += amt2 * 8.0 * incB * oscB.dcBlocked (b, dcCoef); break;   // through zero, index 0..8
                case OscillatorB::PhaseMod: in.pm += amt2 * 1.3 * b; break;
                case OscillatorB::ExpFM:    if (amt > 0) in.inc *= fastExp2 (amt2 * 3.0 * b); break;
                case OscillatorB::RingMod:  ring = amt; break;
                case OscillatorB::Sync:     in.inc *= 1.0 + 7.0 * amt2; break;                                // sync sweep
                case OscillatorB::CrossMod: in.pm += amt2 * 0.9 * b; break;
                default:  // table modulation
                    in.wtPos = clamp (wtBase + amt * b * 0.5, 0.0, 1.0);
                    in.pw = clamp (pwBase + amt * b * 0.45, 0.02, 0.98);
                    in.morph = clamp (morphBase + amt * b * 0.5, 0.0, 1.0);
                    break;
            }
            in.inc = clamp (in.inc, -0.49, 0.49);
            double a = useA ? oscA.process (in) : oscA.skip (in);
            if (ring > 0) a = lerp (a, a * b * 1.3, ring);
            lastA = clamp (a, -1.5, 1.5);

            double c1 = 0, c2 = 0;
            if (gC > 0 || mix.ca > 0 || (vm.needs & 4) != 0)
            {
                double m = cMod ? mix.bc * mix.bc * 1.2 * b + mix.ac * mix.ac * 1.2 * lastA : 0.0;
                if (feedbackOsc) m += fbPm;
                oscC.process (m, rng, c1, c2);
                lastC = softSat (0.5 * (c1 + c2));
            }
            else lastC = 0;

            double l = a * gA * aL + b * gB * bL + c1 * gC * cLg;
            double r = a * gA * aR + b * gB * bR + c2 * gC * cRg;
            preFilter += l + r;
            if (feedbackFilter[0]) { l += feedbackFilter[0][i]; r += feedbackFilter[1][i]; }
            filter.process (l, r);
            buf[k] = V2 (l, r);
            last = { lastA, b, lastC, softSat (0.5 * (l + r)) * ampGain };
            if (vm.writeTaps)
                for (size_t t = 0; t < 4; ++t) taps[t][(size_t) ((osPos + i * os + k) & tapMask)] = last[t];
        }
        oscC.recordLive (lastA);
        oscOut[(size_t) i] = 0.5 * preFilter * invOs;
        if (audioMod)
        {
            slowMod = slowSum;
            for (int q = 0; q < vm.audioCount; ++q) vm.audio[q].amount += vm.audio[q].amountStep;
        }

        if (pending.active) stealGain = std::max (0.0, stealGain - fadeStep);
        double vL, vR;
        pan (pans[3], cur[VP::vPan] + uniPan + 2.0 * slowMod[AudioTarget::VoicePan], vL, vR);
        const double gain = ampGain * clamp (cur[VP::vLevel] + slowMod[AudioTarget::VoiceLevel], 0.0, 1.0) * uniGain * stealGain;
        const V2 y = dec.process (buf);
        outL[(size_t) i] = y.a() * gain * vL;
        outR[(size_t) i] = y.b() * gain * vR;
    }

    tapsDirty |= vm.writeTaps;
    if (! std::isfinite (outL[(size_t) n - 1] + outR[(size_t) n - 1] + lastA + lastC))
    {
        kill(); outL.fill (0); outR.fill (0); oscOut.fill (0);   // last line of defence; the tests check that it is never reached
        return;
    }
    if (pending.active && stealGain <= 0)
    {
        const auto q = pending;
        begin (q.note, q.channel, q.velocity, true, false, q.glideFrom, q.drone);
        if (q.released) noteOff();
    }
    else if (! drone && amp.finished() && ! pending.active) { active = false; gate = false; clearTaps(); }
}
} // namespace qe
