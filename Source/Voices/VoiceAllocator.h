#pragma once
#include "../Core/Parameters.h"
#include <array>

namespace qe
{
// Decides which voice plays which note. Pure logic: it knows nothing about audio,
// so every rule can be tested directly.
class VoiceAllocator
{
public:
    enum Mode { Poly, Mono, Unison };
    enum Steal { Oldest, Quietest, KeepLowest, Off };
    enum Priority { Last, Low, High };

    struct Config { int mode = Poly, voices = 8, steal = Oldest, priority = Last; std::array<bool, kNumVoices> enabled { true, true, true, true, true, true, true, true }; };
    struct VoiceInfo { bool active = false; double level = 0; };
    struct Command
    {
        enum Type { Start, Release } type;
        int voice, note, channel; double velocity;
        bool fresh, overlapped; double glideFrom; int uniIndex, uniCount;
    };
    struct Commands
    {
        std::array<Command, 2 * kNumVoices> list; int count = 0;
        void add (const Command& c) noexcept { if (count < (int) list.size()) list[(size_t) count++] = c; }
    };

    void reset() noexcept { heldCount = 0; pedal.fill (false); lastNote = -1; for (auto& s : slots) s = {}; }

    void noteOn (int note, int ch, double vel, const Config& c, const std::array<VoiceInfo, kNumVoices>& info, Commands& out) noexcept
    {
        std::array<int, kNumVoices> pool; const int n = eligible (c, pool);
        if (n == 0) return;
        if (c.mode == Poly) polyOn (note, ch, vel, c, info, pool, n, out);
        else
        {
            const bool overlapped = heldCount > 0;
            const int before = current (c.priority);
            removeHeld (note, ch);
            if (heldCount == kMaxHeld) removeAt (0);
            held[(size_t) heldCount++] = { note, ch, vel, false };
            const int now = current (c.priority);
            if (now >= 0 && (now != before || held[(size_t) now].note == note))
                if (held[(size_t) now].note == note && held[(size_t) now].channel == ch) startMono (now, overlapped, c, pool, n, out);
        }
    }

    void noteOff (int note, int ch, const Config& c, Commands& out) noexcept
    {
        if (c.mode == Poly)
        {
            for (int v = 0; v < kNumVoices; ++v)
            {
                auto& s = slots[(size_t) v];
                if (s.keyDown && s.note == note && s.channel == ch)
                {
                    s.keyDown = false;
                    if (pedal[(size_t) ch]) s.sustained = true; else release (v, out);
                }
            }
            return;
        }
        const int before = current (c.priority);
        for (int i = 0; i < heldCount; ++i)
            if (held[(size_t) i].note == note && held[(size_t) i].channel == ch)
            {
                if (pedal[(size_t) ch]) { held[(size_t) i].sustained = true; return; }
                removeAt (i);
                afterMonoRelease (before == i, c, out);
                return;
            }
    }

    void sustain (int ch, bool down, const Config& c, Commands& out) noexcept
    {
        pedal[(size_t) ch] = down;
        if (down) return;
        if (c.mode == Poly)
        {
            for (int v = 0; v < kNumVoices; ++v)
                if (slots[(size_t) v].sustained && slots[(size_t) v].channel == ch) { slots[(size_t) v].sustained = false; release (v, out); }
            return;
        }
        const int before = current (c.priority);
        bool lost = false;
        for (int i = heldCount; --i >= 0;)
            if (held[(size_t) i].sustained && held[(size_t) i].channel == ch) { lost |= i == before; removeAt (i); }
        if (lost) afterMonoRelease (true, c, out);
    }

    // A sequencer has taken this voice: forget its key without releasing it.
    void forget (int voice) noexcept { slots[(size_t) voice].keyDown = slots[(size_t) voice].sustained = false; }

    void allNotesOff (Commands& out) noexcept
    {
        heldCount = 0; pedal.fill (false);
        for (int v = 0; v < kNumVoices; ++v) if (slots[(size_t) v].keyDown || slots[(size_t) v].sustained) release (v, out);
    }

private:
    struct Slot { int note = -1, channel = 0; bool keyDown = false, sustained = false; unsigned long long order = 0; };
    struct Held { int note, channel; double velocity; bool sustained; };
    static constexpr int kMaxHeld = 32;

    static int eligible (const Config& c, std::array<int, kNumVoices>& pool) noexcept
    {
        int n = 0;
        for (int v = 0; v < kNumVoices && n < c.voices; ++v) if (c.enabled[(size_t) v]) pool[(size_t) n++] = v;
        return n;
    }

