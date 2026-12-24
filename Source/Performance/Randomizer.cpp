#include "Randomizer.h"
#include "../Core/SynthEngine.h"

namespace qe
{
int partOfVoiceParam (int i) noexcept
{
    if (i == VP::aTable || i == VP::aWtPos) return SoundPart::Wavetables;
    if (i <= VP::lAC || i == VP::vPan || i == VP::glide || i == VP::glideMode) return SoundPart::Oscillators;
    if (i >= VP::fType && i <= VP::fMorph) return SoundPart::Filters;
    if (i >= VP::aeAttack && i <= VP::meDest) return SoundPart::Envelopes;
    if (i >= VP::l1Wave && i <= VP::folRelease) return SoundPart::Lfos;
    if (i >= VP::sqOn && i <= VP::sqKeys) return SoundPart::Sequencers;
    if (i >= VP::x1Type && i <= VP::xRoute) return SoundPart::VoiceEffects;
    if (i == VP::vChain) return SoundPart::Routing;
    if (i >= VP::drOn && i <= VP::drMoveRate) return SoundPart::Drones;
    return SoundPart::None;
}

int partOfGlobalParam (int i) noexcept
{
    if (isSetup (i)) return SoundPart::None;
    if (i >= GP::gl1Wave && i <= GP::gl2Width) return SoundPart::Lfos;
    if ((i >= GP::arOn && i <= GP::arSeq) || (i >= GP::chOn && i <= GP::chRandom)) return SoundPart::Arpeggiator;
    if (i >= GP::tbOn && i <= GP::mfMod) return SoundPart::MasterEffects;
    if (i >= GP::xHallOn && i < GP::xHallOn + MFx::count * kMasterFxParamCount) return SoundPart::MasterEffects;
    if (i == GP::gRoute || i == GP::gCross || i == GP::gDual) return SoundPart::Routing;
    if (i >= GP::fbOn && i < GP::xHallOn) return SoundPart::Feedback;
    if (i >= GP::drRoot && i <= GP::drEvolve) return SoundPart::Drones;
    if (i >= GP::gnDensity && i <= GP::gnDiv) return SoundPart::Sequencers;
    return SoundPart::None;
}

Audition auditionSound (const SoundState& s, const HarmonyData& h, double seconds)
{
    auto e = std::make_unique<SynthEngine>();
    e->params = s.params; e->params.global[GP::gQuality] = 0; e->params.global[GP::gPlay] = 1; e->params.global[GP::mphOn] = 0; e->params.global[GP::gClock] = GlobalClock::Internal; e->params.global[GP::gBpm] = 120;
    constexpr double fs = 44100;
    e->prepare (fs); e->setModulation (s.mods); e->setSequences (s.sequences); e->setEffectOrder (s.order); e->setHarmony (h);
    std::vector<Event> ev; int k = 0;
    const bool channels = (int) s.params.global[GP::gMode] == 4;
    for (int n : { 48, 55, 63 }) ev.push_back ({ Event::NoteOn, k * 4000, channels ? k : 0, n, 0.8 }), ++k;
    const int total = (int) (seconds * fs); std::vector<double> l (512), r (512); double sum = 0; Audition a;
    for (int p = 0; p < total; p += 512)
    {
        std::vector<Event> now; for (auto x : ev) if (x.offset >= p && x.offset < p + 512) { x.offset -= p; now.push_back (x); }
        e->process (l.data(), r.data(), 512, now.data(), (int) now.size());
        for (size_t i = 0; i < 512; ++i) { if (! std::isfinite (l[i] + r[i])) { a.finite = false; return a; } sum += 0.5 * (l[i] * l[i] + r[i] * r[i]); a.peak = std::max ({ a.peak, std::abs (l[i]), std::abs (r[i]) }); }
    }
    const double rms = std::sqrt (sum / total); a.rmsDb = 20 * std::log10 (std::max (rms, 1e-10)); a.crest = a.peak / std::max (rms, 1e-10);
    return a;
}

namespace
{
struct Dice
{
    Rng r;
    double u() { return r.uni(); }
    bool chance (double p) { return r.uni() < p; }
    double in (double lo, double hi) { return lo + (hi - lo) * r.uni(); }
    double exp (double lo, double hi) { return lo * std::pow (hi / lo, r.uni()); }
    int pick (std::initializer_list<int> v) { return *(v.begin() + (int) (r.uni() * (double) v.size())); }
};

enum Character { DroneSound, Pad, Bell, Pluck, Bass, Lead, Texture, Rhythm, numCharacters };

// Writes a complete new sound. All limits that keep results playable are here.
void compose (SoundState& s, Dice& d, bool creative)
{
    auto& P = s.params; auto each = [&P] (int i, double v) { P.setAllVoices (i, v); }; auto G = [&P] (int i, double v) { P.global[(size_t) i] = v; };
    const int kind = creative ? (int) (d.u() * (int) numCharacters) : Pad + (int) (d.u() * 6);
    const bool slow = kind == DroneSound || kind == Pad || kind == Texture, struck = kind == Bell || kind == Pluck || kind == Rhythm;

    // Oscillators: at least one always carries the pitch
    each (VP::aWave, d.pick (kind == Bass ? std::initializer_list<int> { 2, 4, 5, 6, 8 } : std::initializer_list<int> { 0, 1, 2, 4, 5, 6, 6, 7, 8, 9 }));
    each (VP::aTable, d.pick ({ 0, 1, 2, 3, 4 })); each (VP::aWtPos, d.u()); each (VP::aPW, d.in (0.15, 0.85)); each (VP::aMorph, d.chance (0.5) ? d.u() : 0); each (VP::aHarm, d.u() * d.u());
    each (VP::aOct, kind == Bass ? -1 : d.pick ({ -1, 0, 0, 0, 1 })); each (VP::aSemi, 0); each (VP::aFine, d.in (-6, 6)); each (VP::aDetune, d.in (-0.8, 0.8)); each (VP::aTrack, 1); each (VP::aPhase, 0); each (VP::aRand, struck ? 0.1 : 0.7);
    each (VP::aLevel, d.in (0.45, 0.8)); each (VP::aPan, d.in (-0.3, 0.3));
    static constexpr double ratios[] = { 0.5, 1, 1, 1.5, 2, 2, 3, 4, 1.414, 2.76, 5.4 };
    each (VP::bWave, d.pick ({ 0, 0, 1, 2, 3, 4 })); each (VP::bMode, d.pick ({ 0, 1, 1, 2, 3, 4, 5, 6 })); each (VP::bAmount, d.chance (0.65) ? d.in (0.05, creative ? 0.65 : 0.45) : 0); each (VP::bRatio, ratios[(int) (d.u() * 11)]); each (VP::bFRatio, 1); each (VP::bFeed, d.u() * d.u() * 0.6);
    each (VP::bDepth, d.chance (0.4) ? d.u() : 0); each (VP::bRate, d.exp (0.05, 9)); each (VP::bSync, d.chance (0.12) ? 1 : 0); each (VP::bLevel, d.chance (0.45) ? d.in (0.15, 0.5) : 0); each (VP::bOct, 0); each (VP::bSemi, d.pick ({ 0, 0, 0, 7, -5 })); each (VP::bFine, d.in (-8, 8)); each (VP::bTrack, 1); each (VP::bPan, d.in (-0.5, 0.5));
    const int c = kind == Bell || kind == Pluck ? d.pick ({ 0, 0, 0, 5, 1 }) : kind == Texture ? d.pick ({ 1, 2, 2, 3, 3, 4 }) : d.pick ({ 0, 2, 3, 3, 4, 5 });
    each (VP::cType, c); each (VP::cLevel, kind == Bell ? d.in (0.6, 0.9) : kind == Texture ? d.in (0.4, 0.8) : d.chance (0.6) ? d.in (0.15, 0.55) : 0); if (kind == Bell && d.chance (0.6)) each (VP::aLevel, d.in (0, 0.2));
    each (VP::cOct, d.pick ({ -1, 0, 0, 1 })); each (VP::cSemi, 0); each (VP::cFine, d.in (-5, 5)); each (VP::cTrack, 1); each (VP::cPan, d.in (-0.3, 0.3)); each (VP::cNoise, d.pick ({ 0, 1, 2, 3, 4 }));
    each (VP::rDecay, slow ? d.exp (2, 12) : d.exp (0.3, 6)); each (VP::rDamp, d.in (0.1, 0.8)); each (VP::rExcite, struck ? 0 : d.in (0.4, 1)); each (VP::rReso, d.in (0.8, 1)); each (VP::rMat, d.u()); each (VP::rInharm, d.u() * d.u());
    each (VP::gSource, d.pick ({ 0, 1, 2, 3 })); each (VP::gSize, d.exp (20, 350)); each (VP::gDens, d.exp (12, 90)); each (VP::gPos, d.u()); each (VP::gPitch, d.pick ({ -12, 0, 0, 7, 12, 12, 19 })); each (VP::gRand, d.u()); each (VP::gEnv, d.pick ({ 0, 0, 1, 2, 3 })); each (VP::gSpread, d.in (0.4, 1));
    each (VP::sTilt, d.in (0.25, 0.8)); each (VP::sBlur, d.u()); each (VP::sPeak, d.chance (0.5) ? d.u() * 0.8 : 0); each (VP::sStretch, d.u() * d.u() * 0.5); each (VP::fAmount, d.in (0.1, 0.8)); each (VP::fTone, d.u()); each (VP::dPart, (int) d.in (4, 32)); each (VP::dTilt, d.in (0.2, 0.8)); each (VP::dOdd, d.in (-1, 1));
    each (VP::route, d.pick ({ 0, 0, 0, 2, 3 })); for (int i : { VP::lAB, VP::lBC, VP::lCA, VP::lAC }) each (i, d.chance (0.25) ? d.in (0.1, creative ? 0.7 : 0.45) : 0);
    each (VP::glideMode, kind == Lead || kind == Bass ? 1 : 0); each (VP::glide, d.exp (0.02, 0.3));
    for (size_t v = 0; v < kNumVoices; ++v) { P.voice[v][VP::vPan] = d.in (-0.45, 0.45); P.voice[v][VP::aFine] += d.in (-6, 6); }

    // Filter: never closed, and very resonant only when the drive is low
    each (VP::fType, d.pick ({ 0, 1, 1, 2, 4, 6, 7, 8, 8, 8, 9 })); const int ft = (int) P.voice[0][VP::fType]; const double res = d.u() * d.u() * 0.85;
    each (VP::fCut, ft == VoiceFilter::Comb ? d.exp (80, 800) : ft == VoiceFilter::BandPass ? d.exp (350, 2500) : kind == Bass ? d.exp (150, 1500) : d.exp (400, 9000)); each (VP::fRes, res); each (VP::fDrive, d.chance (0.45) ? d.u() * (0.7 - 0.5 * res) : 0); each (VP::fSat, d.u() * 0.6);
    each (VP::fEnv, struck || kind == Bass || kind == Lead ? d.in (0.5, 4.5) : d.in (-0.5, 2.5)); each (VP::fKey, d.in (0, 0.7)); each (VP::fSlope, d.pick ({ 0, 1, 2 })); each (VP::fStereo, d.chance (0.4) ? d.in (-0.5, 0.5) : 0); each (VP::fMorph, d.u());

    // Envelopes: slow attacks stop at 2 s, so a key always answers
    auto env = [&] (int f, bool amp)
    {
        each (f, slow ? d.exp (0.2, 2.0) : struck ? d.exp (0.0007, 0.008) : d.exp (0.002, 0.08)); each (f + 1, struck ? d.exp (0.12, 2.5) : d.exp (0.2, 4)); each (f + 2, struck && ! (amp && kind == Bell) ? d.in (0, 0.3) : d.in (0.4, 1)); each (f + 3, slow ? d.exp (1, 6) : d.exp (0.08, 1.8));
        each (f + 4, amp ? 1 : d.in (0.3, 1)); each (f + 5, d.in (0.2, 0.8)); each (f + 6, 0); each (f + 7, 0); each (f + 8, 0); each (f + 9, ! amp && d.chance (0.15)); each (f + 10, 0);
    };
    env (VP::aeAttack, true); env (VP::feAttack, false); env (VP::meAttack, false); if (kind == Bell) each (VP::aeSustain, 1);
    each (VP::meDest, d.pick ({ 1, 1, 3, 3, 4, 5, 6, 7 })); each (VP::meAmount, d.chance (0.6) ? d.in (0.15, 0.7) : 0);

    // LFOs and generators
    auto lfo = [&] (bool global, int f, double lo, double hi) { auto set = [&] (int k, double v) { if (global) G (f + k, v); else each (f + k, v); }; set (0, d.pick ({ 0, 0, 1, 2, 3, 4, 6, 7, 8, 8 })); set (1, d.exp (lo, hi)); set (2, d.chance (0.35)); set (3, d.pick ({ 2, 3, 6, 9, 12, 15 })); set (4, 1); set (5, d.u()); set (6, 0); set (7, 0); set (8, d.chance (0.2) ? d.in (0.2, 2) : 0); set (9, d.chance (0.3)); set (10, 0); set (11, d.in (0.2, 0.8)); };
    lfo (false, VP::l1Wave, 0.08, 7); lfo (false, VP::l2Wave, 0.03, 1.5); lfo (true, GP::gl1Wave, 0.02, 0.4); lfo (true, GP::gl2Wave, 0.05, 2);
    each (VP::rndRate, d.exp (0.1, 6)); each (VP::rndSmooth, d.u()); each (VP::shSource, d.pick ({ 0, 0, 1, 2 })); each (VP::shRate, d.exp (0.5, 12));

    // Wiring: gentle on pitch and level, free on colour
    s.mods = ModPatch(); size_t slot = 0; const int wires = (int) d.in (3, creative ? 11 : 7);
    auto wire = [&] (int src, int dst, double amount, int from = 0, int to = 0) { if (slot >= ModPatch::kSlots) return; auto& w = s.mods.slots[slot++]; w.on = true; w.source = src; w.dest = dst; w.amount = amount; w.sourceVoice = from; w.targetVoice = to; if (d.chance (0.15)) w.slew = d.exp (0.02, 0.4); };
    for (int i = 0; i < wires; ++i)
    {
        const int src = d.pick ({ ModSrc::Lfo1, ModSrc::Lfo1, ModSrc::Lfo2, ModSrc::GLfo1, ModSrc::GLfo2, ModSrc::Random, ModSrc::SampleHold, ModSrc::NoteRandom, ModSrc::Velocity, ModSrc::KeyTrack, ModSrc::Follower, ModSrc::ModEnv, ModSrc::SeqMod });
        struct T { int dst; double max; }; static constexpr T colour[] = { { VP::fCut, 0.16 }, { VP::fRes, 0.3 }, { VP::aWtPos, 0.6 }, { VP::aPW, 0.35 }, { VP::aMorph, 0.6 }, { VP::aHarm, 0.5 }, { VP::bAmount, 0.35 }, { VP::bRatio, 0.05 }, { VP::cLevel, 0.3 }, { VP::rMat, 0.5 }, { VP::rInharm, 0.4 }, { VP::gPos, 0.6 }, { VP::gSize, 0.3 }, { VP::sPeak, 0.6 }, { VP::sBlur, 0.5 }, { VP::fAmount, 0.4 }, { VP::vPan, 0.35 }, { VP::x1P2, 0.3 }, { VP::x2P1, 0.2 }, { VP::l1Rate, 0.12 }, { VP::lAB, 0.3 }, { VP::fMorph, 0.5 } };
        const auto& t = colour[(int) (d.u() * std::size (colour))]; wire (src, t.dst, d.in (0.25, 1) * t.max * (d.chance (0.3) ? -1 : 1));
    }
    if (d.chance (0.35)) wire (ModSrc::Lfo2, VP::aFine, d.in (0.02, 0.07));
    wire (ModSrc::ModWheel, VP::fCut, 0.15);
    if (creative && d.chance (0.45)) for (int k = (int) d.in (1, 5); k > 0; --k) { const int a = 1 + (int) (d.u() * 8), b = 1 + (a + (int) (d.u() * 6)) % 8; if (d.chance (0.5)) wire (d.pick ({ ModSrc::OscA, ModSrc::OscB }), VP::aPhase, d.in (0.05, 0.3), a, b); else wire (ModSrc::Lfo1, d.pick ({ VP::fCut, VP::aWtPos }), d.in (0.05, 0.15), a, b); }

    // Sequencers
    const int scale = d.pick ({ 0, 0, 2, 3, 4, 4, 6 }), root = 36 + (int) (d.u() * 12); const bool sequenced = kind == Rhythm;
    for (size_t v = 0; v < kNumVoices; ++v)
    {
        auto& p = P.voice[v]; const int length = d.pick ({ 5, 7, 8, 12, 16, 16, 16, 32 }); p[VP::sqOn] = sequenced && v < 4; p[VP::sqMode] = d.pick ({ 0, 0, 0, 2, 4, 5, 6 }); p[VP::sqLength] = length; p[VP::sqPulses] = std::max (2, (int) (length * d.in (0.3, 0.7))); p[VP::sqRotate] = (int) (d.u() * 4); p[VP::sqDiv] = d.pick ({ 9, 12, 12, 15, 15, 15, 14 }); p[VP::sqSync] = 1;
        p[VP::sqSwing] = d.chance (0.3) ? d.in (0.1, 0.5) : 0; p[VP::sqProb] = d.in (0.75, 1); p[VP::sqSkip] = 0; p[VP::sqVar] = d.chance (0.4) ? d.in (0.05, 0.3) : 0; p[VP::sqGate] = d.in (0.6, 1.1); p[VP::sqRepeat] = 1; p[VP::sqTrans] = 0; p[VP::sqTarget] = 0; p[VP::sqKeys] = 0;
        generateSequence (s.sequences.seq[v], length, scale, root + (v == 0 ? 0 : v < 3 ? 12 : 24), v == 0 ? 0.6 : 0.42, d.r.next());
    }
    G (GP::gnScale, scale); G (GP::gnRoot, root); G (GP::gnDensity, d.in (0.25, 0.65)); G (GP::gnMutate, d.u()); G (GP::gnLength, d.in (0.3, 1)); G (GP::gnRange, (int) d.in (2, 5)); G (GP::gnDiv, d.pick ({ 9, 12, 12, 15 }));

    // Arpeggiator and chord: patterns are rolled, but they are not switched on unasked
    G (GP::arMode, d.pick ({ 0, 1, 2, 3, 4, 6 })); G (GP::arDiv, d.pick ({ 12, 13, 15, 15, 16 })); G (GP::arOct, d.pick ({ 1, 2, 2, 3 })); G (GP::arGate, d.in (0.25, 0.9)); G (GP::arSwing, d.chance (0.3) ? d.in (0.1, 0.4) : 0); G (GP::arAccent, d.pick ({ 0, 3, 4, 5 })); G (GP::arRatchet, d.chance (0.15) ? 2 : 1); G (GP::arProb, d.in (0.8, 1));
    G (GP::chType, d.pick ({ 1, 2, 3, 4, 5, 6, 7, 8, 9, 12, 13 })); G (GP::chInv, d.pick ({ -1, 0, 0, 1, 2 })); G (GP::chSpread, d.u()); G (GP::chStrum, d.chance (0.4) ? d.in (10, 120) : 0); G (GP::chNotes, d.pick ({ 3, 4, 4, 5 }));

    // Voice effects
    auto fx = [&] (int b, int type) { each (b, type); for (int i = 0; i < 4; ++i) { const double def = voiceFx[type].ctl[i].def; each (b + 1 + i, clamp (def + d.in (-0.3, 0.3), 0.0, 1.0)); } each (b + 5, d.in (0.2, 0.65)); each (b + 6, 0); each (b + 7, 0); each (b + 8, 0); each (b + 9, voiceFx[type].sync && type >= Fx::AnalogDelay && d.chance (0.6)); each (b + 10, d.pick ({ 9, 11, 12, 14, 15 })); };
    fx (VP::x1Type, d.chance (0.6) ? d.pick ({ Fx::Chorus, Fx::Ensemble, Fx::Phaser, Fx::Flanger, Fx::Tube, Fx::SoftClip, Fx::Wavefolder, Fx::Bitcrusher, Fx::Foldback, Fx::Resonator, Fx::Octaver, Fx::RingMod }) : 0);
    fx (VP::x2Type, d.chance (creative ? 0.55 : 0.4) ? d.pick ({ Fx::AnalogDelay, Fx::TapeDelay, Fx::PingPong, Fx::Rhythmic, Fx::GrainDelay, Fx::Harmonizer, Fx::Microshift, Fx::Stereoizer, Fx::Glitch, Fx::SpecProcess, Fx::FeedbackFx }) : 0); each (VP::xRoute, d.chance (0.2));
    if ((int) P.voice[0][VP::x1Type] == Fx::Resonator || (int) P.voice[0][VP::x1Type] == Fx::RingMod) each (VP::x1Mix, d.in (0.15, 0.4));

    // Master
    G (GP::tbOn, d.chance (0.45)); G (GP::tbType, d.pick ({ 0, 1, 1, 2, 3 })); G (GP::tbDrive, d.in (0.1, 0.55)); G (GP::tbBias, d.in (0.3, 0.7)); G (GP::tbHarm, d.u()); G (GP::tbAsym, d.u()); G (GP::tbSag, d.u() * 0.7); G (GP::tbIn, 0); G (GP::tbOut, 0); G (GP::tbMix, d.in (0.5, 1));
    G (GP::dsOn, d.chance (creative ? 0.22 : 0.12)); G (GP::dsMode, d.pick ({ 0, 2, 3, 4, 5, 6, 7 })); G (GP::dsDrive, d.in (0.1, 0.5)); G (GP::dsTone, d.in (0.4, 0.9)); G (GP::dsSpread, d.in (-0.4, 0.4)); G (GP::dsOut, 0); G (GP::dsMix, d.in (0.3, 0.8));
    G (GP::mfOn, d.chance (0.2)); G (GP::mfMode, d.pick ({ 0, 1, 3 })); G (GP::mfSides, d.pick ({ 0, 0, 0, 3 })); G (GP::mfCut, (int) P.global[GP::mfMode] == 1 ? d.exp (30, 180) : d.exp (2500, 12000)); G (GP::mfRes, d.u() * 0.5); G (GP::mfDrive, 0); G (GP::mfSpread, d.in (-0.4, 0.4)); G (GP::mfMod, d.chance (0.4) ? d.in (-0.4, 0.4) : 0);
    for (int m = 0; m < MFx::count; ++m) { const int b = GP::xHallOn + m * kMasterFxParamCount; G (b, 0); for (int i = 0; i < 5; ++i) G (b + 1 + i, clamp (masterFx[m].ctl[i].def + d.in (-0.25, 0.25), 0.0, 1.0)); G (b + 6, d.in (0.15, 0.45)); G (b + 7, 0); G (b + 8, 0); G (b + 9, masterFx[m].sync && d.chance (0.6)); G (b + 10, d.pick ({ 9, 11, 12, 14 })); }
    auto on = [&] (int m) { G (GP::xHallOn + m * kMasterFxParamCount, 1); };
    if (d.chance (0.8)) on (slow ? d.pick ({ MFx::Hall, MFx::Shimmer, MFx::Dark, MFx::Dark }) : d.pick ({ MFx::Hall, MFx::Hall, MFx::Shimmer }));
    if (d.chance (0.5)) on (d.pick ({ MFx::Multitap, MFx::TapeEcho, MFx::SpecDelay }));
    if (creative && d.chance (0.35)) on (d.pick ({ MFx::Granular, MFx::FreqShift, MFx::Chorus, MFx::Glitch, MFx::Network }));
    G (GP::xFreezeP1, 0); s.order = defaultOrder(); if (d.chance (0.4)) for (int i = 5; i > 0; --i) std::swap (s.order[(size_t) i], s.order[(size_t) (d.u() * (i + 1))]);
    G (GP::gRoute, d.pick ({ 0, 0, 1, 2, 2, creative ? 3 : 0 })); G (GP::gCross, d.in (0.15, 0.6)); G (GP::gDual, 0); each (VP::vChain, 0);

    // Feedback: at most three paths, always with protection
    G (GP::fbOn, creative && d.chance (0.35)); G (GP::fbCut, d.exp (900, 9000)); G (GP::fbDamp, d.in (0.2, 0.7)); G (GP::fbTime, d.chance (0.5) ? d.in (0, 60) : 0); G (GP::fbProtect, d.in (0.4, 0.9));
    for (int i = GP::fOscOsc; i < GP::xHallOn; ++i) G (i, 0);
    for (int k = 1 + (int) (d.u() * 3); k > 0; --k) G (GP::fOscOsc + (int) (d.u() * 42), d.in (0.15, 0.6) * (d.chance (0.3) ? -1 : 1));

    // Drones: two voices may be reserved in creative drones
    each (VP::drOn, 0); each (VP::drGate, 1); each (VP::drByHz, 0); G (GP::drRoot, root); G (GP::drChord, d.pick ({ 2, 3, 3, 4, 5, 6, 7, 9 })); G (GP::drKeys, 0); G (GP::drFreeze, 0); G (GP::drEvolve, d.chance (0.4) ? d.u() * 0.5 : 0);
    for (size_t v = 0; v < kNumVoices; ++v) { auto& p = P.voice[v]; p[VP::drOn] = kind == DroneSound && v < 3; p[VP::drNote] = std::clamp (root + droneInterval (2, (int) v), 12, 96); p[VP::drFine] = d.in (-7, 7); p[VP::drFreq] = d.exp (30, 400); p[VP::drLevel] = d.in (0.4, 0.8); p[VP::drPan] = d.in (-0.7, 0.7); p[VP::drIn] = d.exp (0.3, 1.5); p[VP::drOut] = d.exp (1, 6); p[VP::drDrift] = d.u() * 0.4; p[VP::drRate] = d.exp (0.03, 0.6); p[VP::drMove] = d.chance (0.3) ? d.u() * 0.5 : 0; p[VP::drMoveRate] = d.exp (0.03, 0.4); }

    // Now and then every voice gets an oscillator setting of its own
    if (creative && (kind == DroneSound || d.chance (0.2))) for (size_t v = 0; v < kNumVoices; ++v) { auto& p = P.voice[v]; p[VP::aWave] = d.pick ({ 0, 1, 2, 6, 7, 8, 9 }); p[VP::aTable] = d.pick ({ 0, 1, 2, 3, 4 }); p[VP::aWtPos] = d.u(); p[VP::cType] = d.pick ({ 0, 2, 3, 4, 5 }); p[VP::rExcite] = d.in (0.5, 1); p[VP::cLevel] = d.in (0.2, 0.6); }
    s.params.voice = P.voice;
}
} // namespace

RandomResult randomizeSound (SoundState& state, const HarmonyData& harmony, const RandomRequest& q, const std::atomic<bool>* stop)
{
    RandomResult result; Dice d; d.r.seed (q.seed);
    auto wanted = [&q] (int part) { return part >= 0 && (q.parts >> part) & 1; };
    for (result.attempts = 1; result.attempts <= 8; ++result.attempts)
    {
        if (stop != nullptr && stop->load()) return result;
        auto fresh = std::make_unique<SoundState> (state); compose (*fresh, d, q.style == RandomRequest::Creative);
        auto next = std::make_unique<SoundState> (state);
        auto blend = [&] (const ParamDef& def, double old, double target) { return q.amount >= 1 ? target : def.kind == Kind::Float ? MorphEngine::between (def, old, target, q.amount) : d.chance (q.amount) ? target : old; };
        for (int v = 0; v < kNumVoices; ++v) if (q.voice < 0 || q.voice == v) for (int i = 0; i < VP::count; ++i) if (wanted (partOfVoiceParam (i))) { auto& x = next->params.voice[(size_t) v][(size_t) i]; const auto& def = voiceParams[(size_t) i]; x = clamp (blend (def, x, fresh->params.voice[(size_t) v][(size_t) i]), def.min, def.max); }
        if (q.voice < 0)
        {
            for (int i = 0; i < GP::count; ++i) if (wanted (partOfGlobalParam (i))) { auto& x = next->params.global[(size_t) i]; const auto& def = globalParams[(size_t) i]; x = clamp (blend (def, x, fresh->params.global[(size_t) i]), def.min, def.max); }
            if (wanted (SoundPart::Modulation) && (q.amount >= 1 || d.chance (q.amount))) { const auto keep = next->mods.drawn; next->mods = fresh->mods; next->mods.drawn = keep; }
            if (wanted (SoundPart::MasterEffects) && d.chance (q.amount)) next->order = fresh->order;
        }
        if (wanted (SoundPart::Sequencers)) for (int v = 0; v < kNumVoices; ++v) if (q.voice < 0 || q.voice == v) for (size_t i = 0; i < kMaxSteps; ++i) if (q.amount >= 1 || d.chance (q.amount)) next->sequences.seq[(size_t) v].steps[i] = fresh->sequences.seq[(size_t) v].steps[i];

        // Listen. Judged at 0 dB, then the volume is set for an even loudness.
        const double volume = next->params.global[GP::gVolume]; next->params.global[GP::gVolume] = 0;
        const auto a = auditionSound (*next, harmony);
        if (! a.finite || a.rmsDb < -46 || a.rmsDb > -4 || a.crest < 1.15) continue;
        next->params.global[GP::gVolume] = q.voice < 0 ? clamp (-19.0 - a.rmsDb, -14.0, 12.0) : volume;
        state = *next; result.changed = true; result.rmsDb = a.rmsDb; return result;
    }
    return result;
}
} // namespace qe
