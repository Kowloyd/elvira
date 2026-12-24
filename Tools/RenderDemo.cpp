// Renders the starter patches to one 24-bit stereo WAV file, using the real engine.
#include "Core/SynthEngine.h"
#include "Presets/StarterPatches.h"
#include <cstdio>
#include <cstring>

using namespace qe;

int main (int argc, char** argv)
{
    const char* path = argc > 1 ? argv[1] : "demo.wav";
    const double fs = 48000;
    struct Note { double t, len; int n; double v; };
    struct Part { const char* patch; double seconds; std::vector<Note> notes; };
    const std::vector<Part> parts {
        { "Queen's Drone", 13, { { 0, 9, 36, .8 }, { .8, 8.2, 43, .7 }, { 2, 7, 50, .7 }, { 4, 5, 53, .6 } } },
        { "Iron Bell", 8, { { 0, 2, 60, .9 }, { .75, 2, 67, .6 }, { 1.5, 2, 63, .7 }, { 2.6, 2, 55, .9 }, { 3.4, 2, 70, .5 }, { 4.2, 2, 48, 1 } } },
        { "Rust Choir", 11, { { 0, 5, 48, .8 }, { 0, 5, 55, .7 }, { 0, 5, 63, .7 }, { 4.8, 4, 46, .8 }, { 4.8, 4, 53, .7 }, { 4.8, 4, 62, .7 } } },
        { "Cable Growl", 6.5, { { 0, .5, 36, 1 }, { .5, .25, 36, .7 }, { .75, .5, 39, .9 }, { 1.25, .5, 34, 1 }, { 1.75, .75, 41, .9 }, { 2.5, .5, 36, 1 }, { 3, .25, 48, .8 }, { 3.25, 2.2, 29, 1 } } },
        { "Comb Pluck", 6, { { 0, .3, 60, .9 }, { .25, .3, 67, .7 }, { .5, .3, 72, .8 }, { .75, .3, 75, .7 }, { 1, .3, 58, .9 }, { 1.25, .3, 65, .7 }, { 1.5, .3, 70, .8 }, { 1.75, .3, 74, .7 }, { 2, 2, 48, 1 }, { 2, 2, 60, .8 }, { 2, 2, 67, .8 } } },
        { "Glass Dust", 9, { { 0, 5.5, 57, .8 }, { .6, 5, 64, .7 }, { 1.4, 4.4, 71, .7 } } },
        { "Sync Blade", 5.5, { { 0, 1.6, 45, 1 }, { 1.7, 1, 48, .9 }, { 2.8, 2, 40, 1 } } },
        { "Broken Radio", 6, { { 0, 5, 45, .8 }, { 1.5, 3.5, 52, .7 } } },
        { "Folded Organ", 7, { { 0, 2, 52, .8 }, { 0, 2, 59, .7 }, { 0, 2, 67, .7 }, { 2.1, 3.6, 50, .8 }, { 2.1, 3.6, 57, .7 }, { 2.1, 3.6, 65, .7 } } } };

    std::vector<double> L, R;
    for (auto& part : parts)
    {
        SynthEngine e;
        for (auto& p : starterPatches()) if (std::strcmp (p.name, part.patch) == 0) { applyPatch (p, e.params); e.setModulation (patchWiring (p)); if (p.sequences) e.setSequences (p.sequences()); }
        e.params.global[GP::gQuality] = 2;
        e.prepare (fs);
        std::vector<Event> ev;
        for (auto& n : part.notes) { ev.push_back ({ Event::NoteOn, (int) (n.t * fs), 0, n.n, n.v }); ev.push_back ({ Event::NoteOff, (int) ((n.t + n.len) * fs), 0, n.n, 0 }); }
        std::stable_sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return a.offset < b.offset; });
        const size_t start = L.size(), len = (size_t) (part.seconds * fs);
        std::printf ("%5.1f s  %s\n", (double) start / fs, part.patch);
        L.resize (start + len); R.resize (start + len);
        e.process (L.data() + start, R.data() + start, (int) len, ev.data(), (int) ev.size());
        const size_t fade = (size_t) (0.6 * fs);
        for (size_t i = 0; i < fade; ++i) { const double g = (double) i / (double) fade; L[start + len - 1 - i] *= g; R[start + len - 1 - i] *= g; }
    }

    std::FILE* f = std::fopen (path, "wb");
    if (! f) { std::printf ("cannot write %s\n", path); return 1; }
    const uint32_t bytes = (uint32_t) L.size() * 6;
    auto u32 = [f] (uint32_t v) { for (int i = 0; i < 4; ++i) std::fputc ((int) (v >> (8 * i)) & 255, f); };
    auto u16 = [f] (unsigned v) { std::fputc ((int) v & 255, f); std::fputc ((int) (v >> 8) & 255, f); };
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f); u32 (16); u16 (1); u16 (2); u32 (48000); u32 (48000 * 6); u16 (6); u16 (24);
    std::fwrite ("data", 1, 4, f); u32 (bytes);
    for (size_t i = 0; i < L.size(); ++i) for (double x : { L[i], R[i] }) { const int v = (int) std::lround (clamp (x, -1.0, 1.0) * 8388607.0); std::fputc (v & 255, f); std::fputc ((v >> 8) & 255, f); std::fputc ((v >> 16) & 255, f); }
    std::fclose (f);
    return 0;
}
