# Phase report

Newest phase first. The limits and "not tested" lists of older phases still apply
unless a newer phase says otherwise.

# Phase 10: Windows release (version 1.0.0)

24 December 2026. The release is for Windows x64 only, for the owner's personal use.

## Completed

- **Installer** for the VST3 plugin and the standalone application, in the owner's
  language. It needs no Visual C++ package. Uninstalling leaves the user's presets alone.
- **Manual** with pictures: `docs/Uputstvo.pdf`, also installed with the program
- **Application icon**, drawn for this project
- **Official validators** in the automatic build. They test the plugin where the installer
  has put it.

## Test results

| Test | Result |
|---|---|
| Steinberg VST3 validator, standard | 47 passed, 0 failed |
| Steinberg VST3 validator, extensive | 537 passed, 0 failed |
| pluginval, strictness 10 of 10 | passed |
| Install, host check, start the application, install again, remove | passed on Windows |
| Own tests | all 8 groups passed on Windows |

The validator found one mistake: the plugin's only program had no name. It is corrected.

## Not done

- macOS and AU, Linux packages: left out at the owner's request. The code still builds
  there; one line each in `build.yml` switches them on.
- The installer is not digitally signed, so Windows shows a warning.
- No test in a real DAW, with real MIDI hardware, or by ear.

# Phase 9: optimization and endurance (version 0.9.0)

24 December 2026. Developed and tested on Linux x64; the automatic build is Windows only.
The plugin is for the owner's personal use.

## Completed

- **Faster engine.** Left and right are calculated together (SSE2), settings that stand
  still are not recalculated, oscillators that nobody hears only keep their phase, and
  slow library functions were replaced in the sample loops.
- **Preset changes without gaps.** Clearing the memory of all delays and reverbs used to
  take longer than a short audio block. It now costs nothing.
- **Less drawing.** Pages redraw only what has changed.
- **Endurance test** `qex_soak`: random keys, presets, knobs, cables, sequences, scales,
  tables, morphs and block sizes from two threads. `qex_presets speed` measures the load.

## Test results

| Test | Result |
|---|---|
| All DSP checks | 9,590 passed, 0 failed |
| Engine time for 50 presets, same machine | 2.64 s before, 1.87 s after (best of five): 29 % less |
| Load on GitHub's Windows machine, 43 presets, eight notes, Normal | 12.8 % of a core on average, 27.6 % at most |
| Slowest 128-sample block at a preset change | 4.3 ms before, 2.5 ms after, of 2.7 ms available on the slow test machine |
| Window with the Modulation page open | 66 % of a core before, 5 % after |
| Voice and Sequencer pages | 32 and 19 % before, 1 % after |
| Endurance | two runs of four hours of audio each: 3.2 million blocks, 161,000 changes, no invalid sample, no hanging note, memory constant at 96 MB |
| Two threads under ThreadSanitizer | no data race |
| Sound, 50 presets compared with version 0.8.0 | 44 differ by less than -119 dB; six with a pitch shifter differ, see below |

## Decisions

- The first round of changes gave exactly the same output, bit for bit, in all 50 presets.
  The fast sine, exponential and saturation came after that; they are within 1e-9.
- The pitch shifter looks for its splice point on a coarser grid first. It splices at other
  moments than before, so Shimmer, Octaver, Harmonizer, Microshift and Pitch Shifter are not
  the same sample by sample. Their pitch checks still pass.
- AVX2 would save roughly another tenth but would stop the plugin from loading on older
  processors. It is not used.
- Voices stay on one thread. Spreading them over several would endanger short block sizes.

## Known limits

- Starting many voices with the spectral oscillator at once is the most expensive moment. At
  128 samples it can fill a block on a slow computer. Use 256 samples or Eco there.
- Single blocks in the endurance test took up to seven times their length. The test machine was
  shared and busy, and the settings were random, so the cause of each cannot be told apart.
- "Hours" in the endurance test are hours of audio, calculated faster than real time.
- Not tested: a real DAW, and hours of use with the window open.

## New and modified files

