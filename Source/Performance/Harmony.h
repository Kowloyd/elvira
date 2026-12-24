#pragma once
#include "../Core/Math.h"
#include <array>
#include <cstdlib>
#include <string>

namespace qe
{
// Edited by the user, copied as a whole to the audio thread.
struct HarmonyData
{
    std::array<double, 128> cents {};   // custom scale: degrees above the root; the last one is the period
    int degrees = 0;
    std::array<int, 8> memory { 0, 4, 7, 11, 0, 0, 0, 0 };   // chord memory, semitones or scale steps
    int memoryCount = 4;
};

// Parses a Scala .scl file. Returns an empty string, or what is wrong with it.
inline std::string parseScala (const std::string& text, HarmonyData& out, std::string* title = nullptr)
{
    std::vector<std::string> lines; std::string line;
    for (char c : text + "\n") { if (c == '\n') { if (! line.empty() && line.back() == '\r') line.pop_back(); if (line.empty() || line[0] != '!') lines.push_back (line); line.clear(); } else line += c; }
    if (lines.size() < 2) return "The file is too short.";
    const int n = std::atoi (lines[1].c_str());
    if (n < 1 || n > 127) return "The scale must have 1 to 127 notes.";
    HarmonyData h = out; h.degrees = 0;
    for (size_t i = 2; i < lines.size() && h.degrees < n; ++i)
    {
        const size_t a = lines[i].find_first_not_of (" \t"); if (a == std::string::npos) continue;
        const std::string s = lines[i].substr (a, lines[i].find_first_of (" \t", a) - a); double c;
        if (s.find ('.') != std::string::npos) c = std::strtod (s.c_str(), nullptr);          // cents
        else { const double p = std::strtod (s.c_str(), nullptr); const size_t q = s.find ('/'); const double d = q == std::string::npos ? 1.0 : std::strtod (s.c_str() + q + 1, nullptr); if (p <= 0 || d <= 0) return "Line \"" + s + "\" is not a pitch."; c = 1200.0 * std::log2 (p / d); }
        if (! std::isfinite (c) || std::abs (c) > 20000) return "Line \"" + s + "\" is not a pitch.";
        h.cents[(size_t) h.degrees++] = c;
    }
    if (h.degrees != n) return "The file lists fewer notes than it announces.";
    if (h.cents[(size_t) n - 1] <= 0) return "The last note must lie above the first.";
    if (title) *title = lines[0];
    out = h; return {};
}

// Maps keys to pitches. Pitch is in semitones, as MIDI note numbers with fractions.
class Tuning
{
public:
    enum System { Tet12, Tet19, Tet24, Tet31, Custom };
    enum Map { Steps, Nearest };   // each key is the next degree, or the degree closest to the key's usual pitch

    void update (int system, int map, int root, const HarmonyData& h) noexcept
    {
        static constexpr int divisions[4] = { 12, 19, 24, 31 };
        plain = system == Tet12 || (system == Custom && h.degrees == 0);
        if (plain) { for (int i = 0; i < 128; ++i) table[(size_t) i] = i; return; }
        if (system < Custom) { count = divisions[system]; for (int i = 0; i < count; ++i) degree[(size_t) i] = 12.0 * i / count; period = 12; }
        else { count = h.degrees; period = h.cents[(size_t) count - 1] / 100; degree[0] = 0; for (int i = 1; i < count; ++i) degree[(size_t) i] = h.cents[(size_t) i - 1] / 100; }
        base = 60 + root;
        for (int i = 0; i < 128; ++i) table[(size_t) i] = clamp (map == Steps ? at (i - base) : quantize (i), -24.0, 160.0);
    }
    bool isPlain() const noexcept { return plain; }
    double pitch (int note) const noexcept { return table[(size_t) std::clamp (note, 0, 127)]; }
    double quantize (double p) const noexcept   // closest degree of the scale
    {
        if (plain) return std::round (p);
        const int o = (int) std::floor ((p - base) / period); double best = p, d = 1e9;
        for (int k = o - 1; k <= o + 1; ++k) for (int i = 0; i < count; ++i) { const double q = base + k * period + degree[(size_t) i]; if (std::abs (q - p) < d) { d = std::abs (q - p); best = q; } }
        return best;
    }
private:
    double at (int step) const noexcept { const int o = (int) std::floor ((double) step / count); return base + o * period + degree[(size_t) (step - o * count)]; }
    std::array<double, 128> table {}, degree {}; double period = 12, base = 60; int count = 12; bool plain = true;
};

// Turns one key into a chord.
struct ChordEngine
{
    enum Type { Memory, Major, Minor, Sus2, Sus4, Maj7, Min7, Dom7, Maj9, Min9, Dim7, Aug, Fifths, Fourths, Cluster, Stack, numTypes };
    struct Settings { int type = Major, inversion = 0, notes = 4, interval = 5; double spread = 0, random = 0; };
    struct Chord { std::array<int, 8> note {}; int count = 0; };

