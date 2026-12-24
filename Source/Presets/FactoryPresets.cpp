#include "FactoryPresets.h"
#include "StarterPatches.h"
#include "../Effects/EffectTypes.h"
#include <map>

namespace qe
{
namespace
{
const char* const bankText[kNumPresetCategories] = {
#include "Factory/1_drones.inc"
    ,
#include "Factory/2_ambient.inc"
    ,
#include "Factory/3_cinematic.inc"
    ,
#include "Factory/4_industrial.inc"
    ,
#include "Factory/5_rhythmic.inc"
    ,
#include "Factory/6_poly.inc"
    ,
#include "Factory/7_organic.inc"
    ,
#include "Factory/8_noise.inc"
    ,
#include "Factory/9_design.inc"
    ,
#include "Factory/a_micro.inc"
};
const double levels[] = {
#include "Factory/levels.inc"
};

std::vector<std::string> split (const std::string& s, char by) { std::vector<std::string> v; std::string x; for (char c : s) if (c == by) { v.push_back (x); x.clear(); } else x += c; v.push_back (x); return v; }
std::string lower (std::string s) { for (auto& c : s) c = (char) std::tolower ((unsigned char) c); return s; }
int indexIn (const std::vector<std::string>& names, const std::string& n) { for (size_t i = 0; i < names.size(); ++i) if (names[i] == n) return (int) i; return -1; }

// Reads one word after another into a sound.
struct Reader
{
    FactorySound& out; int first = 0, last = kNumVoices - 1; bool ok = true;
    std::vector<std::string> a {};   // parts of the present word
    size_t wire = 0;

    double num (size_t i, double def) { if (i >= a.size() || a[i].empty()) return def; char* end = nullptr; const double v = std::strtod (a[i].c_str(), &end); if (*end != 0) ok = false; return v; }
    bool has (size_t i) const { return i < a.size() && ! a[i].empty(); }
    int pick (size_t i, const std::vector<std::string>& names) { const int k = i < a.size() ? indexIn (names, a[i]) : -1; if (k < 0) ok = false; return std::max (0, k); }
    void voice (int p, double v) { const auto& d = voiceParams[(size_t) p]; if (v < d.min - 1e-9 || v > d.max + 1e-9) ok = false; for (int i = first; i <= last; ++i) out.sound.params.voice[(size_t) i][(size_t) p] = clamp (v, d.min, d.max); }
    void global (int p, double v) { const auto& d = globalParams[(size_t) p]; if (v < d.min - 1e-9 || v > d.max + 1e-9) ok = false; out.sound.params.global[(size_t) p] = clamp (v, d.min, d.max); }
    void one (int v, int p, double x) { const int f = first, l = last; first = last = v; voice (p, x); first = f; last = l; }
    void set (const std::string& id, double v) { if (const int i = findVoiceParam (id); i >= 0) { voice (i, v); return; } const int g = findGlobalParam (id); if (g < 0) { ok = false; return; } global (g, v); if (g >= GP::fOscOsc && g < GP::xHallOn) global (GP::fbOn, 1); }

    void waveA (size_t i)
    {
        static const std::vector<std::string> names { "sin", "tri", "saw", "rsaw", "sqr", "pul", "wt", "add", "fold", "harm" }, tables { "sweep", "vocal", "metal", "digital", "organ" };
        std::string w = a[i]; if (w.rfind ("wt.", 0) == 0) { const int t = indexIn (tables, w.substr (3)); if (t < 0) ok = false; voice (VP::aTable, std::max (0, t)); w = "wt"; }
        const int k = indexIn (names, w); if (k < 0) ok = false; voice (VP::aWave, std::max (0, k));
    }
    void lfo (int f, bool isGlobal)
    {
        static const std::vector<std::string> names { "sin", "tri", "saw", "rsaw", "sqr", "pul", "rnd", "sh", "smooth" };
        auto put = [&] (int k, double v) { if (isGlobal) global (f + k, v); else voice (f + k, v); };
        put (0, pick (1, names)); put (1, num (2, 1)); if (has (3)) { put (2, 1); put (3, num (3, 9)); }
    }
    static std::string fxName (std::string s) { for (auto& c : s) if (c == '_') c = ' '; static const std::map<std::string, std::string> shortNames { { "shift", "frequency shifter" }, { "pitch", "pitch shifter" }, { "spectral", "spectral processor" } }; const auto i = shortNames.find (s); return i == shortNames.end() ? s : i->second; }
    void sequencer (int v, int length, double div) { one (v, VP::sqOn, 1); one (v, VP::sqLength, length); one (v, VP::sqDiv, div); out.needsPlay = true; }
    void range (const std::string& s, int& lo, int& hi) { const auto r = split (s, '-'); lo = std::atoi (r[0].c_str()) - 1; hi = r.size() > 1 ? std::atoi (r[1].c_str()) - 1 : lo; if (lo < 0 || hi >= kNumVoices || lo > hi) { ok = false; lo = hi = 0; } }