New: `Source/Core/Simd.h`, `Tools/Soak.cpp`. Modified: `Math.h`, `Decimator.h`,
`VoiceFilter.h`, `Voice.*`, all oscillators, `Reverb.h`, `DspBlocks.h`, `EffectUnit.*`,
`MasterEffects.*`, `AnalogChain.h`, `Shapers.h`, `ModulationMatrix.*`, the pages,
`DspTests.cpp`, `PresetCheck.cpp`, `PanelCheck.cpp`, `CMakeLists.txt`, `build.yml`.

# Phase 8: presets and browser (version 0.8.0)

24 December 2026. Developed and tested on Linux x64; the automatic build is Windows only.

## Completed

- **300 factory presets** in the ten categories and numbers of the specification. Of
  these, 27 are the starter patches of earlier phases; 273 are new. Every preset has its own
  recipe in `Source/Presets/Factory/*.inc`.
- **Preset browser:** search, categories with counts, banks, tags, favourites, previous and
  next in the top line, a way back to the previous sound
- **User presets:** save, load, rename, delete (to the trash), duplicate, move between
  banks, import and export of single presets and whole banks, category, tags and notes.
  They are files in `Documents/Queen Elmyra Expanded/Presets/<bank>`.
- Presets hold the complete sound, with tuning, custom scale and wavetable. Quality, tempo,
  clock, MPE and Play belong to the instrument and stay when a preset is loaded.
- `qex_presets` measures all presets, sets their loudness and finds presets that sound alike.

## Test results

| Test | Result |
|---|---|
| All DSP checks | 9,575 passed, 0 failed |
| 300 presets played for five seconds each | all audible, below full scale, no offset, no error in a recipe |
| Similarity of all 44,850 pairs | closest pair 1.08 (limit 1.0), typical 5.6; eleven presets that were too close were rewritten |
| Every seventh factory preset exported and opened in another instance | same parameters, cables, sequences and order |
| Manager | 20 checks on files, names, banks, favourites, damaged and hostile files |
| Loading a preset | about 0.4 ms here |

## Decisions

- Factory presets are recipes in the program, not files, so they cannot be lost or changed.
  Duplicate one to make it your own.
- Similarity compares average spectrum, movement, envelope and stereo width over the same
  notes. It is a distance on a scale of this project's own, not a judgement of quality.
- Loudness is balanced by measurement. Percussive presets are limited by their peak and are
  therefore softer on average.

## Known limits

- **Nobody has listened to the presets.** They were designed from the engine's known
  behaviour and measured. Expect some that need retouching by ear.
- Sequenced and generative presets need Play or a running host. The list marks them "Play".
- User presets are read again when the browser opens after a change made by the plugin; files
  copied into the folder by hand appear after Show folder or a restart.
- Loading a factory preset with its own tuning replaces the tuning; presets without one
  return to 12-TET.

## New and modified files

New: `Source/Presets/{FactoryPresets,PresetManager}.*`, `Source/Presets/Factory/*`,
`Source/GUI/PresetPage.*`, `Tools/PresetCheck.cpp`. Modified: `PluginProcessor.*`,
`PluginEditor.*`, `Look.h`, `PanelCheck.cpp`, `CMakeLists.txt`.

# Phase 7: wavetable editor, MIDI Learn and interface polish (version 0.7.0)

24 December 2026. Developed and tested on Linux x64. The automatic GitHub build is now
Windows only, at the owner's request; macOS and Linux are switched off there.

## Completed

- **Wavetable editor** for the User table: freehand and straight-line drawing, 64 harmonic
  bars, six shapes, seven processes for one or all frames, up to 64 frames, spectral blend
  between the first and the last frame, undo, WAV import and export. It opens with **Edit**
  in oscillator A and starts from a built-in table or a file.
- **MIDI Learn** for every control: right-click a knob or fader, or switch MIDI Learn on
  (Performance page) and touch any control. Linked voices are learned as one. The
  assignments are saved with the project, not in patch files.
- **Interface:** larger small print, less dimming of inactive controls, labels shrink
  instead of being cut, larger arpeggiator knobs, centred signal path, a cut-off patchbay
  tab repaired. A click on the instrument's name opens a size menu (75 to 150 %); the size
  is saved with the project.

