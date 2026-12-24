// Plays every factory preset, measures it and compares all of them with one another.
// qex_presets            checks (used by ctest)
// qex_presets levels F   writes the volume of each preset to file F
// qex_presets speed      measures the processor load
// qex_presets report     prints measurements and nearest neighbours
#include "Core/SynthEngine.h"
#include "Presets/FactoryPresets.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <set>
#include <thread>
using namespace qe;

struct Measure { bool ok = false; std::string error; double loud = -200, peak = 0, dc = 0, tail = -200; std::vector<double> f; };

static Measure play (const FactorySound& s, int category, bool full)
{
    Measure m; auto e = std::make_unique<SynthEngine>(); auto& g = e->params.global; e->params = s.sound.params; g[GP::gQuality] = full ? 1 : 0; g[GP::gClock] = 2; g[GP::gBpm] = 112; g[GP::gPlay] = s.needsPlay;
    constexpr double fs = 48000; e->prepare (fs); e->setModulation (s.sound.mods); e->setSequences (s.sound.sequences); e->setEffectOrder (s.sound.order); e->setHarmony (s.harmony);
    // Keys as somebody would play them: long chords, or a phrase; drones and machines also get a few.
    std::vector<Event> ev; const bool phrase = category == 4 || category == 5 || category == 6; auto note = [&] (double t, double len, int n) { ev.push_back ({ Event::NoteOn, (int) (t * fs), 0, n, 0.8 }); ev.push_back ({ Event::NoteOff, (int) ((t + len) * fs), 0, n, 0 }); };
    if ((! s.needsPlay || s.sound.params.global[GP::arOn] > 0.5) && s.sound.params.global[GP::gMode] != 3) { if (phrase) { note (0, 0.7, 48); note (0, 0.7, 60); note (0.8, 0.6, 63); note (1.5, 0.6, 67); note (2.2, 1.2, 55); note (2.2, 1.2, 72); } else { note (0, 3.4, 45); note (0.05, 3.4, 57); note (0.1, 3.4, 64); } }
    std::sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return a.offset < b.offset; });
    const int total = (int) (5 * fs), block = 480; std::vector<double> l ((size_t) block), r ((size_t) block); constexpr int N = 2048; Fft fft; fft.setSize (N); std::vector<double> ring; ring.reserve ((size_t) total); double side = 0, mid = 0; size_t k = 0;
    for (int p = 0; p < total; p += block)
    {
        std::vector<Event> now; while (k < ev.size() && ev[k].offset < p + block) { auto x = ev[k++]; x.offset -= p; now.push_back (x); }
        e->process (l.data(), r.data(), block, now.data(), (int) now.size());
        for (size_t i = 0; i < (size_t) block; ++i) { if (! std::isfinite (l[i] + r[i])) { m.error = "not finite"; return m; } m.peak = std::max ({ m.peak, std::abs (l[i]), std::abs (r[i]) }); const double x = 0.5 * (l[i] + r[i]), y = 0.5 * (l[i] - r[i]); mid += x * x; side += y * y; m.dc += x; ring.push_back (std::sqrt (0.5 * (l[i] * l[i] + r[i] * r[i])) * (x < 0 ? -1 : 1)); }
    }
    // Loudness of the louder half of 100 ms windows; the features describe tone, movement and shape.
    std::vector<double> win; for (size_t i = 0; i + 4800 <= ring.size(); i += 4800) { double q = 0; for (size_t j = 0; j < 4800; ++j) q += ring[i + j] * ring[i + j]; win.push_back (q / 4800); }
    auto sorted = win; std::sort (sorted.rbegin(), sorted.rend()); double top = 0; for (size_t i = 0; i < sorted.size() / 2; ++i) top += sorted[i]; m.loud = 10 * std::log10 (top / (double) (sorted.size() / 2) + 1e-20);
    m.dc = std::abs (m.dc / total); m.ok = true;
    constexpr int B = 20; std::vector<std::array<double, B>> spec; for (size_t at = 0; at + N <= ring.size(); at += 4800)
    {
        std::vector<std::complex<double>> x ((size_t) N); for (size_t i = 0; i < (size_t) N; ++i) x[i] = ring[at + i] * (0.5 - 0.5 * std::cos (kTwoPi * (double) i / N)); fft.forward (x.data());
        std::array<double, B> b {}; for (size_t q = 1; q < (size_t) N / 2; ++q) { const double hz = (double) q * fs / N; const int c = std::clamp ((int) (std::log2 (hz / 30) * 2.1), 0, B - 1); b[(size_t) c] += std::norm (x[q]); } for (auto& v : b) v = 10 * std::log10 (v + 1e-7); spec.push_back (b);
    }
    double mean = 0; std::array<double, B> avg {}, var {}; for (auto& b : spec) for (size_t i = 0; i < B; ++i) avg[i] += b[i] / (double) spec.size(); for (double v : avg) mean += v / B; for (auto& b : spec) for (size_t i = 0; i < B; ++i) var[i] += (b[i] - avg[i]) * (b[i] - avg[i]) / (double) spec.size();
    for (double v : avg) m.f.push_back ((v - mean) / 10); for (double v : var) m.f.push_back (std::sqrt (v) / 10);
    const double all = sorted.empty() ? 1 : sorted[0] + 1e-12; for (size_t i = 0; i < win.size(); i += 2) m.f.push_back (std::sqrt (win[i] / all) * 1.2);
    double flux = 0; for (size_t i = 1; i < spec.size(); ++i) for (size_t j = 0; j < B; ++j) flux += std::abs (spec[i][j] - spec[i - 1][j]) / (double) (spec.size() * B); m.f.push_back (flux / 4); m.f.push_back (std::sqrt (side / (mid + side + 1e-12)) * 2);
    return m;
}

