#pragma once
#include "WavetableEngine.h"
#include <array>

namespace qe
{
// Operations of the wavetable editor. Frames are single cycles of 2048 samples.
// Everything here runs on the message thread.
struct WaveEdit
{
    static constexpr int kSize = MipWave::kSize, kMaxFrames = 64, kBars = 64;
    using Frame = std::vector<float>;
    using Table = std::vector<Frame>;
    enum Shape { Sine, Triangle, Saw, Square, Pulse, Noise, numShapes };
    enum Process { Normalise, Smooth, Invert, Reverse, CloseSeam, OddOnly, Brighten, numProcesses };

    static Table fromAudio (const float* samples, int count, int frameSize);
    static Table fromFactory (const Wavetable&);
    static std::vector<float> flatten (const Table&);

    static Frame shape (Shape, uint64_t seed = 1);
    static void process (Frame&, Process);
    // Draws a straight line between two points; x in samples, y in -1..1.
    static void line (Frame&, int x0, float y0, int x1, float y1);

    // Loudness of the first 64 harmonics, 1 = full scale.
    static std::array<float, kBars> harmonics (const Frame&);
    static void setHarmonic (Frame&, int index, float amplitude);   // index 0 is the fundamental; its phase is kept

    // Recalculates the frames between two others so that harmonics glide from one to the other.
    static void blend (Table&, int from, int to);
};
} // namespace qe