The owner accepted the existing visual design, so this phase refines it and does not
replace it.

## Test results

| Test | Result |
|---|---|
| All DSP checks | 9,575 passed, 0 failed |
| Harmonics of saw and square, harmonic editing | within 0.002 of theory; other harmonics unchanged |
| A drawn third harmonic, measured in the engine's audio | within 1 % |
| Editor through the real page | start, shape, blend, move, undo, export, import and patch file passed |
| Forty edits while no audio runs | memory stays limited, the last edit arrives |
| MIDI Learn | linked voices, replacement, refused pedal, project and patch files passed |
| Screenshots | all seven pages rendered at 75, 100 and 150 %; each looked at in at least one size |

## Decisions

- Every frame plays at full level and without offset. Level differences between frames are
  therefore not audible.
- Learned controllers move parameters on the interface thread, which hosts expect for
  automation. They follow within about 17 ms.
- Controller 64 (sustain) and channel mode messages 120 to 127 cannot be learned.

## Known limits

- Learned controllers do not work reliably during an offline bounce. Record them as
  automation first.
- A learned controller also keeps its built-in job, such as the modulation wheel.
- Menus and switches have no right-click menu. Learn them with the MIDI Learn switch on.
- The editor replaces oscillator A's Import button; import is now inside the editor.
- Not tested: real MIDI hardware, a real DAW, mouse work by a person.

## New and modified files

New: `Source/Oscillators/WavetableEditing.*`, `Source/GUI/WavePage.*`. Modified:
`PluginProcessor.*`, `PluginEditor.*`, `Controls.h`, `Look.h`, all pages, `DspTests.cpp`,
`PanelCheck.cpp`, `CMakeLists.txt`, `build.yml`.

# Phase 6: drones, chords, tuning, morph, randomize and performance (version 0.6.0)

24 December 2026. Built and tested on Linux x64. Windows and Linux are also built and
tested on GitHub. macOS is still switched off at the owner's request.

## Completed

- **Drone generator:** any voice can be a drone beside the keyboard. Gate, note or
  frequency, fine tuning, level, pan, fades, drift, movement; common root and nine chords,
  root from keys, slow evolution, freeze. A sequencer moves a drone without restarting it.
- **Play modes** Drone, Independent (one MIDI channel per voice), Layer, Split and
  Generative join Poly, Mono and Unison
- **Chords from one key:** 14 types, interval stack, learned chord memory, inversion,
  spread, strum, random
- **Tuning:** 12, 19, 24, 31 equal steps and imported Scala files; per-voice offset with Tune
- **Morph** between two stored sounds: parameters, connections, drawn LFO shapes, sequence
  steps, routing and effect order. The position can be automated and modulated.
- **Randomize** with two styles, four amounts, 13 parts that can be chosen or locked, one
  voice only, and Undo. Every candidate is played by a separate engine first; silent,
  overloaded or unstable results are discarded.
- **Voice page** and **Performance page**; a fifth patchbay page; six new patches

## Test results

| Test | Result |
|---|---|
| All DSP checks | 9,536 passed, 0 failed |
| Demo rendered again without the new functions | identical to phase 2, bit for bit |
| Equal temperaments and Scala import | exact in calculation, within 0.1 cent in the audio; seven damaged files refused |
| Drone pitch by note, chord and frequency | within 0.1 cent |
| Morph at both ends | same sound as the plain patch |
| 28 morph pairs swept back and forth | bounded, no memory allocated |
| Waveform change in the middle of a morph | no click above 3 % of the peak |
| 40 random sounds | all audible, bounded, loudness -29 to -19 dB; 1.05 tries on average |
| Randomize one part, 13 parts | no other part changes |
| 64 random sessions with drones, chords, tunings and mode changes | bounded, no memory allocated, no hanging notes |
| Panel check | chord learning, scale import, morph and randomize through the real plugin; saved and restored |

## DSP decisions

