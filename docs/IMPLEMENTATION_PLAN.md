# Queen Elmyra Expanded: technical implementation plan

Based on the full specification (sections 1-32). Written before the code; the
"Status" column is the only part updated as phases finish.

## 1. Decisions that shape everything else

| Decision | Reason |
|---|---|
| The DSP engine is a plain C++20 library with no JUCE include. The plugin links to it. | Section 2 requires an engine independent of the interface. It also lets the tests run in seconds, without a plugin host. |
| All DSP state and signals are 64-bit. The plugin accepts 32-bit and 64-bit host buffers. | High-Q filters at 192 kHz x 8 lose precision in 32-bit. One precision means one code path to test. Cost: half the SIMD width. |
| Oscillators, wavefolding and filter run together in one oversampled block per voice, decimated once. | Sync, audio-rate FM, folding and filter drive all create harmonics above Nyquist. One oversampled island is cheaper than one per module and handles feedback between modules. |
| One table defines every parameter (`Core/Parameters.h`). Host parameters, state, interface and tests all read it. | Prevents controls that exist in the interface but not in the engine. |
| Every voice has its own full parameter set. The interface has a "link voices" switch. | Eight truly independent voices (sections 3, 11, 12) cannot share a patch. Linked editing keeps ordinary polyphonic patches practical. |
| Parameter IDs are permanent. New ones may be added, existing ones never renamed. | Preset compatibility (section 30, rule 18). |

## 2. Signal flow

```
        per voice, x8, oversampled 1x / 2x / 4x / 8x             base rate
 +------------------------------------------------------+
 | OSC A <--> OSC B <--> OSC C  (routing + 5 mod links) |
 |   |          |          |                            |   +-----------+
 |   +---- voice mixer ----+--> drive --> filter --> VCA |-->| FX 1/2 P5 |--+
 +------------------------------------------------------+   +-----------+  |
                                                                            v
   voice bus (8 stereo pairs) --> routing + feedback matrix (P5) --> master FX (P5)
                                                    --> DC block --> safety limiter --> out
```

## 3. Dependencies between phases

```
P1 foundation -> P2 synthesis -> P3 modulation -> P4 sequencing -> P6 drone / morph / randomize
                      |                |                                 ^
                      +-> P5 effects <-+---------------------------------+
P3 + P4 + P5 + P6 -> P7 interface -> P8 presets -> P9 optimization -> P10 release builds
```

- Phase 3 comes before 4 and 5: sequencer lanes and effect parameters are matrix
  sources and destinations, so the matrix defines their format.
- The 300 presets come after phase 6. A preset made earlier would need redoing
  each time a module arrives.
- Optimization is measured in every phase, not left to phase 9. The test
  suite prints the CPU load of 8 voices each time.

## 4. DSP design per module

| Module | Method | Known compromise |
|---|---|---|
| Classic waves, wavetables | 2048-point tables, 10 band-limited levels built by FFT, 4-point Hermite reading | Top level holds 512 harmonics, so a 27 Hz saw stops at 14 kHz |
| Hard sync | Phase reset with a 2-point polyBLEP correction at the sub-sample position | Slope discontinuities are left to oversampling |
| Linear FM, PM | Through-zero phase accumulator; table level follows the instantaneous frequency | Extreme indices still alias in ECO |
| Resonator | 12 complex-rotator modes with string / tube / bell ratios | Modal model, not a waveguide; no nonlinear coupling |
| Granular | 16 grains per voice, internal sources or live Osc A | Sample import arrives with the interface phase |
| Spectral | Inverse-FFT synthesis, 75 % overlap | Pitch is updated once per hop (about 10 ms) |
| Filters | Zero-delay-feedback SVF cascades, separate ladder, comb and formant models | Ladder uses a one-step nonlinear estimate, not full Newton iteration |
| Tube stage (P5) | Oversampled asymmetric waveshaper with bias shift and a sag envelope | Behavioural model, not a circuit simulation |
| Reverbs (P5) | 16-line modulated feedback delay networks, one tuning per reverb | |

## 5. CPU risks

| Risk | Mitigation |
|---|---|
| 8 voices x 3 oscillators x oversampling at 192 kHz | Quality modes. Cap the internal rate at high host rates (P9). Silent voices cost nothing. |
| 16 per-voice effects, several with FFTs (P5) | Spectral effects share one FFT plan; hops staggered between voices. |
| 128 connections x 8 voices at audio rate (P3) | Matrix compiled to a flat list of active connections. Only connections marked audio-rate run per sample. |
| Drone voices never go idle | Budget must assume 8 active voices at all times. |

Target: 8 voices with effects under 40 % of one modern core at 48 kHz, NORMAL.

## 6. Technical and project risks

1. **Feedback stability (section 17).** Every loop gets a DC blocker, a bounded
   saturator and a loop-gain limit. Tests run each loop at maximum for minutes.
2. **Parameter count.** Full per-voice independence means about 1,000 host
   parameters. Hosts accept this, but automation lists get long. Names start with
   the voice number, and sequencer steps will be stored as state, not parameters.
3. **Morphing discrete settings (section 19).** Waveform or filter type cannot
   be interpolated. They will switch at the midpoint under a short crossfade.
4. **300 distinct presets.** This is sound-design work, not code. They need
   listening by a person. Automated checks can catch silence, clipping and
   near-duplicates, not whether a sound is good.
5. **Platforms.** AU exists only on macOS, and Mac and Windows binaries must be
   compiled on those systems. The project includes an automated build for them.
6. **Signing.** macOS distribution needs an Apple Developer ID and notarization.
7. **JUCE license.** JUCE 9 is AGPLv3 or commercial. Closed-source sale needs the
   commercial license.
8. **Name.** "Queen Elmyra" is Neutral Labs' current product. Public release under
   that name needs their permission. The product name is one CMake setting.

## 7. Phases and exit tests

| Phase | Content | Finished when | Status |
|---|---|---|---|
| 1 Foundation | Build system, formats, parameters, MIDI, allocation, state | Plugin loads in a host, plays, restores its state | done |
| 2 Synthesis | 3 oscillator engines, mixer, filters, envelopes, glide | Pitch, aliasing, filter, envelope and stability tests pass at all six sample rates | done |
| 3 Modulation | 2 LFOs per voice, global LFOs, random, S&H, 128+ connection matrix, cross-voice | LFO frequency and routing tests; no allocation while patching | done |
| 4 Sequencing | 8 x 32-step sequencers, arpeggiator, clocks | Step timing within 1 sample of host position | planned |
| 5 Effects | 16 voice slots, analog-style master, 12 master effects, feedback and routing matrices, separate voice outputs | Every loop bounded at maximum settings | planned |
| 6 Expanded | Drone, chord, microtonal, morph, randomize, remaining operating modes | Random patches always bounded and audible | planned |
| 7 Interface | Final hardware-inspired design, patchbay, wavetable editor, 75-150 % | Every control bound to a parameter; screenshots at each scale | planned |
| 8 Presets | 300 presets, browser, banks, tags | Silence, level and similarity checks, then listening | planned |
| 9 Optimization | Profiling, SIMD, long stress runs | CPU target met; 8-hour run without error | planned |
| 10 Release | All platforms, pluginval, auval, host tests, installers | All validators pass on real machines | planned |

Some items have been moved earlier because the engine cannot work without them:
oversampling and quality modes (P9 to P2) and Mono and Unison modes (P6 to P1).
