R"QEX(
Clockwork Court|sequence,melodic|=Clockwork Court
Polymeter Garden|sequence,polymeter|=Polymeter Garden
Arp Machine|arpeggio,bass|=Arp Machine
Dub Factory|sequence,dub|=Dub Factory
Chain Reaction|cross-mod,gated|=Chain Reaction
Berlin Express|sequence,bass|line:1:15:.5:36,36,48,36,39,36,48,43 line:2:15:.4:0,60,0,63,0,67,0,70,0,72,0,67 A:saw:.6 F:ladder:500:.45:.3 Fe:.001:.2:.1:.2:3 E:.001:.3:.4:.15 GL1:sin:.05 glfo1>f_cutoff=.15 2.a_wave=5 2.v_pan=.4 H:tape:.3:.65:.55 T:warm:.4
Eight Hands Clapping|polyrhythm,percussion|euc:1:36:3:8 euc:2:43:5:8:1 euc:3:55:7:16:2 euc:4:60:5:12 euc:5:67:3:7 euc:6:72:4:9:1 A:sin:.4 C:res:.7 R:.5:.3:0:.5:.4 M:0:.15:.001:.04:0 Ep:.001:.25:.15 v_pan=[0,-.3,.3,-.6,.6,-.8,.8,0] H:hall:.2:.3:.3
Night Bus|sequence,synthwave|line:1:15:.6:33,33,33,33,33,33,45,33,29,29,29,29,31,31,43,31 line:2:12:.5:57,0,60,64,0,60,69,0 A:saw:.6 F:lp24:700:.2:.3 Fe:.001:.25:.2:.2:2 E:.001:.4:.6:.2 2.a_wave=5 2.a_pw=.3 2.f_cutoff=1800 V1:chorus:.35 H:hall:.25 T:warm:.4
Pinball Queen|random,playful|seq:1-3:4:60:13:.6:21 sq_mode=3 A:sin:.5 B:pm:.3:3 Ep:.001:.3:.4 seq_mod>b_ratio=.05 v_pan=[0,-.6,.6] V1:ping_pong:.4 H:shimmer:.2
Concrete Techno|sequence,distorted|line:1:15:.3:36,0,36,36,0,36,0,48,36,0,36,34,0,36,0,39 A:sqr:.7 F:ladder:280:.7:.6 Fe:.001:.14:0:.1:3.5 E:.001:.2:.5:.08 L2:sin:.07 lfo2>f_cutoff=.15 Di:transistor:.5:.8 H:hall:.2:.3:.3
Marimba Orbit|sequence,wood|seq:1:4:60:7:.8:3 seq:2:4:48:9:.6:5 seq:3:4:72:11:.5:8 A:sin:.5 B:pm:.12:4 C:res:.4 R:.6:.5:0:.2 Ep:.001:.5:.4 v_pan=[0,-.5,.5] H:hall:.3
Ratchet Psalm|arp,ratchet|arp:updown:12:2:.4 ar_ratchet=3 ar_accent=3 A:pul:.5 a_pw=.2 F:lp24:1200:.4 Fe:.001:.15:.1:.1:2.5 E:.001:.2:.4:.2 V1:digital_delay:.3 H:hall:.25
Glass Escalator|arp,bells|arp:up:15:3:.7 A:sin:.5 B:pm:.25:3.5 Ep:.001:.6:.5 V1:ping_pong:.35:.6:.5 H:shimmer:.35 note_random>v_pan=.4
Slow Train Coming|sequence,dub|line:1:12:.7:36,0,0,43,0,0,41,39 line:2:9:.3:0,60,0,60 A:tri:.7 F:lp24:500:.3 E:.004:.4:.7:.2 2.a_wave=2 2.c_level=0 2.f_cutoff=1500 2.f_type=4 H:tape:.45:.7:.65 H:dark:.2 T:warm:.5
Broken Metronome|glitch,sequence|euc:1:60:5:13 euc:2:84:3:11:2:12 euc:3:36:4:15 A:sin:.4 C:digital:.4 Ep:.001:.07:.05 M:0:.4:.001:.02:0 sq_var=.4 V1:glitch:.5 v_pan=[-.4,.6,0] H:hall:.2:.3
Trance Reactor|gate,pad|A:saw:.4 Bl:saw:.4:0:10 L1:pul:1:15 l1_width=.4 l1_uni=1 lfo1>v_level=-.75 GL1:sin:.08 glfo1>f_cutoff=.2 F:lp24:1400:.3 E:.01:1:1:.5 V1:ping_pong:.35 V2:ensemble:.4 H:hall:.3
Tribal Circuitry|percussion,polyrhythm|euc:1:38:5:16 euc:2:50:7:16:3 euc:3:57:3:16:2 euc:4:74:9:16 A:sin:.8 M:0:.25:.001:.05:0 Ep:.001:.2:.12 4.c_type=1 4.c_level=.6 4.a_level=.1 4.ae_decay=.05 2.b_amount=.3 2.b_ratio=1.6 V1:soft_clip:.4 H:hall:.2:.3:.4 seq_accent>v_level=.2
Neon Rain|arp,random|arp:random:15:3:.5 ar_prob=.8 A:tri:.4 Bl:pul:.3:1:5 F:lp24:2000:.3 Fe:.001:.2:.2:.2:1.5 E:.001:.3:.4:.4 V1:rhythmic_delay:.45 V2:chorus:.4 H:hall:.35
Bucket Brigade|sequence,delay|line:1:9:.4:57,0,64,60 A:sqr:.5 F:lp24:900:.35 Fe:.001:.2:.1:.1:2 E:.001:.25:.3:.2 V1:analog_delay:.55:.62:.7:.4:.6 H:mtap:.3 L1:smooth:.2 lfo1>fx1_p1=.02
Wind-up Universe|sequence,evolving|seq:1-6:2:48:16:.35:40 sq_length=[16,15,14,13,12,11] sq_var=.3 A:harm:.35 a_harm=.3 C:res:.4 R:1.5:.2:0:.4 Ep:.002:.9:.8 a_oct=[-1,0,0,1,0,1] v_pan=[0,-.4,.4,-.8,.8,0] H:shimmer:.25 V1:tape_delay:.25
Hammer and Sine|sequence,minimal|line:1:15:.4:36,0,0,0,36,0,0,0,36,0,0,0,36,0,0,38 line:2:15:.3:0,0,67,0,0,0,67,0,0,70,0,0,67,0,0,0 A:sin:.9 M:0:.35:.001:.05:0 Ep:.001:.25:.1 2.me_amount=0 2.b_amount=.2 2.b_ratio=2 H:hall:.2:.4 V1:tube:.4
Spider Logic|sequence,fast|seq:1-2:3:57:15:.75:77 sq_div=18 A:wt.digital:.5 M:3:.5:.001:.1:0 F:bp:1500:.4 Ep:.001:.1:.1 v_pan=[-.6,.6] V1:microshift:.5 H:dark:.25
Copper Rain Chain|arp,resonator|arp:order:12:2:.8 A:sin:0 C:res:.9 R:1.4:.25:0:.5 Ep:.001:1.5:1 note_random>c_r_material=.3 V1:ping_pong:.35 H:hall:.35
March of the Automata|sequence,brass|line:1:12:.5:36,0,43,0,36,0,43,41 line:2:12:.4:60,60,0,63,0,60,58,0 line:3:12:.4:67,67,0,67,0,63,62,0 A:saw:.5 F:lp24:500:.2 Fe:.02:.2:.4:.1:2.5 E:.01:.3:.7:.12 v_pan=[0,-.4,.4] T:warm:.5 H:hall:.25
Pulse Width Parade|gate,PWM|A:pul:.5 L1:tri:1:12 lfo1>a_pw=.4 L2:pul:1:12 l2_width=.55 l2_uni=1 lfo2>v_level=-.6 F:lp24:1700:.3 E:.005:1:1:.3 V1:phaser:.35 H:tape:.3
Metal on Metal on Metal|sequence,FM|euc:1:36:4:16 euc:2:55:7:16:1 euc:3:79:11:16 A:sin:.5 B:lin:.55:1.41 b_ratio=[.5,2.76,5.4] M:1:.5:.001:.08:0 Ep:.001:.18:.1 V1:bitcrusher:.3 Di:diode:.35:.6 H:hall:.2:.3:.2 v_pan=[0,-.5,.5]
Lunar Bossa|sequence,soft|line:1:12:.8:33,0,40,33,0,40,38,0 line:2:12:.4:0,60,0,64,67,0,64,0,71,0 A:tri:.6 F:lp12:1200:.1 E:.005:.6:.5:.3 2.a_wave=0 2.b_amount=.15 2.b_ratio=2 V1:chorus:.35 H:hall:.25
Dominoes|arp,falling|arp:down:16:4:.6 ar_swing=.2 A:tri:.5 B:pm:.15:1 Ep:.001:.35:.3 F:lp24:2500:.2 V1:tape_delay:.4 H:hall:.3
Strobe Temple|gate,choir|A:wt.vocal:.5 L1:sh:1:15 l1_uni=1 lfo1>v_level=-.7 lfo1>a_wtpos=.4 F:lp12:3500:.1 E:.01:1:1:.4 V1:ping_pong:.4:.7 H:dark:.35
Cog and Crown|sequence,polymetric|seq:1-4:1:48:16:.5:9 sq_mode=6 sq_length=[5,7,9,11] sq_pulses=[3,4,5,8] A:pul:.45 a_pw=.35 F:lp24:1100:.35 Fe:.001:.18:.1:.1:2 E:.001:.25:.3:.2 a_oct=[-1,0,0,1] v_pan=[0,-.5,.5,.2] H:tape:.25 H:hall:.2
)QEX"
