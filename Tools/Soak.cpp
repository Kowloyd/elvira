// Plays the engine for hours of audio time the way a restless user would: random keys, pedals,
// presets, knobs, sequences, scales, tables, morphs and block sizes. Changes come from a second
// thread, as they do from an interface.
//   qex_soak [audio minutes = 1] [seed = 1]
#include "Core/SynthEngine.h"
#include "Oscillators/WavetableEditing.h"
#include "Presets/FactoryPresets.h"
#include <chrono>
#include <cstdio>
#include <memory>
#include <mutex>
#include <thread>
#if defined(__linux__)
 #include <unistd.h>
static long memoryKb() { long pages = 0, resident = 0; if (FILE* f = std::fopen ("/proc/self/statm", "r")) { if (std::fscanf (f, "%ld %ld", &pages, &resident) != 2) resident = 0; std::fclose (f); } return resident * (sysconf (_SC_PAGESIZE) / 1024); }
#else
static long memoryKb() { return 0; }
#endif
using namespace qe;

int main (int argc, char** argv)
{
    const double minutes = argc > 1 ? std::atof (argv[1]) : 1; const uint64_t seed = argc > 2 ? (uint64_t) std::atoll (argv[2]) : 1;
    auto e = std::make_unique<SynthEngine>(); double fs = 48000; e->prepare (fs);

    // The interface: hands over parameters under a lock (a host does this without one) and everything else through the engine's own lock-free boxes.
    std::mutex m; auto shared = std::make_unique<ParamSnapshot>(); std::atomic<bool> stop { false }; std::atomic<long> audioBlocks { 0 }, changes { 0 };
    std::thread interface ([&]
    {
        Rng r; r.seed (seed * 7 + 1); auto pick = [&r] (int n) { return (int) (r.uni() * n); }; auto s = std::make_unique<FactorySound>(); auto pair = std::make_unique<MorphPair>(); std::vector<std::shared_ptr<Wavetable>> tables; long seen = 0;
        while (! stop)
        {
            while (! stop && audioBlocks.load() < seen + 20) std::this_thread::sleep_for (std::chrono::microseconds (100));   // keeps step with the audio, however fast it runs
            seen = audioBlocks.load(); ++changes; const int what = pick (100);
            if (what < 6)
            {
                buildFactory (pick ((int) factoryPresets().size()), *s); { const std::lock_guard<std::mutex> lock (m); *shared = s->sound.params; auto& g = shared->global; g[GP::gPlay] = pick (3) > 0; g[GP::gClock] = 2; g[GP::gBpm] = 40 + r.uni() * 200; g[GP::gQuality] = pick (12) == 0 ? 2 : pick (3) == 0 ? 0 : 1; }
                e->setModulation (s->sound.mods); e->setSequences (s->sound.sequences); e->setEffectOrder (s->sound.order); e->setHarmony (s->harmony);
            }
            else if (what < 70) { const std::lock_guard<std::mutex> lock (m); const int i = pick (VP::count); const auto& d = voiceParams[(size_t) i]; double v = lerp (d.min, d.max, r.uni()); if (d.kind != Kind::Float) v = std::round (v); if (pick (2)) shared->setAllVoices (i, v); else shared->voice[(size_t) pick (kNumVoices)][(size_t) i] = v; }
            else if (what < 88) { const std::lock_guard<std::mutex> lock (m); const int i = pick (GP::count); if (i != GP::gQuality && i != GP::gClock && i != GP::gVolume && i != GP::gTune) { const auto& d = globalParams[(size_t) i]; double v = lerp (d.min, d.max, r.uni()); if (d.kind != Kind::Float) v = std::round (v); shared->global[(size_t) i] = v; } }
            else if (what < 92) { auto& c = s->sound.mods.slots[(size_t) pick (24)]; c.on = pick (4) > 0; c.source = 1 + pick (ModSrc::count - 1); c.dest = pick (3) ? pick (VP::count) : ModDst::Global + pick (GP::count); if (! ModDst::valid (c.dest)) c.dest = VP::fCut; c.amount = r.bi(); c.sourceVoice = pick (9); c.targetVoice = pick (9); e->setModulation (s->sound.mods); }
            else if (what < 94) { for (auto& q : s->sound.sequences.seq) generateSequence (q, 32, pick (8), 30 + pick (40), r.uni(), r.next()); e->setSequences (s->sound.sequences); }
            else if (what < 96) { WaveEdit::Table t; for (int i = 0; i < 4; ++i) t.push_back (WaveEdit::shape ((WaveEdit::Shape) pick (WaveEdit::numShapes), r.next())); const auto flat = WaveEdit::flatten (t); tables.push_back (Wavetable::fromAudio (flat.data(), (int) flat.size(), WaveEdit::kSize)); e->setUserWavetable (tables.back().get()); if (tables.size() > 12) { const unsigned at = e->blockCount(); while (! stop && e->blockCount() - at < 3) std::this_thread::sleep_for (std::chrono::microseconds (100)); if (! stop) tables.erase (tables.begin(), tables.end() - 2); } }
            else if (what < 98) { auto a = std::make_unique<FactorySound>(); buildFactory (pick (300), *a); pair->a = a->sound; buildFactory (pick (300), *a); pair->b = a->sound; pair->ready = true; e->setMorph (*pair); const std::lock_guard<std::mutex> lock (m); shared->global[GP::mphOn] = pick (2); shared->global[GP::mph] = r.uni(); }
            else { std::swap (s->sound.order[(size_t) pick (12)], s->sound.order[(size_t) pick (12)]); e->setEffectOrder (s->sound.order); }
        }
        const unsigned at = e->blockCount(); (void) at; e->setUserWavetable (nullptr);
    });

    Rng r; r.seed (seed); auto pick = [&r] (int n) { return (int) (r.uni() * n); }; std::vector<double> l (2048), o (2048), late; std::vector<Event> ev; double played = 0, cpu = 0, peak = 0, slowest = 0; long blocks = 0, bad = 0, memoryStart = 0, memoryMost = 0; int problems = 0; double nextReport = 60;
    while (played < minutes * 60)
    {
        const int n = pick (20) == 0 ? 1 + pick (2047) : 64 << pick (5); ev.clear();
        for (int k = pick (3); k > 0; --k) { const int t = pick (12), ch = pick (8); ev.push_back ({ t < 5 ? Event::NoteOn : t < 9 ? Event::NoteOff : t == 9 ? Event::PitchBend : t == 10 ? Event::Pressure : Event::Controller, pick (n), ch, t == 11 ? (pick (4) ? 1 : 64) : 20 + pick (90), t == 9 ? r.bi() : r.uni() }); }
        std::sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return a.offset < b.offset; }); { const std::lock_guard<std::mutex> lock (m); e->params = *shared; }
        const auto start = std::chrono::steady_clock::now(); e->process (l.data(), o.data(), n, ev.data(), (int) ev.size()); const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        for (size_t i = 0; i < (size_t) n; ++i) { if (! std::isfinite (l[i] + o[i])) { ++bad; break; } peak = std::max ({ peak, std::abs (l[i]), std::abs (o[i]) }); }
        cpu += took; played += n / fs; ++blocks; ++audioBlocks; if (n >= 128) slowest = std::max (slowest, took / (n / fs));
        if (played > 30 && memoryStart == 0) memoryStart = memoryKb();
        memoryMost = std::max (memoryMost, memoryStart ? memoryKb() : 0);
        // Now and then everything is released. Voices must end and the output must become quiet.
        if (blocks % 40000 == 0)
        {
            auto quiet = std::make_unique<ParamSnapshot>(); quiet->setAllVoices (VP::aeRelease, 0.02); std::vector<Event> off; for (int c = 0; c < 16; ++c) for (int cc : { 64, 123 }) off.push_back ({ Event::Controller, 0, c, cc, 0 });
            for (int k = 0; k < 4000; ++k) { e->params = *quiet; e->process (l.data(), o.data(), 512, off.data(), k == 0 ? (int) off.size() : 0); } double rest = 0; for (size_t i = 0; i < 512; ++i) rest = std::max (rest, std::abs (l[i]));
            if (e->activeVoices() > 0 || rest > 1e-3) { ++problems; std::printf ("  %.0f s: %d voices left, output %.5f\n", played, e->activeVoices(), rest); }
        }
        if (played > nextReport) { nextReport += std::max (60.0, minutes * 6); std::printf ("  %5.0f min  cpu %.1f %%  peak %.3f  memory %ld kB  changes %ld\n", played / 60, 100 * cpu / played, peak, memoryKb(), changes.load()); std::fflush (stdout); }
    }
    stop = true; interface.join();
    const bool grows = memoryStart > 0 && memoryMost > memoryStart + 200000;
    std::printf ("%.0f minutes, %ld blocks, %ld changes, average load %.1f %%, slowest block %.0f %%, peak %.3f, memory %ld to %ld kB, invalid blocks %ld, hanging %d\n", played / 60, blocks, changes.load(), 100 * cpu / played, 100 * slowest, peak, memoryStart, memoryMost, bad, problems);
    const bool ok = bad == 0 && problems == 0 && peak <= 1.0 && ! grows; std::printf (ok ? "passed\n" : "FAILED\n"); return ok ? 0 : 1;
}
