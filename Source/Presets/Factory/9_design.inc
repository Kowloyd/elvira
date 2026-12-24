R"QEX(
Laser Tag|zap,game|A:saw:.6 M:0:.9:.001:.14:0 Ep:.001:.25:.1 F:lp24:7000:.2 V1:digital_delay:.3 H:hall:.15 velocity>me_amount=.2
Coin of the Realm|game,8-bit|A:sqr:.5 L1:sqr:9 l1_retrig=1 l1_uni=1 l1_fade=0 lfo1>a_semi=.25 Ep:.001:.35:.1 V1:bitcrusher:.3 F:lp12:9000:.1
UFO Landing|sci-fi,wobble|A:sin:.6 L1:sin:7 lfo1>a_semi=.18 L2:tri:.3 lfo2>l1_rate=.12 M:0:-.5:5:1:1 E:.1:1:1:1.5 V1:flanger:.4 H:dark:.35
Teleporter|sci-fi,swirl|A:harm:.4 a_harm=.5 L1:saw:3 mod_env>l1_rate=.35 lfo1>a_semi=.6 M:0:.4:2:1:1 E:.3:1:1:1 V1:phaser:.6:.5:1:.8 H:shimmer:.45
Dragon Yawn|creature,vocal|A:saw:.4:-2 C:brown:.4 F:form:400:.7:.3 Fe:.6:1:.2:1:1.5 M:0:-.2:.5:2:.6 E:.4:1.2:.4:1 L1:smooth:14 lfo1>v_level=.35 lfo1>f_morph=.4 V1:pitch:.4:.35 H:dark:.35
Robot Small Talk|speech,robot|A:pul:.5 a_pw=.2 F:form:900:.75 L1:sh:7 L2:smooth:4 lfo1>f_morph=.9 lfo2>a_semi=.3 lfo1>f_cutoff=.1 E:.01:1:1:.1 V1:ring_modulator:.35:.3 H:hall:.12:.2
Force Field|hum,sci-fi|A:rsaw:.35:-1 Bl:rsaw:.35:-1:13 L1:sin:31 lfo1>v_level=.4 F:lp24:900:.4 L2:sin:.4 lfo2>f_cutoff=.12 E:.2:1:1:.8 V1:flanger:.6:.15:.8:.85 H:dark:.25
Sword from Stone|metal,sweep|A:sin:.1 C:res:.8:1 R:4:0:.5:.95:.7 M:8:.3:.3:.6:1 C:res:.8:1 F:hp:1500:.4 Fe:.25:.6:.3:1:1.5 Ep:.12:2.5:1.5 C:res:.8:1 H:hall:.4 V1:stereo_spread:.4
Heartbeat Under Floor|pulse,body|line:1:12:.4:28,28,0,0,0,0,0,0 A:sin:1 M:0:.12:.001:.06:0 Ep:.004:.25:.15 F:lp24:180:.3:.4 H:dark:.3:.6 T:warm:.5
Wind through Keyhole|wind,whistle|A:sin:0 C:pink:.8 F:comb:900:.9 L1:smooth:.35 L2:smooth:.6 lfo1>f_cutoff=.12 lfo2>c_level=.5 E:.8:1:1:1.5 H:dark:.35 V1:stereoizer:.5
Boiling Kettle|bubbles,rising|A:sin:.4 L1:sh:15 mod_env>l1_rate=.25 lfo1>a_semi=.9 M:0:.3:5:1:1 E:.1:1:1:.5 C:white:.15 F:bp:900:.5 V1:chorus:.3 H:hall:.25
Time Machine|spin,riser|A:wt.metal:.4 L1:pul:1.5 l1_uni=1 lfo1>v_level=-.6 mod_env>l1_rate=.5 M:3:1:7:1:1 E:.05:1:1:.6 V1:frequency_shifter:.4:.54:.5:.6:.8 H:shimmer:.4
Submarine Ping|sonar,echo|A:sin:.8:1 Ep:.002:.6:.4 V1:multitap:.4:.8:.6:.6 F:bp:1500:.4 Fk:1 H:dark:.55:.9:.8
Door of the Tomb|creak,slow|A:pul:.4:-2 a_pw=.05 L1:rnd:11 lfo1>a_semi=.5 lfo1>v_level=.5 F:bp:700:.7 L2:smooth:1.3 lfo2>f_cutoff=.25 E:.1:1:1:.4 V1:resonator:.4:.25:.6 H:dark:.45:.9
Helicopter Dream|rotor,chop|A:sqr:.3:-2 C:brown:.8 L1:rsaw:11 lfo1>v_level=.6 lfo1>f_cutoff=.15 F:lp24:700:.3 L2:sin:.1 lfo2>v_pan=.8 lfo2>l1_rate=.03 E:.6:1:1:2 H:dark:.25
Alien Aviary|birds,chirps|A:sin:.5:2 L1:sh:11 L2:sin:27 lfo1>a_semi=.7 lfo2>a_semi=.2 lfo1>v_level=.5 E:.02:1:1:.3 V1:rhythmic_delay:.35 H:hall:.4 note_random>l1_rate=.1 note_random>v_pan=.7
Magic Dust|sparkle,game|A:sin:.4:1 arp:up:18:4:.5 ar_ratchet=1 ch:major9:5:0:.5 B:pm:.2:3 Ep:.001:.4:.6 V1:granular_delay:.4 H:shimmer:.55
Power Down|falling,machine|A:sqr:.5 Bl:saw:.4:-1:0 M:0:-1:3:1:1 F:lp24:3500:.3 Fe:.001:3:0:.5:3 E:.001:2.5:0:.3 T:starved:.4 H:hall:.2
Vinyl Ghost|rewind,scratch|C:live:.7 G:60:50:.5:0:.3 c_g_env=3 A:wt.vocal:.3 L1:tri:2.2 lfo1>c_g_pitch=.8 lfo1>a_semi=.6 E:.01:1:1:.2 V1:bitcrusher:.3 F:bp:1400:.2 H:hall:.15
Giant Zipper|noise,zip|A:pul:.5 a_pw=.06 M:0:.8:.5:1:1 L1:sqr:36 mod_env>l1_rate=.2 lfo1>v_level=.4 C:digital:.3 F:hp:500:.4 E:.01:.8:0:.1 Fe:.5:.4:.2:.1:2 H:hall:.15
Ocean in a Shell|waves,calm|A:sin:0 C:pink:.8 L1:sin:.13 L2:smooth:.3 lfo1>f_cutoff=.25 lfo1>c_level=.5 lfo2>v_pan=.5 F:lp12:900:.2 E:1.5:1:1:3 V1:stereoizer:.7 H:hall:.25
Warp Core Breach|alarm,sci-fi|A:rsaw:.5 L1:saw:1.4 lfo1>a_semi=.5 C:metal:.3 V1:ring_modulator:.4:.45 V2:ping_pong:.35 E:.05:1:1:.6 F:lp24:3000:.4:.4 H:dark:.35 T:pentode:.4
Swamp Creature|frog,creature|A:pul:.5:-1 a_pw=.15 L1:pul:19 l1_uni=1 lfo1>v_level=-.8 F:form:600:.8 M:7:.8:.05:.3:.2 E:.02:.4:.3:.2 V1:tube:.4 H:hall:.3 note_random>l1_rate=.08
Crystal Shatter|glass,burst|A:sin:.2:2 B:ring:.8:3.7 C:glass:.9 G:20:110:.1:14:1 Ep:.001:.9:.8 L1:rnd:30 lfo1>c_g_pitch=.4 lfo1>v_pan=.8 F:hp:1500:.2 H:hall:.4 V1:granular_delay:.4
Ghost in the Elevator|motor,hum|A:tri:.4:-1 C:res:.4 R:5:.4:.5:.5 M:0:.1:3:2:1 L1:sin:.4 lfo1>c_level=.4 C:res:.4 E:1.5:1:1:2 F:lp24:900:.3 V1:vibrato:.4 H:dark:.45
Bug Zapper|insects,zap|A:sqr:.2:1 C:digital:.6 L1:sh:19 lfo1>c_level=.8 sample_hold>f_cutoff=.35 sh_rate=9 F:bp:2500:.6 E:.001:1:1:.1 V1:foldback:.4 H:hall:.2:.3
Tractor Beam|sweep,phasing|A:saw:.4 V1:phaser:.8:.35:1:.85:.5 L1:sin:.5 lfo1>a_fine=.4 L2:saw:2 lfo2>f_cutoff=.2 F:sv:900:.5 E:.4:1:1:1 H:shimmer:.35 T:warm:.3
Paper Shredder Waltz|grain,rhythm|A:sin:.1 C:machine:.8 G:25:55:.4:5:.5 L1:rsaw:1:9 lfo1>v_level=.5 L2:sh:1:12 lfo2>c_g_pos=.6 F:hp:400:.2 E:.001:1:1:.2 V1:hard_clip:.4 H:hall:.15
Alarm Clock 2099|beeps,wake|A:sqr:.4:1 L1:pul:1:15 l1_width=.5 l1_uni=1 lfo1>v_level=-.9 L2:sqr:1:9 lfo2>a_semi=.33 E:.001:1:1:.05 V1:digital_delay:.3 F:lp12:7000:.2 H:hall:.15
Collapsing Star|huge,downlifter|A:saw:.4 Bl:saw:.4:0:17 C:white:.3 M:0:-.8:9:1:1 F:lp24:12000:.4 Fe:.001:8:0:4:-5 E:.001:9:.1:4 V1:flanger:.5:.05 H:dark:.5:1:.9 L1:smooth:2 lfo1>v_pan=.5
)QEX"
