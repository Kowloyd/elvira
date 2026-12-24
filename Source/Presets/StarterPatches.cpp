#include "StarterPatches.h"

namespace qe
{
int findVoiceParam (const std::string& id)  { for (int i = 0; i < VP::count; ++i) if (id == voiceParams[(size_t) i].id) return i; return -1; }
int findGlobalParam (const std::string& id) { for (int i = 0; i < GP::count; ++i) if (id == globalParams[(size_t) i].id) return i; return -1; }

void applyPatch (const Patch& p, ParamSnapshot& s)
{
    s.reset();
    for (auto& x : p.voice)  if (const int i = findVoiceParam (x.id); i >= 0) s.setAllVoices (i, x.value);
    for (auto& x : p.global) if (const int i = findGlobalParam (x.id); i >= 0) s.global[(size_t) i] = x.value;
    for (size_t v = 0; v < p.perVoice.size() && v < kNumVoices; ++v)
        for (auto& x : p.perVoice[v]) if (const int i = findVoiceParam (x.id); i >= 0) s.voice[v][(size_t) i] = x.value;
}

ModPatch patchWiring (const Patch& p)
{
    ModPatch m;
    size_t i = 0;
    for (auto& w : p.wires)
    {
        auto& c = m.slots[i++];
        c.on = true; c.source = w.source; c.dest = ModDst::fromId (w.dest); c.amount = w.amount; c.sourceVoice = w.from; c.targetVoice = w.to; c.slew = w.slew;
    }
    return m;
}

// Fills a sequence from notes; 0 is a rest.
static void line (Sequence& q, std::initializer_list<int> notes, float length = 0.6f)
{
    size_t i = 0;
    for (int n : notes) { auto& s = q.steps[i++]; s.gate = n != 0; if (n) s.note = n; s.length = length; s.velocity = i % 4 == 1 ? 0.9f : 0.65f; }
}

static SequencePatch clockworkSequences()
{
    SequencePatch p;
    line (p.seq[0], { 36, 0, 36, 48, 0, 36, 0, 39, 36, 0, 34, 0, 46, 0, 31, 34 }, 0.7f);
    line (p.seq[1], { 60, 63, 67, 70, 72 }, 0.35f); line (p.seq[2], { 79, 0, 75, 74, 0, 70, 0 }, 0.3f); line (p.seq[3], { 55, 58, 60 }, 0.9f);
    p.seq[0].steps[3].glide = p.seq[0].steps[7].glide = true; p.seq[0].steps[12].accent = true; p.seq[1].steps[4].ratchet = 3; p.seq[2].steps[3].probability = 0.6f;
    for (int i = 0; i < 16; ++i) p.seq[0].steps[(size_t) i].mod = (float) ((i * 7) % 16) / 8.0f - 1.0f;
    return p;
}
static SequencePatch gardenSequences()
{
    SequencePatch p;
    for (int v = 0; v < 8; ++v)
    {
        generateSequence (p.seq[(size_t) v], 32, 4, v < 2 ? 36 : v < 5 ? 48 : 60, v < 2 ? 0.25 : 0.4, 40 + (uint64_t) v * 7);
        for (auto& s : p.seq[(size_t) v].steps) { s.length = 1; s.ratchet = 1; }
    }
    return p;
}
static SequencePatch chainSequences()
{
    SequencePatch p; line (p.seq[0], { 48, 0, 0, 51, 0, 0, 55, 0, 46, 0, 0, 53, 0, 58, 0, 0 }, 0.5f);
    for (int i = 0; i < 16; ++i) p.seq[0].steps[(size_t) i].mod = (i % 5) * 0.4f - 0.8f;
    return p;
}

const std::vector<Patch>& starterPatches()
{
    static const std::vector<Patch> bank {
        { "Init", {}, {}, {} },
        { "Rust Choir",
          { { "a_wave", 6 }, { "a_table", 1 }, { "a_wtpos", 0.1 }, { "a_level", 0.6 }, { "c_type", 3 }, { "c_level", 0.55 }, { "c_s_tilt", 0.55 }, { "c_s_blur", 0.55 }, { "c_s_peak", 0.35 },
            { "f_type", 1 }, { "f_cutoff", 3200 }, { "f_reso", 0.2 }, { "ae_attack", 1.4 }, { "ae_release", 3 }, { "ae_sustain", 1 },
            { "me_dest", 3 }, { "me_attack", 5 }, { "me_decay", 9 }, { "me_amount", 0.8 }, { "me_sustain", 0.3 } }, { { "g_volume", 1 } },
          { { { "a_fine", -7 } }, { { "a_fine", 6 } }, { { "a_fine", -3 } }, { { "a_fine", 9 } }, { { "a_fine", -9 } }, { { "a_fine", 3 } }, { { "a_fine", -5 } }, { { "a_fine", 7 } } } },
        { "Iron Bell",
          { { "a_level", 0 }, { "c_type", 0 }, { "c_level", 0.95 }, { "c_r_decay", 9 }, { "c_r_damp", 0.35 }, { "c_r_material", 1 }, { "c_r_inharm", 0.3 },
            { "ae_attack", 0.001 }, { "ae_sustain", 1 }, { "ae_release", 4 }, { "f_cutoff", 14000 } }, { { "g_volume", -2 } }, {} },
        { "Cable Growl",
          { { "a_wave", 2 }, { "a_oct", -1 }, { "b_mode", 0 }, { "b_ratio", 0.5 }, { "b_amount", 0.35 }, { "b_depth", 0.8 }, { "b_rate", 5.5 }, { "f_type", 8 }, { "f_cutoff", 420 }, { "f_reso", 0.62 }, { "f_drive", 0.45 }, { "f_sat", 0.5 },
            { "f_env", 3.2 }, { "fe_decay", 0.7 }, { "fe_sustain", 0.25 }, { "v_glidemode", 1 }, { "v_glide", 0.07 } }, { { "g_mode", 1 }, { "g_wheel_b", 0.6 }, { "g_volume", 2 } }, {} },
        { "Sync Blade",
          { { "a_wave", 2 }, { "b_mode", 4 }, { "b_amount", 0.15 }, { "me_dest", 1 }, { "me_amount", 0.75 }, { "me_attack", 0.4 }, { "me_decay", 1.6 }, { "me_sustain", 0.1 }, { "f_type", 1 }, { "f_cutoff", 7500 }, { "ae_release", 0.4 } },
          { { "g_mode", 2 }, { "g_poly", 4 }, { "g_unidetune", 14 }, { "g_volume", 1 } }, {} },
        { "Glass Dust",
          { { "a_level", 0 }, { "c_type", 2 }, { "c_level", 0.9 }, { "c_g_source", 0 }, { "c_g_size", 130 }, { "c_g_density", 34 }, { "c_g_random", 0.75 }, { "c_g_spread", 1 }, { "c_g_pitch", 12 }, { "c_g_env", 2 },
            { "ae_attack", 0.5 }, { "ae_release", 2.5 }, { "ae_sustain", 1 } }, { { "g_volume", 3 } }, {} },
        { "Folded Organ",
          { { "a_wave", 8 }, { "a_harm", 0.12 }, { "a_level", 0.65 }, { "b_wave", 0 }, { "b_level", 0.45 }, { "b_oct", -1 }, { "me_dest", 5 }, { "me_amount", 0.4 }, { "me_attack", 0.02 }, { "me_decay", 1.8 }, { "me_sustain", 0.15 },
            { "f_type", 9 }, { "f_cutoff", 6500 }, { "ae_release", 0.5 } }, { { "g_volume", -3 } }, {} },
        { "Broken Radio",
          { { "a_wave", 0 }, { "a_level", 0.5 }, { "c_type", 1 }, { "c_noise", 3 }, { "c_level", 0.35 }, { "b_mode", 5 }, { "b_amount", 0.6 }, { "b_ratio", 1.41 }, { "b_depth", 0.9 }, { "b_rate", 0.7 }, { "f_type", 4 }, { "f_cutoff", 1500 }, { "f_reso", 0.4 }, { "f_drive", 0.5 }, { "f_stereo", 0.3 },
            { "ae_attack", 0.05 }, { "ae_sustain", 1 } }, { { "g_volume", 3 } }, {} },
        { "Comb Pluck",
          { { "a_level", 0 }, { "c_type", 1 }, { "c_noise", 1 }, { "c_level", 1 }, { "f_type", 6 }, { "f_cutoff", 261.6256 }, { "f_key", 1 }, { "f_reso", 0.97 }, { "f_morph", 0.55 },
            { "ae_attack", 0.001 }, { "ae_decay", 2.6 }, { "ae_mode", 1 }, { "ae_release", 0.8 }, { "ae_vel", 0.4 } }, { { "g_volume", 3 } }, {} },
        { "Queen's Drone",
          { { "a_wave", 6 }, { "a_table", 2 }, { "a_oct", -1 }, { "a_level", 0.45 }, { "b_level", 0.35 }, { "b_wave", 1 }, { "b_mode", 6 }, { "b_amount", 0.35 }, { "b_ratio", 0.501 }, { "b_depth", 0.8 }, { "b_rate", 0.09 },
            { "c_type", 4 }, { "c_level", 0.3 }, { "c_f_amount", 0.55 }, { "c_f_tone", 0.35 }, { "osc_route", 3 }, { "f_type", 8 }, { "f_cutoff", 900 }, { "f_reso", 0.45 }, { "f_env", 2 }, { "fe_attack", 6 }, { "fe_decay", 8 }, { "fe_sustain", 0.4 }, { "f_drive", 0.3 }, { "f_stereo", 0.25 },
            { "ae_attack", 2.5 }, { "ae_release", 5 }, { "ae_sustain", 1 } }, { { "g_volume", 2 } },
          { { { "a_detune", -0.4 } }, { { "a_detune", 0.3 } }, { { "a_detune", -0.2 } }, { { "a_detune", 0.5 } }, { { "a_detune", -0.6 } }, { { "a_detune", 0.2 } }, { { "a_detune", -0.3 } }, { { "a_detune", 0.6 } } } },
        // Phase 3: patches built around the modulation matrix
        { "Tidal Engine",
          { { "a_wave", 6 }, { "a_table", 0 }, { "a_level", 0.6 }, { "b_level", 0.4 }, { "b_wave", 1 }, { "b_oct", -1 }, { "f_type", 8 }, { "f_cutoff", 420 }, { "f_reso", 0.5 }, { "f_drive", 0.2 },
            { "ae_attack", 1.2 }, { "ae_release", 3 }, { "ae_sustain", 1 }, { "l1_rate", 0.13 }, { "l1_wave", 1 }, { "l2_wave", 8 }, { "l2_rate", 0.7 } }, { { "g_volume", 0 }, { "g_l1_rate", 0.07 } }, {},
          { { ModSrc::Lfo1, "a_wtpos", 0.4 }, { ModSrc::Lfo1, "f_cutoff", 0.13 }, { ModSrc::Lfo2, "a_fine", 0.05 }, { ModSrc::GLfo1, "v_pan", 0.35 }, { ModSrc::NoteRandom, "l1_rate", 0.12 }, { ModSrc::GLfo1, "f_reso", 0.2 }, { ModSrc::ModWheel, "f_cutoff", 0.3 } } },
        { "Eight Conspirators",
          { { "a_wave", 0 }, { "a_level", 0.75 }, { "c_type", 3 }, { "c_level", 0.3 }, { "c_s_blur", 0.6 }, { "ae_attack", 2 }, { "ae_release", 4 }, { "ae_sustain", 1 }, { "f_cutoff", 6000 }, { "l1_wave", 8 }, { "l1_rate", 0.3 } }, { { "g_volume", 0 } }, {},
          { { ModSrc::OscA, "a_phase", 0.35, 1, 2 }, { ModSrc::OscA, "a_phase", 0.3, 2, 3 }, { ModSrc::OscA, "a_phase", 0.3, 3, 4 }, { ModSrc::OscA, "a_phase", 0.25, 4, 1 }, { ModSrc::OscA, "a_phase", 0.25, 5, 6 }, { ModSrc::OscA, "a_phase", 0.25, 6, 7 }, { ModSrc::OscA, "a_phase", 0.25, 7, 8 }, { ModSrc::OscA, "a_phase", 0.25, 8, 5 },
            { ModSrc::Lfo1, "v_level", 0.3 }, { ModSrc::Lfo1, "c_s_peak", 0.6 }, { ModSrc::Lfo1, "v_pan", 0.4 } } },
        { "Sample & Scold",
          { { "a_wave", 8 }, { "a_harm", 0.25 }, { "b_mode", 0 }, { "b_ratio", 2 }, { "f_type", 1 }, { "f_cutoff", 900 }, { "f_reso", 0.75 }, { "ae_release", 0.3 }, { "ae_sustain", 0.9 }, { "sh_rate", 7.5 }, { "l1_wave", 5 }, { "l1_sync", 1 }, { "l1_div", 15 }, { "l1_width", 0.4 }, { "l1_uni", 1 } }, { { "g_volume", -2 } }, {},
          { { ModSrc::SampleHold, "f_cutoff", 0.17 }, { ModSrc::SampleHold, "b_amount", 0.45 }, { ModSrc::SampleHold, "v_pan", 0.3 }, { ModSrc::Lfo1, "v_level", -0.7, 0, 0, 0.004 }, { ModSrc::Velocity, "a_harm", 0.4 } } },
        { "Breathing Metal",
          { { "a_level", 0 }, { "c_type", 0 }, { "c_level", 0.9 }, { "c_r_excite", 0.8 }, { "c_r_decay", 4 }, { "c_r_material", 0.7 }, { "ae_attack", 1.5 }, { "ae_release", 4 }, { "ae_sustain", 1 }, { "l1_wave", 8 }, { "l1_rate", 0.25 }, { "l2_rate", 0.11 }, { "rnd_rate", 1.3 }, { "rnd_smooth", 1 } }, { { "g_volume", 1 } }, {},
          { { ModSrc::Lfo1, "c_r_inharm", 0.6 }, { ModSrc::Lfo2, "c_r_material", 0.35 }, { ModSrc::Random, "c_level", 0.5 }, { ModSrc::Random, "c_r_damp", 0.4 }, { ModSrc::NoteRandom, "v_pan", 0.4 } } },
        { "Chain Reaction",
          { { "a_wave", 2 }, { "a_level", 0.55 }, { "f_type", 1 }, { "f_cutoff", 500 }, { "f_reso", 0.45 }, { "ae_attack", 0.02 }, { "ae_sustain", 1 }, { "ae_release", 1.2 }, { "l1_wave", 3 }, { "l1_sync", 1 }, { "l1_div", 12 }, { "l1_uni", 1 }, { "l2_sync", 1 }, { "l2_div", 4 }, { "l2_wave", 7 } }, { { "g_volume", -2 } }, {},
          { { ModSrc::Lfo1, "f_cutoff", 0.32, 1, 2 }, { ModSrc::Lfo1, "f_cutoff", 0.32, 2, 1 }, { ModSrc::Lfo1, "l1_rate", 0.05, 1, 3 }, { ModSrc::Lfo1, "f_cutoff", 0.3, 3, 4 }, { ModSrc::Lfo1, "f_cutoff", 0.3, 4, 3 }, { ModSrc::Lfo1, "v_level", 0.3 }, { ModSrc::Lfo2, "f_reso", 0.3 }, { ModSrc::Follower, "v_pan", 0.4, 1, 3 }, { ModSrc::Follower, "v_pan", -0.4, 1, 2 } } },
        // Phase 4: press Play, or start the host
        { "Clockwork Court",
          { { "a_wave", 2 }, { "a_level", 0.6 }, { "b_mode", 0 }, { "b_ratio", 2 }, { "b_amount", 0.15 }, { "f_type", 8 }, { "f_cutoff", 700 }, { "f_reso", 0.55 }, { "f_env", 2.4 }, { "fe_decay", 0.22 }, { "fe_sustain", 0.05 }, { "ae_decay", 0.4 }, { "ae_sustain", 0.5 }, { "ae_release", 0.12 }, { "v_glide", 0.06 } }, { { "g_volume", 4 } },
          { { { "sq_on", 1 }, { "a_oct", 0 } }, { { "sq_on", 1 }, { "sq_length", 5 }, { "v_pan", -0.4 }, { "a_wave", 5 }, { "v_level", 0.5 } }, { { "sq_on", 1 }, { "sq_length", 7 }, { "v_pan", 0.45 }, { "a_wave", 0 }, { "b_amount", 0.4 }, { "v_level", 0.6 } }, { { "sq_on", 1 }, { "sq_length", 3 }, { "sq_div", 11 }, { "a_wave", 1 }, { "v_level", 0.6 } } },
          { { ModSrc::SeqMod, "f_cutoff", 0.12, 1, 0 }, { ModSrc::SeqAccent, "f_reso", 0.25 }, { ModSrc::GLfo1, "f_cutoff", 0.08 }, { ModSrc::NoteRandom, "v_pan", 0.2 } }, clockworkSequences },
        { "Polymeter Garden",
          { { "a_wave", 7 }, { "a_harm", 0.3 }, { "a_level", 0.5 }, { "c_type", 0 }, { "c_level", 0.5 }, { "c_r_decay", 3 }, { "c_r_material", 0.4 }, { "ae_attack", 0.02 }, { "ae_decay", 1.6 }, { "ae_mode", 1 }, { "ae_release", 1.5 }, { "sq_on", 1 }, { "sq_div", 12 }, { "sq_var", 0.15 }, { "sq_prob", 0.8 }, { "f_cutoff", 5000 }, { "l1_rate", 0.09 } }, { { "g_volume", 2 } },
          { { { "sq_length", 11 } }, { { "sq_length", 13 } }, { { "sq_length", 7 } }, { { "sq_length", 9 } }, { { "sq_length", 5 } }, { { "sq_length", 17 } }, { { "sq_length", 19 } }, { { "sq_length", 23 } } },
          { { ModSrc::SeqMod, "a_harm", 0.3 }, { ModSrc::NoteRandom, "v_pan", 0.42 }, { ModSrc::Lfo1, "c_r_inharm", 0.4 } }, gardenSequences },
        { "Arp Machine",
          { { "a_wave", 5 }, { "a_pw", 0.3 }, { "a_level", 0.6 }, { "b_level", 0.3 }, { "b_wave", 2 }, { "b_fine", 7 }, { "f_type", 1 }, { "f_cutoff", 900 }, { "f_reso", 0.4 }, { "f_env", 3 }, { "fe_decay", 0.25 }, { "fe_sustain", 0.1 }, { "ae_decay", 0.3 }, { "ae_sustain", 0.4 }, { "ae_release", 0.25 } },
          { { "ar_on", 1 }, { "ar_oct", 2 }, { "ar_swing", 0.15 }, { "ar_accent", 3 }, { "ar_hold", 1 }, { "g_volume", 1 } }, {},
          { { ModSrc::GLfo1, "f_cutoff", 0.14 }, { ModSrc::GLfo2, "a_pw", 0.2 }, { ModSrc::Velocity, "f_env", 0.12 }, { ModSrc::NoteRandom, "v_pan", 0.25 } }, chainSequences },
        // Phase 5: effects, routing and feedback
        { "Cathedral of Rust",
          { { "a_wave", 6 }, { "a_table", 2 }, { "a_level", 0.45 }, { "b_level", 0.35 }, { "b_wave", 1 }, { "b_oct", -1 }, { "c_type", 0 }, { "c_level", 0.35 }, { "c_r_excite", 0.7 }, { "c_r_material", 0.8 }, { "f_type", 8 }, { "f_cutoff", 1100 }, { "f_reso", 0.35 }, { "ae_attack", 1.8 }, { "ae_release", 4 }, { "ae_sustain", 1 },
            { "fx1_type", 2 }, { "fx1_mix", 0.5 }, { "fx2_type", 13 }, { "fx2_p1", 0.35 }, { "fx2_mix", 0.6 }, { "l1_rate", 0.08 } },
          { { "tb_on", 1 }, { "tb_drive", 0.35 }, { "tb_type", 3 }, { "mx_dark_on", 1 }, { "mx_dark_mix", 0.45 }, { "mx_dark_p2", 0.6 }, { "mx_sdel_on", 1 }, { "mx_sdel_mix", 0.3 }, { "g_volume", 8 } }, {},
          { { ModSrc::Lfo1, "a_wtpos", 0.35 }, { ModSrc::GLfo1, "mx_sdel_p3", 0.4 }, { ModSrc::NoteRandom, "v_pan", 0.35 } } },
        { "Glass Snow",
          { { "a_level", 0 }, { "c_type", 0 }, { "c_level", 0.8 }, { "c_r_decay", 3 }, { "c_r_material", 1 }, { "c_r_damp", 0.4 }, { "ae_attack", 0.001 }, { "ae_sustain", 1 }, { "ae_release", 2.5 }, { "fx1_type", 27 }, { "fx1_p1", 0.62 }, { "fx1_p2", 0.6 }, { "fx1_p3", 0.75 }, { "fx1_p4", 0.7 }, { "fx1_mix", 0.4 } },
          { { "mx_shim_on", 1 }, { "mx_shim_mix", 0.45 }, { "mx_shim_p2", 0.6 }, { "mx_shim_p3", 0.7 }, { "mx_mtap_on", 1 }, { "mx_mtap_mix", 0.25 }, { "mx_mtap_sync", 1 }, { "mx_mtap_div", 11 }, { "g_route", 1 }, { "g_volume", 1 } }, {}, { { ModSrc::NoteRandom, "v_pan", 0.4 }, { ModSrc::GLfo2, "fx1_p4", 0.2 } } },
        { "Howling Loop",
          { { "a_wave", 2 }, { "a_level", 0.4 }, { "a_oct", -1 }, { "f_type", 4 }, { "f_cutoff", 500 }, { "f_reso", 0.55 }, { "ae_attack", 0.8 }, { "ae_release", 3 }, { "ae_sustain", 1 }, { "fx1_type", 4 }, { "fx1_mix", 0.6 }, { "fx1_p1", 0.25 }, { "l1_rate", 0.15 }, { "l1_wave", 8 } },
          { { "fb_on", 1 }, { "fb3_filter", 0.75 }, { "fb5_osc", 0.25 }, { "fb6_vfx", 0.35 }, { "fb_time", 7 }, { "fb_cutoff", 3500 }, { "mx_tape_on", 1 }, { "mx_tape_mix", 0.35 }, { "mx_hall_on", 1 }, { "mx_hall_mix", 0.3 }, { "ds_on", 1 }, { "ds_mode", 3 }, { "ds_drive", 0.35 }, { "g_volume", 4 } }, {},
          { { ModSrc::Lfo1, "f_cutoff", 0.16 }, { ModSrc::GLfo1, "fb_time", 0.2 }, { ModSrc::ModWheel, "fb3_filter", 0.4 } } },
        { "Dub Factory",
          { { "a_wave", 5 }, { "a_pw", 0.35 }, { "a_level", 0.6 }, { "f_type", 1 }, { "f_cutoff", 700 }, { "f_reso", 0.4 }, { "f_env", 3 }, { "fe_decay", 0.16 }, { "fe_sustain", 0 }, { "ae_decay", 0.25 }, { "ae_mode", 1 }, { "ae_release", 0.15 }, { "fx1_type", 16 }, { "fx1_p1", 0.25 }, { "fx1_mix", 0.4 } },
          { { "mx_tape_on", 1 }, { "mx_tape_sync", 1 }, { "mx_tape_div", 14 }, { "mx_tape_p2", 0.72 }, { "mx_tape_mix", 0.45 }, { "mx_glitch_on", 1 }, { "mx_glitch_sync", 1 }, { "mx_glitch_div", 9 }, { "mx_glitch_p2", 0.2 }, { "mx_glitch_mix", 1 }, { "mx_hall_on", 1 }, { "mx_hall_mix", 0.18 }, { "mx_hall_p2", 0.35 }, { "tb_on", 1 }, { "tb_drive", 0.3 }, { "mf_on", 1 }, { "mf_mode", 1 }, { "mf_cutoff", 45 }, { "g_volume", 5 } },
          { { { "sq_on", 1 }, { "sq_div", 12 } }, { { "sq_on", 1 }, { "sq_length", 5 }, { "sq_div", 14 }, { "v_pan", -0.4 }, { "v_level", 0.5 } }, { { "sq_on", 1 }, { "sq_length", 7 }, { "sq_div", 11 }, { "v_pan", 0.4 }, { "v_level", 0.5 } } },
          { { ModSrc::GLfo1, "f_cutoff", 0.12 }, { ModSrc::SeqMod, "mx_tape_p2", 0.2, 1, 0 } }, clockworkSequences },
        // Phase 6: drones, play modes, chords
        { "Three Kings",   // three drones, five voices for the keys
          { { "a_wave", 0 }, { "a_level", 0.35 }, { "b_mode", 0 }, { "b_ratio", 3 }, { "b_amount", 0.12 }, { "c_type", 0 }, { "c_level", 0.6 }, { "c_r_decay", 4 }, { "c_r_material", 0.55 }, { "ae_attack", 0.002 }, { "ae_decay", 2.2 }, { "ae_mode", 1 }, { "ae_release", 2 }, { "dr_in", 1.2 }, { "dr_out", 4 }, { "dr_drift", 0.25 }, { "dr_rate", 0.07 } },
          { { "mx_dark_on", 1 }, { "mx_dark_mix", 0.4 }, { "mx_tape_on", 1 }, { "mx_tape_mix", 0.22 }, { "g_volume", 3 } },
          { { { "dr_on", 1 }, { "dr_note", 36 }, { "dr_level", 0.8 }, { "a_wave", 6 }, { "a_table", 2 }, { "a_level", 0.6 }, { "c_type", 4 }, { "c_level", 0.3 }, { "f_type", 8 }, { "f_cutoff", 420 }, { "f_reso", 0.4 }, { "f_env", 0 } }, { { "dr_on", 1 }, { "dr_note", 43 }, { "dr_level", 0.6 }, { "dr_pan", -0.6 }, { "a_wave", 2 }, { "a_level", 0.45 }, { "c_level", 0 }, { "f_type", 8 }, { "f_cutoff", 500 }, { "f_reso", 0.5 }, { "f_env", 0 } },
            { { "dr_on", 1 }, { "dr_note", 60 }, { "dr_level", 0.45 }, { "dr_pan", 0.6 }, { "dr_move", 0.3 }, { "dr_moverate", 0.15 }, { "v_glide", 0.4 }, { "c_r_excite", 0.8 }, { "a_level", 0.2 } } },
          { { ModSrc::Lfo1, "f_cutoff", 0.12, 1, 1 }, { ModSrc::Lfo2, "f_cutoff", 0.14, 2, 2 }, { ModSrc::GLfo1, "a_wtpos", 0.4 }, { ModSrc::NoteRandom, "v_pan", 0.3 } } },
        { "Royal Council",   // eight separate drones on one chord
          { { "ae_sustain", 1 }, { "a_level", 0.45 }, { "f_type", 8 }, { "f_cutoff", 1400 }, { "f_reso", 0.35 }, { "f_env", 0 }, { "dr_in", 1.5 }, { "dr_drift", 0.2 }, { "dr_rate", 0.05 }, { "l1_wave", 8 }, { "l1_rate", 0.12 }, { "l2_rate", 0.05 } },
          { { "g_mode", 3 }, { "dr_root", 33 }, { "dr_chord", 6 }, { "dr_evolve", 0.12 }, { "mx_hall_on", 1 }, { "mx_hall_mix", 0.35 }, { "mx_hall_p2", 0.7 }, { "g_volume", 2 } },
          { { { "a_wave", 6 }, { "a_table", 2 }, { "f_cutoff", 500 } }, { { "a_wave", 9 }, { "dr_pan", -0.5 } }, { { "a_wave", 2 }, { "f_cutoff", 700 }, { "dr_pan", 0.5 } }, { { "a_level", 0 }, { "c_type", 0 }, { "c_level", 0.7 }, { "c_r_excite", 0.8 }, { "dr_pan", -0.8 } }, { { "a_wave", 7 }, { "dr_level", 0.6 }, { "dr_pan", 0.8 } }, { { "c_type", 4 }, { "c_level", 0.5 }, { "f_cutoff", 400 } }, { { "c_type", 3 }, { "c_level", 0.6 }, { "a_level", 0.1 }, { "dr_level", 0.5 }, { "dr_pan", -0.3 } }, { { "c_type", 2 }, { "c_level", 0.6 }, { "a_level", 0 }, { "dr_level", 0.5 }, { "dr_pan", 0.3 } } },
          { { ModSrc::Lfo1, "f_cutoff", 0.13 }, { ModSrc::Lfo2, "a_wtpos", 0.4 }, { ModSrc::Random, "dr_level", 0.25 } } },
        { "Divided Throne",   // bass below middle C, pad above
          { { "a_wave", 2 }, { "a_level", 0.5 }, { "b_level", 0.35 }, { "b_wave", 2 }, { "b_fine", 8 }, { "f_type", 1 }, { "f_cutoff", 1800 }, { "f_reso", 0.2 }, { "ae_attack", 0.35 }, { "ae_release", 1.6 }, { "ae_sustain", 0.9 }, { "v_low", 60 }, { "fx1_type", 2 }, { "fx1_mix", 0.45 }, { "l1_rate", 0.3 } },
          { { "g_mode", 6 }, { "mx_hall_on", 1 }, { "mx_hall_mix", 0.25 }, { "g_volume", 0 } },
          { { { "v_low", 0 }, { "v_high", 59 }, { "a_wave", 5 }, { "a_oct", -1 }, { "b_oct", -2 }, { "b_wave", 0 }, { "b_level", 0.5 }, { "f_type", 8 }, { "f_cutoff", 260 }, { "f_reso", 0.4 }, { "f_env", 2.5 }, { "fe_decay", 0.3 }, { "fe_sustain", 0.1 }, { "ae_attack", 0.002 }, { "ae_release", 0.15 }, { "fx1_type", 0 } }, { { "v_low", 0 }, { "v_high", 59 }, { "a_wave", 5 }, { "a_oct", -1 }, { "b_oct", -2 }, { "b_wave", 0 }, { "b_level", 0.5 }, { "f_type", 8 }, { "f_cutoff", 260 }, { "f_reso", 0.4 }, { "f_env", 2.5 }, { "fe_decay", 0.3 }, { "fe_sustain", 0.1 }, { "ae_attack", 0.002 }, { "ae_release", 0.15 }, { "fx1_type", 0 } } },
          { { ModSrc::Lfo1, "f_cutoff", 0.05 }, { ModSrc::ModWheel, "f_cutoff", 0.25 } } },
        { "Stacked Court",   // every key plays four different voices
          { { "ae_release", 1.2 }, { "f_cutoff", 5000 } },
          { { "g_mode", 5 }, { "g_layers", 4 }, { "mx_hall_on", 1 }, { "mx_hall_mix", 0.28 }, { "g_volume", 1 } },
          { { { "a_level", 0 }, { "c_type", 0 }, { "c_level", 0.8 }, { "c_r_material", 0.8 } }, { { "a_wave", 2 }, { "a_level", 0.4 }, { "f_type", 1 }, { "f_cutoff", 900 }, { "ae_attack", 0.5 }, { "v_pan", -0.5 } }, { { "a_wave", 6 }, { "a_table", 1 }, { "a_level", 0.4 }, { "ae_attack", 0.9 }, { "v_pan", 0.5 } }, { { "a_wave", 0 }, { "a_oct", -1 }, { "a_level", 0.6 } },
            { { "a_level", 0 }, { "c_type", 0 }, { "c_level", 0.8 }, { "c_r_material", 0.8 } }, { { "a_wave", 2 }, { "a_level", 0.4 }, { "f_type", 1 }, { "f_cutoff", 900 }, { "ae_attack", 0.5 }, { "v_pan", -0.5 } }, { { "a_wave", 6 }, { "a_table", 1 }, { "a_level", 0.4 }, { "ae_attack", 0.9 }, { "v_pan", 0.5 } }, { { "a_wave", 0 }, { "a_oct", -1 }, { "a_level", 0.6 } } },
          { { ModSrc::Lfo1, "a_wtpos", 0.3 }, { ModSrc::Velocity, "f_cutoff", 0.12 } } },
        { "Self-Playing Garden",   // press Play
          { { "a_wave", 0 }, { "a_level", 0.4 }, { "b_mode", 0 }, { "b_ratio", 2 }, { "b_amount", 0.1 }, { "c_type", 0 }, { "c_level", 0.6 }, { "c_r_decay", 3 }, { "c_r_material", 0.35 }, { "ae_attack", 0.004 }, { "ae_decay", 1.5 }, { "ae_mode", 1 }, { "ae_release", 1.5 } },
          { { "g_mode", 7 }, { "gn_density", 0.4 }, { "gn_scale", 4 }, { "gn_mutate", 0.35 }, { "mx_shim_on", 1 }, { "mx_shim_mix", 0.3 }, { "mx_mtap_on", 1 }, { "mx_mtap_mix", 0.22 }, { "mx_mtap_sync", 1 }, { "mx_mtap_div", 11 }, { "g_volume", 4 } },
          { { { "a_wave", 6 }, { "a_table", 1 }, { "ae_attack", 0.4 }, { "ae_mode", 0 }, { "ae_sustain", 0.8 }, { "c_level", 0.2 } } }, { { ModSrc::NoteRandom, "v_pan", 0.42 }, { ModSrc::NoteRandom, "c_r_inharm", 0.25 }, { ModSrc::GLfo1, "b_amount", 0.1 } } },
        { "One Finger Fanfare",   // strummed minor ninths from single keys
          { { "a_wave", 2 }, { "a_level", 0.45 }, { "b_level", 0.3 }, { "b_wave", 3 }, { "b_fine", -7 }, { "f_type", 1 }, { "f_cutoff", 700 }, { "f_reso", 0.3 }, { "f_env", 3 }, { "fe_attack", 0.02 }, { "fe_decay", 0.7 }, { "fe_sustain", 0.25 }, { "ae_attack", 0.006 }, { "ae_release", 0.9 }, { "ae_sustain", 0.8 } },
          { { "ch_on", 1 }, { "ch_type", 9 }, { "ch_notes", 5 }, { "ch_strum", 45 }, { "ch_spread", 0.3 }, { "mx_chor_on", 1 }, { "mx_chor_mix", 0.4 }, { "mx_hall_on", 1 }, { "mx_hall_mix", 0.25 }, { "g_volume", -1 } }, {},
          { { ModSrc::Velocity, "f_env", 0.12 }, { ModSrc::NoteRandom, "v_pan", 0.25 } } },
    };
    return bank;
}
} // namespace qe