- Frequencies and times morph by ratio, other values linearly. Choices such as waveform
  change once, in the middle, under a 3 ms dip.
- The louder of the two morph sounds plays at the Volume setting; the other keeps its
  distance to it.
- Generative phrases are calculated from the song position. The same position therefore
  always plays the same notes, also after a jump or a bounce.
- Randomize follows musical limits per sound character, and is not uniform. It never
  switches on the arpeggiator or chords, and leaves tempo and tuning alone.

## Known limits

- While Morph is on, the sound knobs have no effect. The sound comes from A and B.
- Chords and their notes count in keys. In 19- or 31-step tuning with one step per key,
  chord shapes are therefore different intervals. "Nearest to key" keeps them close.
- Randomize takes about half a second per try here and may take a few seconds on a slow
  computer. It runs in the background and the present sound keeps playing.
- Randomize does not know an imported wavetable. It uses the built-in ones.
- MIDI Learn is not built yet. It follows in phase 7.
- The musical quality of random and generative results is checked by measurement only.
  Nobody has listened to them in a mix.

## New and modified files

New: `Source/Performance/{Harmony,Morph,Generative,Randomizer}.*`,
`Source/GUI/{VoicePage,PerformPage}.*`. Modified: `Parameters.h`, `SynthEngine.*`,
`Voice.*`, `ModulationMatrix.*`, `StarterPatches.cpp`, `PluginProcessor.*`,
`PluginEditor.*`, `Controls.h`, `ModPage.cpp`, `DspTests.cpp`, `PanelCheck.cpp`,
`CMakeLists.txt`.

# Phase 5: effects, routing and feedback (version 0.5.0)

24 December 2026. Built and tested on Linux x64. Windows and Linux are also built and
tested on GitHub. macOS is still switched off at the owner's request.

## Completed

- **Sixteen voice effect slots**, two per voice, serial or parallel, with **35 effects**:
  modulation, delay, distortion, spectral, pitch, experimental and spatial. Each has
  four controls, mix, input, output and bypass, and tempo sync where it makes sense.
- **Analog-style master chain:** four tube types with bias, harmonics, asymmetry and sag;
  eight distortion modes; stereo filter with separate or opposite sides
- **Twelve master modules:** Hall, Shimmer and Dark reverbs, multitap, tape echo, spectral
  delay, granular, frequency shifter, chorus, freeze, glitch, feedback network. Their
  order can be changed.
- **Routing:** Serial, Parallel, Hybrid and Cross-Voice; dual mono; five chains per voice
- **Eight separate stereo outputs** in the plugin, one per voice
- **Feedback matrix:** seven sources into six inputs, with filter, damping, delay and
  protection
- All continuous controls are modulation destinations. The patchbay has four pages.
- **Effects page** with a drawing of the actual signal path; four new patches

## Test results

| Test | Result |
|---|---|
| All DSP checks | 8,396 passed, 0 failed |
| Demo rendered again with all effects off | identical to phase 2, bit for bit |
| Every voice effect | exactly transparent at mix 0; audible and bounded at default and extreme settings |
| Reverb decay time, 12 cases | within 30 % of the Decay control in the mid band |
| Delay times, free and synced | within 2 samples |
| Pitch shifter, four intervals | within 6 cents |
| Four main distortions at 5 kHz | aliases below -48 dB |
| All 42 feedback paths at full amount, both signs, no protection | bounded, all audible |
| 72 random sessions with effects, reordering and voice outputs | bounded, no memory allocated |
| VST3 host check | voice output, state and mono/stereo passed |

CPU: a patch with eight voices, sixteen voice effects, tube, filter, tape echo and Hall
used 25-37 % of one core of the build server at 48 kHz, Normal. Single 128-sample blocks
peaked at 39-68 %. Sixteen distortions are the most expensive single choice, at
roughly 10-35 % extra.

## DSP decisions

- Distortions run at 4x oversampling with minimum-delay filters. Dry and wet are mixed
  inside, so blending does not cancel.
- Reverbs are 16-line feedback delay networks with modulated lines and separate low
  and high decay.
