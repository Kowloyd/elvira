R"QEX(
Broken Radio|radio,crushed|=Broken Radio
Sample & Scold|random,stepped|=Sample & Scold
Dial-up Oracle|digital,chirps|A:sqr:.5 L1:sh:21 lfo1>a_semi=.8 L2:sh:5 lfo2>b_amount=.6 B:ring:.4:1.9 F:bp:1700:.3 V1:bitcrusher:.6 E:.001:1:1:.05 H:hall:.1:.2
White Lodge|noise,rhythmic|A:sin:0 C:white:.8 F:sv:900:.7 L1:sh:1:15 lfo1>f_cutoff=.3 L2:pul:1:12 l2_uni=1 lfo2>v_level=-.6 E:.001:1:1:.1 V1:ping_pong:.3 H:dark:.25
Bit Rot|lo-fi,decay|A:wt.digital:.5 M:3:-.5:.1:2:.5 V1:bitcrusher:.9:.2:.4:.6 V2:glitch:.5 E:.001:1.5:.5:.3 L1:rnd:6 lfo1>fx1_p2=.4 H:hall:.15
Geiger Romance|clicks,random|A:sin:.1 C:digital:.3 G:8:9:.5:12:1 C:machine:.7 c_g_env=2 E:.001:1:1:.2 F:hp:900:.2 L1:rnd:1 lfo1>c_g_density=.5 lfo1>c_g_pos=.6 V1:stereo_spread:.6 H:hall:.3
Corrupted Lullaby|glitch,bells|A:sin:.6 B:pm:.2:4 Ep:.001:1:.6 V1:glitch:.7:.55:.8:.3:.6 V2:pitch:.3:.6 H:glitch:.4 H:hall:.3
Packet Loss|stutter,vocal|A:wt.vocal:.6 V1:stutter:.9:.6:.8:.1:.5 V2:buffer_repeat:.6:.3:.5 E:.01:1:1:.2 L1:sh:3 lfo1>a_wtpos=.6 H:dark:.2
Hard Disk Funeral|mechanical,noise|A:tri:.2 C:machine:.8 G:12:45:.2:-7:.3 L1:sh:1:18 lfo1>c_g_pitch=.4 lfo1>c_g_pos=.3 F:bp:1300:.4 E:.001:1:1:.1 V1:resonator:.4:.6:.4 H:hall:.15:.3
Tesla Coil|electric,zap|A:rsaw:.5 B:exp:.5:.31 L1:rnd:24 lfo1>b_amount=.5 lfo1>v_level=.4 C:white:.3 F:hp:700:.4 E:.001:.6:.7:.1 V1:foldback:.5 H:dark:.25
Granular Accident|granular,scatter|A:sin:0 C:machine:.8 G:70:80:.5:0:1 L1:rnd:4 lfo1>c_g_size=.4 lfo1>c_g_pitch=.5 E:.01:1:1:.6 F:lp12:6000:.1 H:grain:.5 H:hall:.2 V1:granular_delay:.4
Modem Choir|formant,digital|A:pul:.4 B:ring:.5:3 F:form:900:.7 L1:sh:9 lfo1>f_morph=.8 L2:sqr:4 lfo2>a_semi=.25 E:.01:1:1:.3 V1:chorus:.4 H:hall:.2
Cassette Autopsy|tape,wobble|A:saw:.4 C:brown:.2 V1:vibrato:.9:.35:.7:1 V2:tape_delay:.4:.4:.6:.9:1 F:bp:900:.15 E:.02:1:.9:.5 L1:rnd:.8 lfo1>v_level=.4 T:starved:.5 H:dark:.15
Error 418|random,beeps|seq:1-3:7:72:16:.55:418 sq_mode=3 sq_var=.6 A:sqr:.4 Ep:.001:.05:.03 v_pan=[-.6,0,.6] V1:bitcrusher:.5 note_random>f_cutoff=-.3 F:lp12:9000:.2 H:hall:.15:.2
Sandstorm Engine|noise,sweeping|A:rsaw:.2:-1 C:pink:.8 F:bp:500:.65 L1:smooth:.7 lfo1>f_cutoff=.35 L2:sin:9 lfo2>v_level=.2 E:.5:1:1:1.5 V1:flanger:.5:.3 Di:diode:.3:.5 H:dark:.25
Fax from Beyond|screech,ring|A:sqr:.4:1 V1:ring_modulator:.8:.7:.5:.5:.4 L1:sqr:13 lfo1>a_semi=.5 L2:smooth:.5 lfo2>fx1_p1=.3 E:.001:1:1:.05 F:bp:2200:.3 H:tape:.2
Particle Counter|clicks,arp|arp:random:18:4:.2 ar_prob=.6 A:sin:.2 C:digital:.7 Ep:.001:.02:.02 F:bp:3000:.5 Fk:.6 V1:rhythmic_delay:.4 note_random>v_pan=.8 H:hall:.25
Feedback Kitten|feedback,squeal|A:tri:.4 C:fb:.6 X:.9:.8 fb3_filter=.7 fb_time=3 F:sv:1400:.6 L1:smooth:.8 lfo1>f_cutoff=.25 lfo1>c_f_tone=.5 E:.05:1:1:.4 H:hall:.2
Null Island|digital,cold|A:wt.digital:.45 a_wtpos=.7 V1:spectral_processor:.8:.5:.7:.55 E:.3:1:1:1 L1:sh:2 lfo1>a_wtpos=.7 lfo1>fx1_p3=.1 H:sdel:.35 H:hall:.2
Angry Printer|rhythm,noise|euc:1:48:9:16 euc:2:60:7:15:2 euc:3:55:11:16 A:sqr:.3 C:digital:.6 Ep:.001:.05:.02 F:bp:1200:.5 seq_mod>f_cutoff=.3 V1:hard_clip:.5 v_pan=[-.5,0,.5] H:hall:.12:.2
Spectral Gravel|spectral,rough|A:sin:.1 C:spec:.7 S:.8:0:.8:.7 L1:rnd:9 lfo1>c_s_peak=.7 lfo1>c_s_stretch=.4 E:.01:1:1:.4 V1:bitcrusher:.4:.45:.5 H:dark:.25
Shortwave Seance|radio,voices|C:choir:.5 G:90:12:.6:-5:.9 A:sin:.2 V1:frequency_shifter:.6:.55:.5:.3 V2:bitcrusher:.3 L1:smooth:.6 lfo1>fx1_p1=.06 lfo1>c_level=.4 F:bp:1200:.3 E:.2:1:1:1 H:tape:.35 H:dark:.2
Cat on the Keyboard|chaos,random|seq:1-5:7:60:16:.4:99 sq_mode=3 sq_var=.8 sq_div=[15,16,17,18,12] A:tri:.4 B:exp:.3:2.3 Ep:.001:.2:.2 note_random>b_amount=.5 note_random>v_pan=.8 V1:glitch:.4 H:hall:.25
Melting Hard Drive|falling,crushed|A:saw:.5 M:0:-.6:3:1:1 V1:bitcrusher:.7:.35:.3 V2:buffer_repeat:.4 L1:sh:16 mod_env>l1_rate=-.3 lfo1>v_level=.4 E:.001:1:1:.4 F:lp24:3500:.3 H:dark:.2
Interference Pattern|beating,phase|A:sin:.5 B:exp:.25:1.01 Bl:sin:.4:0:19 L1:sin:.13 lfo1>b_amount=.4 V1:frequency_shifter:.5:.51:.5:.5:1 E:.05:1:1:.8 F:lp12:8000:.1 H:hall:.2
)QEX"