    void connect (const std::string& w)
    {
        const size_t arrow = w.find ('>'), eq = w.find ('='); if (arrow == std::string::npos || eq == std::string::npos || eq < arrow || wire >= ModPatch::kSlots) { ok = false; return; }
        auto end = [this] (std::string s, int& v) { if (s.size() > 2 && s[s.size() - 2] == '.' && std::isdigit ((unsigned char) s.back())) { v = s.back() - '0'; s.resize (s.size() - 2); } if (v > 8) ok = false; return s; };
        ModConnection c; const auto from = end (w.substr (0, arrow), c.sourceVoice); auto to = end (w.substr (arrow + 1, eq - arrow - 1), c.targetVoice);
        if (to == "a_semi") to = ModDst::id (ModDst::PitchA);
        for (int i = 1; i < ModSrc::count; ++i) if (from == modSources[(size_t) i].id) c.source = i;
        c.dest = ModDst::fromId (to); c.amount = std::strtod (w.c_str() + eq + 1, nullptr); c.on = true;
        if (! c.active() || std::abs (c.amount) > 1) { ok = false; return; }
        out.sound.mods.slots[wire++] = c;
    }

    void tune()
    {
        static const std::vector<std::string> equal { "12", "19", "24", "31" }; const int k = indexIn (equal, a.size() > 1 ? a[1] : ""); global (GP::mtRoot, num (2, 0));
        if (k >= 0) { global (GP::mtSystem, k); return; }
        struct Scale { const char* id; const char* name; int map; std::vector<double> cents; };
        static const std::vector<Scale> scales {
            { "just", "Just intonation, 12 notes", 0, { 111.731, 203.910, 315.641, 386.314, 498.045, 590.224, 701.955, 813.686, 884.359, 1017.596, 1088.269, 1200 } },
            { "harm", "Harmonics 16 to 32", 0, { 104.955, 203.910, 297.513, 386.314, 470.781, 551.318, 701.955, 772.627, 840.528, 968.826, 1088.269, 1200 } },
            { "slendro", "Slendro, five notes", 1, { 231, 474, 717, 955, 1208 } }, { "pelog", "Pelog, seven notes", 1, { 120, 258, 539, 675, 785, 943, 1205 } },
            { "bp", "Bohlen-Pierce, 13 steps", 0, { 146.304, 292.608, 438.913, 585.217, 731.521, 877.825, 1024.130, 1170.434, 1316.738, 1463.042, 1609.347, 1755.651, 1901.955 } } };
        for (auto& s : scales) if (a.size() > 1 && a[1] == s.id) { out.harmony.degrees = (int) s.cents.size(); std::copy (s.cents.begin(), s.cents.end(), out.harmony.cents.begin()); out.scaleName = s.name; global (GP::mtSystem, Tuning::Custom); global (GP::mtMap, s.map); return; }
        ok = false;
    }