- The pitch shifter splices where the waveform matches best. A simpler version was
  about 60 cents off at one octave down and was replaced.
- Every feedback input passes a DC blocker, two filters, a level control and a limiter.
- Voice effects run on after the voice ends, until they are silent.

## Known limits

- The tube and distortion stages are behavioural models, not circuit simulations.
- Spectral effects delay their wet signal by one window, about 43 ms at 48 kHz. This is
  not reported to the host, because the dry signal is not delayed.
- Feedback has a minimum delay of 32 samples. Tuned feedback above about 1.5 kHz is
  therefore not possible through the matrix.
- Dual mono keeps voices apart up to the master modules. Reverbs, chorus and other
  stereo modules still spread them.
- Delays reach two seconds; longer tempo divisions are shortened to that.
- The feedback matrix has no oscillator source from other voices; use the patchbay.

## New and modified files

New: `Source/Effects/*`, `Source/MasterProcessing/*`, `Source/Routing/*`,
`Source/GUI/FxPage.*`. Modified: `Parameters.h`, `SynthEngine.*`, `Voice.*`,
`StarterPatches.cpp`, `PluginProcessor.*`, `PluginEditor.*`, `ModPage.cpp`, `Controls.h`,
tests, tools and `CMakeLists.txt`.

# Phase 4: sequencing (version 0.4.0)

24 December 2026. Built and tested on Linux x64. Windows and Linux are also built and
tested on GitHub. macOS is switched off at the owner's request and has not been built.

## Completed

- **Eight sequencers**, one per voice, with 32 steps each. Per step: on/off, gate, note,
  fine pitch, gate length, velocity, accent, probability, ratchet, slide, value
- **Seven orders:** forward, reverse, ping pong, random, pendulum, Euclidean, polymetric
- Per sequencer: length, division, swing, probability, random skip, step repeat,
  variation, transpose, gate scale, tempo sync or free rate, keyboard transpose or gate
- A sequencer can play its own voice, any other voice, or the free voices. Voices it
  plays are reserved, so the keyboard cannot steal them.
- **Four new modulation sources** per sequencer: value, note, gate, accent
- **Arpeggiator:** seven modes, 1-4 octaves, swing, accent, probability, ratchet, note
  repeat, direction, hold, latch, transpose, its own choice of voices, and transposing
  or stepping from sequencer 1. It runs together with the sequencers.
- **Clock:** host position, MIDI clock, or internal tempo; Play button and Follow Host
- **Recording** from the keyboard, live or step by step
- **Generator** for new sequences in eight scales
- **MIDI output** of the arpeggiator and sequencers
- **Sequencer page** with overview, step editor and arpeggiator; three new patches

## Test results

| Test | Result |
|---|---|
| All DSP checks | 6,397 passed, 0 failed |
| Step timing, 1,632 notes, six sample rates, random block sizes | within 1 sample of host position |
| Demo rendered again without sequencers | identical to phase 2, bit for bit |
| Host loops back | repeats the same notes, random settings included |
| 60 random sessions with jumps, tempo changes and live edits | bounded, no hanging notes, no memory allocated |
| VST3 host check | follows the host transport and delivers MIDI |

Tests found and fixed three faults: hanging arpeggiator notes when the play mode
changed, a lost first step when sequencer 1 drives the arpeggiator, and keys ignored
when the arpeggiator was switched on in the same block.

## DSP decisions

- Each step is a pure function of its number since song start. Song position alone
  decides what plays, so locating and looping are exact and random steps repeat.
- Audio blocks are split at every step, so notes start on their sample.
- Stopping, jumping and switching modes release all notes. The tests count every note-off.

## Known limits

- Sequences are saved with the patch and are not host parameters. Their settings are.
- Recording stores one note per step. A chord keeps its last note.
- Sequencer effects targets arrive with phase 5, and drone and split modes with phase 6.

## New and modified files

New: `Source/Sequencer/*`, `Source/Arpeggiator/*`, `Source/GUI/SeqPage.*`. Modified:
`Parameters.h`, `SynthEngine.*`, `Voice.*`, `VoiceAllocator.h`, `GlobalClock.h`,
`ModTypes.h`, `ModulationMatrix.cpp`, `StarterPatches.*`, `PluginProcessor.*`,
`PluginEditor.*`, `ModPage.cpp`, tests, tools and `CMakeLists.txt`.

