Factory presets. One per line: Name|tags|recipe. The recipe is a list of words.

A:wave:level:octave        oscillator A (sin tri saw rsaw sqr pul add fold harm wt.sweep wt.vocal ...)
B:mode:amount:ratio        oscillator B as modulator; Bl:wave:level:octave:cents as a sound
C:type:level:octave        res spec fb add, noise (white pink brown digital metal), grains (glass choir machine live)
R G S X D                  settings of resonator, grains, spectrum, feedback, partials
F:type:cutoff:reso:drive   filter; Fe:a:d:s:r:octaves its envelope; Fk key tracking
E:a:d:s:r / Ep:a:d:r       amp envelope with or without sustain; M:target:amount:a:d:s mod envelope
L1 L2 GL1 GL2:wave:rate:div    LFOs; a third value switches tempo sync on
V1 V2:effect:mix:p1..p4    voice effects; H:module:mix:p1..p5 master effects; T Di MF tube, distortion, filter
dr:notes / drall:chord:root    drones; seq, line, euc: sequences; arp, ch, gen, tune
source.voice>target.voice=amount    a cable; parameter=value; parameter=[one value per voice]
2.word or 1-3.word         only for these voices

levels.inc is written by "qex_presets levels <file>": the volume that makes all presets equally loud.
Run it again after changing a recipe.