    void release (int v, Commands& out) noexcept
    {
        auto& s = slots[(size_t) v];
        s.keyDown = s.sustained = false;
        out.add ({ Command::Release, v, s.note, s.channel, 0, false, false, -1, 0, 1 });
    }

    void assign (int v, int note, int ch) noexcept { slots[(size_t) v] = { note, ch, true, false, ++clock }; }

    void polyOn (int note, int ch, double vel, const Config& c, const std::array<VoiceInfo, kNumVoices>& info, const std::array<int, kNumVoices>& pool, int n, Commands& out) noexcept
    {
        auto slot = [&] (int i) -> Slot& { return slots[(size_t) pool[(size_t) i]]; };
        auto inf  = [&] (int i) -> const VoiceInfo& { return info[(size_t) pool[(size_t) i]]; };
        bool anyHeld = false;
        for (auto& s : slots) anyHeld |= s.keyDown;

        int pick = -1; bool fresh = true;
        for (int i = 0; i < n; ++i)   // the same key again reuses its voice
            if (inf (i).active && slot (i).note == note && slot (i).channel == ch) { pick = i; fresh = false; }
        if (pick < 0)                 // a silent voice, longest unused first
            for (int i = 0; i < n; ++i)
                if (! inf (i).active && ! slot (i).keyDown && (pick < 0 || slot (i).order < slot (pick).order)) pick = i;
        if (pick < 0 && c.steal != Off)
        {
            int lowest = -1;
            if (c.steal == KeepLowest)
                for (int i = 0; i < n; ++i)
                    if ((slot (i).keyDown || slot (i).sustained) && (lowest < 0 || slot (i).note < slot (lowest).note)) lowest = i;
            for (int pass = 0; pass < 2 && pick < 0; ++pass)   // released voices go first
                for (int i = 0; i < n; ++i)
                {
                    const bool busy = slot (i).keyDown || slot (i).sustained;
                    if ((pass == 0 && busy) || (i == lowest && n > 1)) continue;
                    if (pick < 0 || (c.steal == Quietest ? inf (i).level < inf (pick).level : slot (i).order < slot (pick).order)) pick = i;
                }
        }
        if (pick < 0) return;
        const int v = pool[(size_t) pick];
        assign (v, note, ch);
        out.add ({ Command::Start, v, note, ch, vel, fresh, anyHeld && fresh, (double) lastNote, 0, 1 });
        lastNote = note;
    }

    // Index into held[] of the note that should sound.
    int current (int priority) const noexcept
    {
        int best = -1;
        for (int i = 0; i < heldCount; ++i)
            if (best < 0 || priority == Last || (priority == Low && held[(size_t) i].note < held[(size_t) best].note) || (priority == High && held[(size_t) i].note > held[(size_t) best].note)) best = i;
        return best;
    }

    void startMono (int h, bool overlapped, const Config& c, const std::array<int, kNumVoices>& pool, int n, Commands& out) noexcept
    {
        const auto note = held[(size_t) h];
        const int count = c.mode == Unison ? n : 1;
        for (int i = 0; i < count; ++i)
        {
            assign (pool[(size_t) i], note.note, note.channel);
            out.add ({ Command::Start, pool[(size_t) i], note.note, note.channel, note.velocity, false, overlapped, (double) lastNote, i, count });
        }
        lastNote = note.note;
    }

    void afterMonoRelease (bool wasSounding, const Config& c, Commands& out) noexcept
    {
        if (heldCount == 0)
        {
            for (int v = 0; v < kNumVoices; ++v) if (slots[(size_t) v].keyDown) release (v, out);
            return;
        }
        if (! wasSounding) return;
        std::array<int, kNumVoices> pool; const int n = eligible (c, pool);
        if (n > 0) startMono (current (c.priority), true, c, pool, n, out);
    }

    void removeAt (int i) noexcept { for (; i + 1 < heldCount; ++i) held[(size_t) i] = held[(size_t) i + 1]; --heldCount; }
    void removeHeld (int note, int ch) noexcept { for (int i = heldCount; --i >= 0;) if (held[(size_t) i].note == note && held[(size_t) i].channel == ch) removeAt (i); }

    std::array<Slot, kNumVoices> slots;
    std::array<Held, kMaxHeld> held {};
    std::array<bool, 16> pedal {};
    int heldCount = 0, lastNote = -1;
    unsigned long long clock = 0;
};
} // namespace qe