    static void sortFirst (std::array<int, 8>& a, int n) noexcept { for (int i = 1; i < std::min (n, 8); ++i) for (int k = i; k > 0 && a[(size_t) k] < a[(size_t) k - 1]; --k) std::swap (a[(size_t) k], a[(size_t) k - 1]); }
    static Chord build (int key, const Settings& s, const HarmonyData& h, Rng& rng) noexcept
    {
        static constexpr int shapes[numTypes][5] = { { 0, 0, 0, 0, 0 }, { 0, 4, 7, 12, 16 }, { 0, 3, 7, 12, 15 }, { 0, 2, 7, 12, 14 }, { 0, 5, 7, 12, 17 }, { 0, 4, 7, 11, 12 }, { 0, 3, 7, 10, 12 }, { 0, 4, 7, 10, 12 }, { 0, 4, 7, 11, 14 }, { 0, 3, 7, 10, 14 },
            { 0, 3, 6, 9, 12 }, { 0, 4, 8, 12, 16 }, { 0, 7, 12, 19, 24 }, { 0, 5, 10, 15, 20 }, { 0, 1, 2, 3, 4 }, { 0, 0, 0, 0, 0 } };
        int type = s.type; if (s.random > 0 && rng.uni() < s.random) type = 1 + (int) (rng.uni() * (numTypes - 2));
        std::array<int, 8> iv {}; const int n = std::clamp (s.notes, 1, 8);
        for (int i = 0; i < n; ++i)
        {
            if (type == Memory) { const int m = std::max (1, h.memoryCount); iv[(size_t) i] = h.memory[(size_t) (i % m)] + 12 * (i / m); }
            else if (type == Stack) iv[(size_t) i] = i * s.interval;
            else iv[(size_t) i] = i < 5 ? shapes[type][i] : shapes[type][i - 4] + (type == Cluster ? 4 : 12);
        }
        // Inversion moves the lowest notes up, or the highest down, by octaves.
        for (int k = 0; k < std::abs (s.inversion); ++k)
        {
            sortFirst (iv, n);
            if (s.inversion > 0) iv[0] += 12 * std::max (1, (iv[(size_t) n - 1] - iv[0] + 11) / 12); else iv[(size_t) n - 1] -= 12 * std::max (1, (iv[(size_t) n - 1] - iv[0] + 11) / 12);
        }
        sortFirst (iv, n);
        for (int i = 1; i < n; i += 2) iv[(size_t) i] += 12 * (int) std::lround (s.spread * 2);   // open voicing: every second note rises
        Chord c;
        for (int i = 0; i < n; ++i)
        {
            const int note = key + iv[(size_t) i]; bool twice = note < 0 || note > 127; for (int k = 0; k < c.count; ++k) twice |= c.note[(size_t) k] == note;
            if (! twice) c.note[(size_t) c.count++] = note;
        }
        if (c.count == 0) c.note[(size_t) c.count++] = key;
        return c;
    }
};

// Interval tables for drones that follow a common root.
inline int droneInterval (int chord, int index) noexcept
{
    static constexpr int t[9][8] = { { 0, 0, 0, 0, 0, 0, 0, 0 }, { 0, 12, -12, 24, 0, 12, -12, 24 }, { 0, 7, 12, 19, -12, 24, -5, 31 }, { 0, 7, 12, 16, 19, -12, 24, 28 }, { 0, 7, 12, 15, 19, -12, 24, 27 },
        { 0, 5, 12, 17, 19, -12, 24, 29 }, { 0, 7, 10, 14, 17, -12, 22, 26 }, { 0, 1, 7, 13, 12, -12, 6, 25 }, { 0, 12, 19, 24, 28, 31, 34, 36 } };
    return t[std::clamp (chord, 0, 8)][index & 7];
}
} // namespace qe