    void word (const std::string& w)
    {
        if (w.find ('>') != std::string::npos) { connect (w); return; }
        if (const size_t eq = w.find ('='); eq != std::string::npos)
        {
            const auto id = w.substr (0, eq), v = w.substr (eq + 1);
            if (v[0] == '[') { const auto list = split (v.substr (1, v.size() - 2), ','); const int p = findVoiceParam (id); if (p < 0) { ok = false; return; } for (int i = 0; i < kNumVoices; ++i) one (i, p, std::strtod (list[(size_t) i % list.size()].c_str(), nullptr)); return; }
            a = { id, v }; const double x = num (1, 0); set (id, x); return;
        }
        a = split (w, ':'); const auto& k = a[0];
        static const std::vector<std::string> modes { "lin", "pm", "exp", "ring", "sync", "cross", "table" }, bWaves { "sin", "tri", "saw", "sqr", "wt" }, filters { "lp12", "lp24", "lp36", "hp", "bp", "notch", "comb", "form", "ladder", "sv" },
            tubes { "clean", "warm", "pentode", "starved" }, dists { "soft", "hard", "tube", "diode", "transistor", "fold", "foldback", "experimental" }, sides { "lp", "hp", "bp", "notch" }, chords { "own", "unison", "octaves", "fifths", "major", "minor", "sus", "quartal", "dissonant", "harmonics" },
            arps { "up", "down", "updown", "random", "played", "chord", "order" }, keys { "memory", "major", "minor", "sus2", "sus4", "maj7", "minor7", "dom7", "major9", "minor9", "dim", "aug", "fifths", "fourths", "cluster", "stack" },
            masters { "hall", "shimmer", "dark", "mtap", "tape", "sdel", "grain", "fshift", "chorus", "freeze", "glitch", "net" };
        if (k == "A") { waveA (1); voice (VP::aLevel, num (2, 0.6)); if (has (3)) voice (VP::aOct, num (3, 0)); }
        else if (k == "B") { voice (VP::bMode, pick (1, modes)); voice (VP::bAmount, num (2, 0.3)); voice (VP::bRatio, num (3, 1)); }
        else if (k == "Bl") { if (has (1)) a[1] = a[1] == "pul" ? "sqr" : a[1] == "rsaw" ? "saw" : a[1]; voice (VP::bWave, pick (1, bWaves)); voice (VP::bLevel, num (2, 0.4)); voice (VP::bOct, num (3, 0)); voice (VP::bFine, num (4, 0)); }
        else if (k == "C")
        {
            static const std::vector<std::string> noise { "white", "pink", "brown", "digital", "metal" }, grains { "glass", "choir", "machine", "live" }; const std::string t = has (1) ? a[1] : "";
            if (const int n = indexIn (noise, t); n >= 0) { voice (VP::cType, 1); voice (VP::cNoise, n); } else if (const int g = indexIn (grains, t); g >= 0) { voice (VP::cType, 2); voice (VP::gSource, g); }
            else voice (VP::cType, t == "res" ? 0 : t == "spec" ? 3 : t == "fb" ? 4 : t == "add" ? 5 : (ok = false, 0));
            voice (VP::cLevel, num (2, 0.5)); if (has (3)) voice (VP::cOct, num (3, 0));
        }
        else if (k == "R") { static constexpr int p[] = { VP::rDecay, VP::rDamp, VP::rExcite, VP::rMat, VP::rInharm }; for (size_t i = 0; i < 5; ++i) if (has (i + 1)) voice (p[i], num (i + 1, 0)); }
        else if (k == "G") { static constexpr int p[] = { VP::gSize, VP::gDens, VP::gPos, VP::gPitch, VP::gRand }; for (size_t i = 0; i < 5; ++i) if (has (i + 1)) voice (p[i], num (i + 1, 0)); }
        else if (k == "S") { static constexpr int p[] = { VP::sTilt, VP::sBlur, VP::sPeak, VP::sStretch }; for (size_t i = 0; i < 4; ++i) if (has (i + 1)) voice (p[i], num (i + 1, 0)); }
        else if (k == "X") { voice (VP::fAmount, num (1, 0.3)); voice (VP::fTone, num (2, 0.5)); }
        else if (k == "D") { voice (VP::dPart, num (1, 16)); voice (VP::dTilt, num (2, 0.5)); voice (VP::dOdd, num (3, 0)); }
        else if (k == "F") { voice (VP::fType, pick (1, filters)); voice (VP::fCut, num (2, 1000)); voice (VP::fRes, num (3, 0.1)); voice (VP::fDrive, num (4, 0)); }
        else if (k == "Fk") voice (VP::fKey, num (1, 0));
        else if (k == "Fe") { for (int i = 0; i < 4; ++i) voice (VP::feAttack + i, num ((size_t) i + 1, 0.3)); voice (VP::fEnv, num (5, 2)); }
        else if (k == "E") { voice (VP::aeAttack + 6, 0); for (int i = 0; i < 4; ++i) voice (VP::aeAttack + i, num ((size_t) i + 1, 0.3)); }
        else if (k == "Ep") { voice (VP::aeAttack + 6, 1); voice (VP::aeAttack, num (1, 0.001)); voice (VP::aeAttack + 1, num (2, 1)); voice (VP::aeAttack + 3, num (3, 0.5)); }
        else if (k == "M") { voice (VP::meDest, num (1, 0)); const double amount = num (2, 0); voice (VP::meAmount, std::abs (amount)); voice (VP::meAttack + 10, amount < 0); voice (VP::meAttack, std::max (0.0005, num (3, 0.005))); voice (VP::meAttack + 1, num (4, 0.5)); voice (VP::meAttack + 2, num (5, 0)); voice (VP::meAttack + 5, 0); }
        else if (k == "L1") lfo (VP::l1Wave, false); else if (k == "L2") lfo (VP::l2Wave, false); else if (k == "GL1") lfo (GP::gl1Wave, true); else if (k == "GL2") lfo (GP::gl2Wave, true);
        else if (k == "V1" || k == "V2")
        {
            const int b = k == "V1" ? VP::x1Type : VP::x2Type; int t = -1; const auto n = fxName (has (1) ? a[1] : ""); for (int i = 1; i < Fx::count; ++i) if (lower (voiceFx[i].name) == n) t = i;
            if (t < 0) { ok = false; return; }
            voice (b, t); for (int i = 0; i < 4; ++i) voice (b + 1 + i, num ((size_t) i + 3, voiceFx[t].ctl[i].def)); voice (b + 5, num (2, 0.5));
        }
        else if (k == "H") { const int m = pick (1, masters), b = GP::xHallOn + m * kMasterFxParamCount; global (b, 1); global (b + 6, num (2, 0.3)); for (int i = 0; i < 5; ++i) if (has ((size_t) i + 3)) global (b + 1 + i, num ((size_t) i + 3, 0.5)); }
        else if (k == "T") { global (GP::tbOn, 1); global (GP::tbType, pick (1, tubes)); global (GP::tbDrive, num (2, 0.3)); global (GP::tbMix, num (3, 1)); }
        else if (k == "Di") { global (GP::dsOn, 1); global (GP::dsMode, pick (1, dists)); global (GP::dsDrive, num (2, 0.3)); global (GP::dsMix, num (3, 1)); }
        else if (k == "MF") { global (GP::mfOn, 1); global (GP::mfMode, pick (1, sides)); global (GP::mfCut, num (2, 1000)); global (GP::mfRes, num (3, 0.1)); }
        else if (k == "dr") { const auto n = split (has (1) ? a[1] : "", ','); if (n.size() > kNumVoices) { ok = false; return; } for (size_t i = 0; i < n.size(); ++i) { one ((int) i, VP::drOn, 1); one ((int) i, VP::drNote, std::atof (n[i].c_str())); one ((int) i, VP::drPan, n.size() > 1 ? 1.2 * ((double) i / (double) (n.size() - 1) - 0.5) : 0); } }
        else if (k == "drall") { global (GP::gMode, 3); global (GP::drChord, pick (1, chords)); global (GP::drRoot, num (2, 36)); for (int i = 0; i < kNumVoices; ++i) one (i, VP::drPan, (i & 1 ? 1 : -1) * 0.11 * i); }
        else if (k == "arp") { global (GP::arOn, 1); global (GP::arMode, pick (1, arps)); global (GP::arDiv, num (2, 15)); global (GP::arOct, num (3, 1)); global (GP::arGate, num (4, 0.5)); }
        else if (k == "ch") { global (GP::chOn, 1); global (GP::chType, pick (1, keys)); global (GP::chNotes, num (2, 4)); global (GP::chStrum, num (3, 0)); global (GP::chSpread, num (4, 0)); }
        else if (k == "gen") { global (GP::gMode, 7); global (GP::gnDensity, num (1, 0.4)); global (GP::gnScale, num (2, 4)); global (GP::gnRoot, num (3, 48)); global (GP::gnDiv, num (4, 12)); global (GP::gnMutate, num (5, 0.3)); out.needsPlay = true; }
        else if (k == "seq") { int lo, hi; range (has (1) ? a[1] : "", lo, hi); const int len = (int) num (4, 16); for (int v = lo; v <= hi; ++v) { sequencer (v, len, 15); generateSequence (out.sound.sequences.seq[(size_t) v], 32, (int) num (2, 0), (int) num (3, 48), num (5, 0.5), (uint64_t) num (6, 1) * 31 + (uint64_t) v); } }
        else if (k == "line")
        {
            int lo, hi; range (has (1) ? a[1] : "", lo, hi); const auto n = split (a.back(), ','); if (n.size() > (size_t) kMaxSteps || a.size() != 5) { ok = false; return; }
            for (int v = lo; v <= hi; ++v) { sequencer (v, (int) n.size(), num (2, 15)); for (size_t i = 0; i < n.size(); ++i) { auto& s = out.sound.sequences.seq[(size_t) v].steps[i]; const int note = std::atoi (n[i].c_str()); s.gate = note > 0; if (note) s.note = note; s.length = (float) num (3, 0.5); s.accent = note && i % 4 == 0; s.velocity = i % 4 == 0 ? 0.9f : 0.65f; } }
        }
        else if (k == "euc")
        {
            int lo, hi; range (has (1) ? a[1] : "", lo, hi);
            for (int v = lo; v <= hi; ++v) { sequencer (v, (int) num (4, 16), num (6, 15)); one (v, VP::sqMode, 5); one (v, VP::sqPulses, num (3, 4)); one (v, VP::sqRotate, num (5, 0)); int i = 0; for (auto& s : out.sound.sequences.seq[(size_t) v].steps) { s.gate = true; s.note = (int) num (2, 48); s.velocity = i % 3 == 0 ? 0.95f : 0.65f; s.accent = i % 4 == 0; s.mod = (float) hashRandom (i, (uint64_t) v + 9); s.length = 0.5f; ++i; } }
        }
        else if (k == "tune") tune();
        else ok = false;
    }
};
} // namespace

std::string buildPreset (const std::string& recipe, FactorySound& out)
{
    out = FactorySound(); out.harmony = HarmonyData();
    if (! recipe.empty() && recipe[0] == '=')
    {
        for (auto& p : starterPatches()) if (recipe.substr (1) == p.name) { applyPatch (p, out.sound.params); out.sound.mods = patchWiring (p); if (p.sequences) { out.sound.sequences = p.sequences(); out.needsPlay = true; } out.needsPlay |= out.sound.params.global[GP::gMode] == 7; return {}; }
        return recipe;
    }
    Reader r { out };
    // Words for all voices first, then those for single voices, so that the order of writing does not matter.
    for (int pass = 0; pass < 2; ++pass) for (auto& whole : split (recipe, ' '))
    {
        if (whole.empty()) continue;
        std::string w = whole; r.first = 0; r.last = kNumVoices - 1; const size_t eq = w.find ('='); bool single = eq != std::string::npos && eq + 1 < w.size() && w[eq + 1] == '[';
        if (w[0] >= '1' && w[0] <= '8') { const size_t dot = w.find ('.'); if (dot == std::string::npos) return whole; r.range (w.substr (0, dot), r.first, r.last); w = w.substr (dot + 1); single = true; }
        if (single != (pass == 1)) continue;
        r.word (w); if (! r.ok) return whole;
    }
    bool wheel = false; for (auto& c : out.sound.mods.slots) wheel |= c.source == ModSrc::ModWheel;
    if (! wheel) { r.word ("wheel>f_cutoff=.18"); }   // the wheel always does something
    return r.ok ? std::string() : recipe;
}

const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> bank = []
    {
        std::vector<FactoryPreset> b;
        for (int c = 0; c < kNumPresetCategories; ++c) for (auto& l : split (bankText[c], '\n'))
        {
            const auto f = split (l, '|'); if (f.size() != 3) continue;
            FactoryPreset p; p.name = f[0]; p.tags = f[1]; p.recipe = f[2]; p.category = c; if (! p.recipe.empty() && p.recipe.back() == '\r') p.recipe.pop_back();
            if (b.size() < std::size (levels)) p.volume = levels[b.size()];
            b.push_back (std::move (p));
        }
        return b;
    }();
    return bank;
}

std::string buildFactory (int i, FactorySound& out)
{
    const auto& p = factoryPresets()[(size_t) i]; const auto error = buildPreset (p.recipe, out);
    // A volume above the control's range continues at the output of the voice effects.
    out.sound.params.global[GP::gVolume] = std::min (p.volume, 12.0); const double rest = std::min (24.0, p.volume - 12.0);
    if (rest > 0) for (auto& v : out.sound.params.voice) { if (v[VP::x1Type] > 0) v[VP::x1Out] = rest; else if (v[VP::x2Type] > 0) v[VP::x2Out] = rest; else { v[VP::x2Type] = 35; v[VP::x2Mix] = 0; v[VP::x2Out] = rest; } }
    return error;
}
} // namespace qe