# Phase 3: modulation (version 0.3.0)

24 December 2026. Built and tested on Linux x64. **Still not compiled or run on
macOS or Windows.**

## Completed

- **192 connections**, each with amount, offset, curve, slew, source scale,
  destination scale, invert, polarity, source voice and target voice
- **28 sources:** two LFOs per voice, two global LFOs, three envelopes, random,
  sample & hold, note random, audio follower, velocity, key track, aftertouch, pitch
  bend, mod wheel, MPE pressure, slide and pitch, clock, oscillators A, B and C,
  voice output, four macros
- **125 destinations:** every continuous parameter plus the pitch of each oscillator,
  including LFO rate and depth, envelope times and global controls
- **Cross-voice modulation:** any source of any voice can control any other voice
- **Audio rate** for 16 destinations: pitch and phase of A and B, levels, pulse width,
  table position, morph, harmonics, B amount, cutoff, resonance, voice level and pan
- **LFOs:** ten shapes including a drawn one, 24 tempo divisions, delay, fade-in,
  retrigger, unipolar, phase, offset
- **Clock** from the host, MIDI clock or an internal tempo
- **Modulation page:** patchbay with cables, connection list and editor, LFO display
  with drawing, generators and macros
- Right-click a knob to connect a source. An arc shows the modulated value.
- Five new starter patches

## Test results

| Test | Result |
|---|---|
| All DSP checks | 1,985 passed, 0 failed |
| Phase 2 demo rendered again without connections | identical file, bit for bit |
| Every destination | moves when connected, returns when disconnected |
| LFO rate at six sample rates | within 0.1 % |
| Cross-voice audio-rate sidebands | within 0.3 dB of theory |
| MIDI clock with jitter, 137 BPM | within 0.4 BPM |
| 60 random sessions with all 192 connections | bounded, no memory allocated |
| Panel and VST3 host checks | passed |

The CPU figures vary between runs on the shared build server. In the last run,
eight voices needed 17 % of a core without connections and 32 % with 192.

## DSP decisions

- All sources are calculated once per control block, at most 32 samples (0.7 ms at
  48 kHz), and used in the next one. This makes cross-voice loops independent of
  voice order. Values are ramped, not stepped.
- An oscillator that modulates its own voice acts with one oversampled sample of
  delay. Between voices the delay is 32 samples.
- Tempo-synced LFOs without retrigger are calculated from song position. They sound
  the same each time a passage is played.
- Frequencies and times are modulated in octaves, other values linearly.
- The patch reaches the audio thread through a lock-free triple buffer.

## Known limits

- Oscillator C pitch, and destinations outside the 16 above, follow audio signals at
  the control rate only.
- Menus and switches cannot be modulated. Switching them arrives with morphing.
- A voice accepts at most 48 audio-rate connections. Further ones run at control rate.
- The audio follower listens to its own voice. The plugin has no external input.
- Effect destinations arrive with phase 5 and sequencer sources with phase 4.

## New and modified files

New: `Source/Modulation/*`, `Source/GUI/ModPage.*`. Modified: `Parameters.h`,
`SynthEngine.*`, `Voice.*`, `MidiState.h`, `StarterPatches.*`, `PluginProcessor.*`,
`PluginEditor.*`, `Controls.h`, tests, tools and `CMakeLists.txt`.

# Phases 1 and 2

24 December 2026, version 0.2.0. Built and tested on Linux x64 with GCC 13.
The code also passes a Clang syntax check. **It has not yet been compiled or run on
macOS or Windows, and the AU has not been built.** That needs those systems.

## Phase 1, foundation