// Load of one core with eight held notes, 48 kHz, Normal, 256-sample blocks; best of three, so that other programs disturb less.
static int speed()
{
    double sum = 0, most = 0; int n = 0; std::string name;
    for (int i = 0; i < (int) factoryPresets().size(); i += 7)
    {
        double best = 1e9; FactorySound s; buildFactory (i, s);
        for (int rep = 0; rep < 3; ++rep)
        {
            auto e = std::make_unique<SynthEngine>(); e->params = s.sound.params; auto& g = e->params.global; g[GP::gClock] = 2; g[GP::gPlay] = s.needsPlay; e->prepare (48000); e->setModulation (s.sound.mods); e->setSequences (s.sound.sequences); e->setEffectOrder (s.sound.order); e->setHarmony (s.harmony);
            double l[256], r[256]; std::vector<Event> ev; for (int k = 0; k < 8; ++k) ev.push_back ({ Event::NoteOn, 0, 0, 36 + k * 5, 0.8 });
            for (int k = 0; k < 20; ++k) e->process (l, r, 256, ev.data(), k == 0 ? 8 : 0);
            const auto start = std::chrono::steady_clock::now(); for (int k = 0; k < 100; ++k) e->process (l, r, 256, nullptr, 0);
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() / (100 * 256 / 48000.0) * 100);
        }
        sum += best; ++n; if (best > most) { most = best; name = factoryPresets()[(size_t) i].name; }
    }
    std::printf ("average load %.1f %% of a core, highest %.1f %% (%s), %d presets\n", sum / n, most, name.c_str(), n); return 0;
}

