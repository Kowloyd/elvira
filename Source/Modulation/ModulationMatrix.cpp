#include "ModulationMatrix.h"

namespace qe
{
const std::array<ModSourceDef, ModSrc::count> modSources { {
    { "none", "None", false }, { "lfo1", "LFO 1", true }, { "lfo2", "LFO 2", true }, { "glfo1", "Global LFO 1", true }, { "glfo2", "Global LFO 2", true },
    { "amp_env", "Amp env", false }, { "filter_env", "Filter env", false }, { "mod_env", "Mod env", false },
    { "random", "Random", true }, { "sample_hold", "S&H", true }, { "note_random", "Note random", true }, { "follower", "Follower", false },
    { "velocity", "Velocity", false }, { "key", "Key track", true }, { "aftertouch", "Aftertouch", false }, { "bend", "Pitch bend", true }, { "wheel", "Mod wheel", false },
    { "mpe_pressure", "MPE pressure", false }, { "mpe_slide", "MPE slide", false }, { "mpe_pitch", "MPE pitch", true }, { "clock", "Clock", false },
    { "osc_a", "Osc A", true }, { "osc_b", "Osc B", true }, { "osc_c", "Osc C", true }, { "voice_out", "Voice out", true },
    { "macro1", "Macro 1", false }, { "macro2", "Macro 2", false }, { "macro3", "Macro 3", false }, { "macro4", "Macro 4", false },
    { "seq_mod", "Seq value", true }, { "seq_note", "Seq note", true }, { "seq_gate", "Seq gate", false }, { "seq_accent", "Seq accent", false } } };

bool ModDst::valid (int d)
{
    if (isPitch (d)) return true;
    if (d >= Global + (int) GP::gMacro1 && d <= Global + (int) GP::gMacro4) return false;   // macros are sources only
    const auto* p = param (d);
    return p != nullptr && p->kind == Kind::Float;
}

int AudioTarget::fromDest (int d)
{
    switch (d)
    {
        case ModDst::PitchA: return PitchA;    case ModDst::PitchB: return PitchB;
        case VP::aPhase: return PhaseA;        case VP::bPhase: return PhaseB;
        case VP::aLevel: return LevelA;        case VP::bLevel: return LevelB;      case VP::cLevel: return LevelC;
        case VP::aPW: return Width;            case VP::aWtPos: return Table;       case VP::aMorph: return Morph;   case VP::aHarm: return Harm;
        case VP::bAmount: return BAmount;      case VP::fCut: return Cutoff;        case VP::fRes: return Reso;
        case VP::vLevel: return VoiceLevel;    case VP::vPan: return VoicePan;
        default: return None;
    }
}
bool ModDst::audioRate (int d) { return AudioTarget::fromDest (d) != AudioTarget::None; }

std::string ModDst::id (int d)
{
    static const char* ids[] = { "a_pitch", "b_pitch", "c_pitch" };
    if (isPitch (d)) return ids[d - PitchA];
    const auto* p = param (d);
    return p ? p->id : "";
}
std::string ModDst::name (int d)
{
    static const char* names[] = { "A Pitch", "B Pitch", "C Pitch" };
    if (isPitch (d)) return names[d - PitchA];
    const auto* p = param (d);
    return p ? p->name : "";
}
int ModDst::fromId (const std::string& s)
{
    for (int p : { PitchA, PitchB, PitchC }) if (s == id (p)) return p;
    for (int i = 0; i < VP::count; ++i) if (s == voiceParams[(size_t) i].id) return valid (i) ? i : -1;
    for (int i = 0; i < GP::count; ++i) if (s == globalParams[(size_t) i].id) return valid (Global + i) ? Global + i : -1;
    return -1;
}

static int needOf (int source) noexcept { return source >= ModSrc::OscA && source <= ModSrc::OscC ? 1 << (source - ModSrc::OscA) : 0; }

void ModulationMatrix::compile (const ModPatch& patch) noexcept
{
    global.count = 0; numActive = 0; taps = false;
    globalModulated.fill (false); needs.fill (0);
    for (size_t v = 0; v < kNumVoices; ++v) { control[v].count = audioCount[v] = destCount[v] = 0; }
    auto wasModulated = modulated;
    for (auto& m : modulated) m.fill (false);

    for (int s = 0; s < ModPatch::kSlots; ++s)
    {
        const auto& c = patch.slots[(size_t) s];
        auto& old = slots[(size_t) s];
        const bool same = old.active() && c.active() && old.source == c.source && old.dest == c.dest;
        if (! same) { amountTouched[(size_t) s] = false; slewState[(size_t) s].fill (0); for (auto& a : audioState) a[(size_t) s] = 0; }
        old = c;
        if (! c.active()) continue;
        ++numActive;
        if (ModDst::isGlobal (c.dest)) { global.add (s); globalModulated[(size_t) (c.dest - ModDst::Global)] = true; if (const int b = needOf (c.source)) for (auto& n : needs) n |= b; continue; }

        for (int v = 0; v < kNumVoices; ++v)
        {
            if (c.targetVoice != 0 && c.targetVoice != v + 1) continue;
            const int from = c.sourceVoice == 0 ? v : c.sourceVoice - 1;
            needs[(size_t) from] |= needOf (c.source);
            if (c.isAudioRate() && audioCount[(size_t) v] < kMaxAudio)
            {
                auto& a = audio[(size_t) v][(size_t) audioCount[(size_t) v]++];
                a.c = c; a.target = AudioTarget::fromDest (c.dest); a.sourceIndex = c.source - ModSrc::OscA;
                a.sourceVoice = from == v ? -1 : from; a.state = &audioState[(size_t) v][(size_t) s];
                a.slewCoef = -1; a.amount = amountTouched[(size_t) s] ? amount[(size_t) s] : c.amount;
                taps |= from != v;
            }
            else
            {
                control[(size_t) v].add (s);
                if (ModDst::isVoice (c.dest) && ! modulated[(size_t) v][(size_t) c.dest])
                {
                    modulated[(size_t) v][(size_t) c.dest] = true;
                    dests[(size_t) v][(size_t) destCount[(size_t) v]++] = (short) c.dest;
                    if (! wasModulated[(size_t) v][(size_t) c.dest]) smoothBase[(size_t) v][(size_t) c.dest] = -1e30;   // take the knob's value on first use
                }
            }
        }
    }
}

void ModulationMatrix::setAmount (int slot, double value) noexcept
{
    auto& c = slots[(size_t) slot];
    if (! c.active() || c.amount == value) return;
    c.amount = value;
    if (c.isAudioRate()) for (size_t v = 0; v < kNumVoices; ++v) for (int i = 0; i < audioCount[v]; ++i) { auto& a = audio[v][(size_t) i]; if (a.state == &audioState[v][(size_t) slot]) a.c.amount = value; }
}

bool ModulationMatrix::isBipolar (int source, size_t voice) const noexcept
{
    if (source >= ModSrc::Lfo1 && source <= ModSrc::GLfo2) return ! lfoUnipolar[voice][(size_t) (source - ModSrc::Lfo1)];
    return modSources[(size_t) source].bipolar;
}

double ModulationMatrix::evaluate (int s, int voice, const SourceValues& src, int n) noexcept
{
    const auto& c = slots[(size_t) s];
    const size_t from = (size_t) (c.sourceVoice == 0 ? std::min (voice, kNumVoices - 1) : c.sourceVoice - 1);
    double x = c.shape (src[from][(size_t) c.source], isBipolar (c.source, from));
    if (c.slew > 0)
    {
        auto& st = slewState[(size_t) s][(size_t) voice];
        st += (x - st) * (1.0 - std::exp (-n / (c.slew * fs)));
        x = st;
    }
    return x;
}

// Frequencies and times move in octaves, everything else linearly across its range.
double ModulationMatrix::applyTo (const ParamDef& d, double base, double mod) noexcept
{
    const double v = d.centre > 0 && d.min > 0 ? base * std::exp2 (mod * std::log2 (d.max / d.min)) : base + mod * (d.max - d.min);
    return clamp (v, d.min, d.max);
}

void ModulationMatrix::processGlobal (const std::array<double, GP::count>& in, std::array<double, GP::count>& out, const SourceValues& src, int lead, int n) noexcept
{
    out = in;
    const double ac = 1.0 - std::exp (-n / (0.008 * fs));   // amounts are smoothed, so dragging one does not step
    for (size_t s = 0; s < ModPatch::kSlots; ++s)
    {
        if (! slots[s].active()) continue;
        if (! amountTouched[s]) { amount[s] = slots[s].amount; amountTouched[s] = true; }
        else amount[s] += (slots[s].amount - amount[s]) * ac;
    }
    if (global.count == 0) return;
    globalSum.fill (0);
    for (int i = 0; i < global.count; ++i)
    {
        const int s = global.slot[(size_t) i];
        const auto& c = slots[(size_t) s];
        // A per-voice source needs one voice: the chosen one, or the last one played.
        const double x = c.sourceVoice == 0 ? evaluate (s, lead, src, n) : evaluate (s, kNumVoices, src, n);
        globalSum[(size_t) (c.dest - ModDst::Global)] += x * amount[(size_t) s];
    }
    for (size_t p = 0; p < GP::count; ++p) if (globalModulated[p]) out[p] = applyTo (globalParams[p], in[p], globalSum[p]);
}

void ModulationMatrix::processVoice (int voice, const std::array<double, VP::count>& in, std::array<double, VP::count>& out, const SourceValues& src, VoiceMod& m, int n) noexcept
{
    const size_t v = (size_t) voice;
    out = in;
    m.modulated = modulated[v].data();
    m.pitch[0] = m.pitch[1] = m.pitch[2] = 0;
    m.audio = audio[v].data(); m.audioCount = audioCount[v];
    m.needs = needs[v]; if (const int sh = (int) in[VP::shSource]; sh >= 4 && sh <= 6) m.needs |= 1 << (sh - 4); m.writeTaps = taps;

    auto& total = sum[v];
    for (int i = 0; i < destCount[v]; ++i) total[(size_t) dests[v][(size_t) i]] = 0;
    for (int i = 0; i < control[v].count; ++i)
    {
        const int s = control[v].slot[(size_t) i];
        if (snap[v]) slewState[(size_t) s][v] = slots[(size_t) s].shape (src[(size_t) (slots[(size_t) s].sourceVoice ? slots[(size_t) s].sourceVoice - 1 : voice)][(size_t) slots[(size_t) s].source], isBipolar (slots[(size_t) s].source, v));
        const double x = evaluate (s, voice, src, n) * amount[(size_t) s];
        const int d = slots[(size_t) s].dest;
        if (ModDst::isPitch (d)) m.pitch[d - ModDst::PitchA] += x * kPitchModRange;
        else total[(size_t) d] += x;
    }
    const double bc = 1.0 - std::exp (-n / (0.004 * fs));
    for (int i = 0; i < destCount[v]; ++i)
    {
        const size_t d = (size_t) dests[v][(size_t) i];
        auto& b = smoothBase[v][d];
        b = snap[v] || b < -1e29 ? in[d] : b + (in[d] - b) * bc;   // the knob itself stays smoothed
        out[d] = applyTo (voiceParams[d], b, total[d]);
    }
    for (int i = 0; i < audioCount[v]; ++i)
    {
        auto& a = audio[v][(size_t) i];
        a.amountStep = (a.c.amount - a.amount) * (1.0 - std::exp (-n / (0.008 * fs))) / n;
    }
    for (auto& p : m.pitch) p = clamp (p, -96.0, 96.0);
    snap[v] = false;
}
} // namespace qe