- CMake project; VST3 and Standalone on all systems, AU added on macOS
- DSP engine as a separate library without JUCE
- 120 parameters per voice x 8, plus 15 global: 975, all automatable
- Poly, Mono and Unison; 1-8 voices; four stealing rules; three note priorities
- Velocity, pitch bend, mod wheel, sustain pedal, channel and polyphonic pressure
- MPE: per-note pitch, pressure and slide (lower zone, master channel 1)
- Complete state in the host project, patch files, 10 starter patches
- 32-bit and 64-bit host buffers, mono and stereo output

## Phase 2, synthesis

- **Oscillator A:** ten shapes, five factory wavetables, WAV import, band-limited sync
- **Oscillator B:** linear, exponential and phase modulation, ring, sync, cross and
  table modulation, all at audio rate, with its own modulation rate
- **Oscillator C:** resonator, five noises, granular (including live oscillator A),
  spectral, feedback, additive
- Four routings and four direct oscillator links
- Ten filter types built on four different models
- Three envelopes per voice: ADSR/ADR, retrigger, legato, loop, invert
- Glide, four quality modes (1x, 2x, 4x and 8x oversampling)
- Working 1200 x 850 panel, 75-150 %

## Test results

| Test | Result |
|---|---|
| DSP checks | 1,278 passed, 0 failed |
| Pitch error, 126 cases, six sample rates | below 0.1 cent |
| Worst alias, saw at 2.8 kHz | -80 dB (Eco) to -82 dB (Ultra) |
| All feedback paths at maximum, 20 s, 24 combinations | bounded, no DC |
| 180 random sessions with random patches, notes and block sizes | bounded, no memory allocated while processing |
| Memory and undefined-behaviour checker | clean on the tests run with it |
| Finished VST3 loaded in a test host | passed at six sample rates; state restored exactly |

CPU, 8 voices at 48 kHz, share of one core of the build server:

| Patch | Eco | Normal | High | Ultra |
|---|---|---|---|---|
| Saw + FM + ladder | 8 % | 13 % | 20 % | 35 % |
| Wavetable + PM + resonator | 9 % | 16 % | 26 % | 46 % |
| Additive + sync + granular | 9 % | 16 % | 26 % | 48 % |
| Spectral | 12 % | 16 % | 26 % | 47 % |

Not tested: real DAWs, `pluginval`, `auval`, MIDI hardware, runs longer than 20 s,
and listening by a person.

## DSP decisions

- **One oversampled block per voice** holds oscillators, drive and filter. It is
  capped at 384 kHz, so Ultra means 8x at 48 kHz but 2x at 192 kHz.
- **Sync** corrects the step at its exact position between samples.
- **Phase modulation** is tested against theory: the first three sidebands match
  their Bessel-function values within 0.3 dB.
- **Resonator** uses rotating modes, which stay stable while the pitch moves.
- **Spectral** spreads its FFT over the hop. A first version peaked at 142 % of a
  256-sample buffer; it now stays near a third.
- **Stolen voices** fade for 3 ms before the new note, which avoids clicks.
- The output is exactly linear below -2 dBFS. Above that a soft limiter protects
  against overload.

## Known limits

- The panel is a working panel, not the final design of section 24.
- The resonator is a modal model with 12 modes. The ladder filter uses a one-step
  estimate for its nonlinearity.
- Glide applies to the whole voice, not to each oscillator.
- The modulation envelope has ten fixed targets until the matrix arrives.
- The wavetable editor belongs to phase 7. Import works now.
- This Linux build has no ALSA audio in the standalone app, because the headers
  were missing on the build server. The VST3 is not affected.

## Remaining

Phases 6 to 10: drone, chord, microtonal, morph and randomize; final
interface; 300 presets; optimization; release builds.

## Source files (all new)

| Folder | Content |
|---|---|
| `Source/Core` | Parameters, engine, decimator, math and FFT |
| `Source/Oscillators` | A, B, C and the wavetable, resonator, granular and spectral engines |
| `Source/Voices` | Voice, allocator, filter, envelope |
| `Source/MIDI` | Controllers and MPE |
| `Source/Presets` | Starter patches |
| `Source/Plugin`, `Source/GUI` | JUCE processor, panel, drawn controls |
| `Tests`, `Tools` | DSP tests, host check, panel check, demo renderer |
