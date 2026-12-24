#pragma once
#include "../Core/Parameters.h"
#include "../Voices/Voice.h"

namespace qe
{
// MIDI event in engine form. Channels are 0-15.
struct Event
{
    enum Type { NoteOn, NoteOff, PitchBend, Pressure, PolyPressure, Controller, AllOff, ClockTick, ClockStart, ClockContinue, ClockStop } type;
    int offset;      // sample position in the block
    int channel;
    int number;      // note or controller
    double value;    // 0..1, or -1..1 for pitch bend
};

// Per-channel controllers, and how they combine in normal and MPE operation.
class MidiState
{
public:
    void reset() noexcept { for (auto& c : ch) c = {}; }

    void handle (const Event& e) noexcept
    {
        auto& c = ch[(size_t) e.channel];
        if (e.type == Event::PitchBend) c.bend = e.value;
        else if (e.type == Event::Pressure) c.pressure = e.value;
        else if (e.type == Event::Controller && e.number == 1) c.wheel = e.value;
        else if (e.type == Event::Controller && e.number == 74) c.slide = e.value;
    }

    Expression forChannel (int channel, const std::array<double, GP::count>& g) const noexcept
    {
        const auto& c = ch[(size_t) channel];
        if (g[GP::gMpe] < 0.5) return { c.bend * g[GP::gBend], c.pressure, c.slide, c.wheel };
        // MPE lower zone: channel 1 is the master and adds to each note's own channel.
        const auto& m = ch[0];
        if (channel == 0) return { m.bend * g[GP::gBend], m.pressure, m.slide, m.wheel };
        return { c.bend * g[GP::gMpeBend] + m.bend * g[GP::gBend], std::max (c.pressure, m.pressure), std::max (c.slide, m.slide), std::max (c.wheel, m.wheel) };
    }

    // Untouched controller values, for the modulation matrix.
    const Expression& raw (int channel) const noexcept { return ch[(size_t) channel]; }

private:
    std::array<Expression, 16> ch;
};
} // namespace qe