int main (int argc, char** argv)
{
    if (argc > 1 && std::string (argv[1]) == "speed") return speed();
    const std::string mode = argc > 1 ? argv[1] : ""; const auto& bank = factoryPresets(); int failures = 0; auto check = [&] (bool ok, const std::string& t) { if (! ok) { ++failures; std::printf ("  FAIL  %s\n", t.c_str()); } };
    std::array<int, kNumPresetCategories> count {}; std::set<std::string> names, recipes; for (auto& p : bank) { ++count[(size_t) p.category]; check (names.insert (p.name).second, "name used twice: " + p.name); check (recipes.insert (p.recipe).second, "recipe used twice: " + p.name); check (! p.tags.empty(), "no tags: " + p.name); }
    check (bank.size() == 300, std::to_string (bank.size()) + " presets"); for (int c = 0; c < kNumPresetCategories; ++c) check (count[(size_t) c] == presetCategories[c].count, std::string (presetCategories[c].name) + ": " + std::to_string (count[(size_t) c]));
    std::vector<Measure> m (bank.size()); std::atomic<size_t> next { 0 };
    auto work = [&] { for (size_t i; (i = next++) < bank.size();) { FactorySound s; const auto err = buildFactory ((int) i, s); if (! err.empty()) { m[i].error = "does not understand \"" + err + "\""; continue; } m[i] = play (s, bank[i].category, mode == "levels" || mode == "report"); } };
    std::vector<std::thread> threads; for (unsigned t = 0; t < std::max (1u, std::min (4u, std::thread::hardware_concurrency())); ++t) threads.emplace_back (work); for (auto& t : threads) t.join();
    if (mode == "levels")
    {
        FILE* out = std::fopen (argv[2], "w"); for (size_t i = 0; i < m.size(); ++i) { if (! m[i].ok) std::printf ("  %s: %s\n", bank[i].name.c_str(), m[i].error.c_str());
            // Same loudness for all, but the peak stays below -1.5 dB. Percussive sounds may be softer on average.
            const double byLoud = bank[i].volume + (-19.0 - m[i].loud), byPeak = bank[i].volume + (-1.5 - 20 * std::log10 (m[i].peak + 1e-9)); std::fprintf (out, "%.1f,%s", clamp (std::min (byLoud, byPeak), -30.0, 36.0), i % 15 == 14 ? "\n" : " "); if (std::min (byLoud, byPeak) > 36) std::printf ("  too soft: %s, loudness %.1f, peak %.2f now\n", bank[i].name.c_str(), m[i].loud, m[i].peak); }
        std::fclose (out); return failures ? 1 : 0;
    }
    double closest = 1e9; std::string pair; double softest = 0, loudest = -99;
    struct Near { double d; size_t a, b; }; std::vector<Near> nears;
    for (size_t i = 0; i < m.size(); ++i)
    {
        const auto& x = m[i]; char t[200]; std::snprintf (t, sizeof t, "%s: loudness %.1f dB, peak %.2f, offset %.4f", bank[i].name.c_str(), x.loud, x.peak, x.dc); if (mode == "report") std::printf ("%3zu %s\n", i, t);
        check (x.ok, bank[i].name + ": " + x.error); if (! x.ok) continue; check (x.loud > -44 && x.peak > 0.15 && x.loud < -9 && x.peak <= 1.0 && x.dc < 0.01, t); softest = std::min (softest, x.loud); loudest = std::max (loudest, x.loud);
        for (size_t j = 0; j < i; ++j) if (m[j].ok) { double d = 0; for (size_t k = 0; k < x.f.size(); ++k) d += (x.f[k] - m[j].f[k]) * (x.f[k] - m[j].f[k]); nears.push_back ({ std::sqrt (d), i, j }); }
    }
    std::sort (nears.begin(), nears.end(), [] (auto& a, auto& b) { return a.d < b.d; }); if (! nears.empty()) { closest = nears[0].d; pair = bank[nears[0].a].name + " / " + bank[nears[0].b].name; }
    if (mode == "report") for (size_t i = 0; i < 40 && i < nears.size(); ++i) std::printf ("near %.2f  %s / %s\n", nears[i].d, bank[nears[i].a].name.c_str(), bank[nears[i].b].name.c_str());
    check (closest > 1.0, "too similar: " + pair);
    std::printf ("%zu presets, loudness %.1f to %.1f dB, closest pair %.2f (%s), typical distance %.2f\n%d failed\n", bank.size(), softest, loudest, closest, pair.c_str(), nears.empty() ? 0 : nears[nears.size() / 2].d, failures);
    return failures ? 1 : 0;
}
