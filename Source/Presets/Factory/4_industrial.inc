R"QEX(
Cable Growl|bass,FM|=Cable Growl
Howling Loop|feedback,wild|=Howling Loop
Press Hall|bass,distorted|A:sqr:.6:-1 F:ladder:320:.45:.7 Fe:.001:.25:.15:.2:2.5 E:.001:.4:.7:.15 V1:hard_clip:.7:.6 T:pentode:.7 g_mode=1 v_glidemode=2 v_glide=.06
Acid Spill|acid,resonant|A:saw:.7:-1 g_mode=1 v_glidemode=2 v_glide=.08 F:ladder:220:.85:.4 Fe:.001:.22:0:.2:4 E:.001:.4:.8:.1 Di:diode:.45:.8 velocity>f_env=.15 H:tape:.15
Hydraulic|FM,hit|A:sin:.8:-1 B:lin:.6:.71 M:1:.7:.001:.15:0 Ep:.001:.4:.2 C:metal:.4 F:lp24:3000:.3 V1:tube:.6:.8 H:hall:.2:.3:.3 T:starved:.6
Welding Arc|noise,harsh|A:rsaw:.3 C:digital:.6 F:hp:900:.5:.5 L1:rnd:18 lfo1>c_level=.5 lfo1>f_cutoff=.2 E:.001:1:.9:.2 V1:bitcrusher:.7:.3:.4:.5 Di:hard:.4:.6 H:hall:.15:.3
Slaughterhouse Sub|bass,sub|A:sin:.9:-1 Bl:sqr:.25:-1:0 F:lp24:600:.2:.8 E:.002:.3:.9:.15 V1:fuzz:.35:.7:.1:.3 g_mode=1 T:warm:.6 L1:sin:.2 lfo1>f_drive=.3
Razor Fence|lead,sync|A:saw:.7 B:sync:.7:1 b_ratio=2.7 M:1:.6:.01:.8:.2 g_mode=1 v_glidemode=1 v_glide=.05 F:lp24:5000:.2:.5 E:.002:.5:.9:.2 V1:foldback:.4 H:tape:.2 T:pentode:.4
Assembly Line|loop,metal|line:1:15:.3:36,0,0,36,0,0,48,0 line:2:15:.2:0,0,72,0,0,72,0,73 line:3:12:.4:0,60,0,60 A:sin:.5 B:lin:.5:1.7 C:metal:.4 Ep:.001:.12:.08 1.f_cutoff=500 1.f_type=8 2.c_level=.8 2.a_level=.1 3.b_ratio=5.3 Di:transistor:.5:.8 H:hall:.2:.3:.2
Corroded Bell|metal,dirty|A:sin:.5 B:ring:.8:1.37 C:res:.6 R:4:.1:0:1:.5 Ep:.001:3:1 V1:bitcrusher:.5:.4:.6 V2:tube:.5:.7 H:dark:.25
Diesel Choir|pad,distorted|A:wt.vocal:.5 Bl:sqr:.3:-1:9 E:.4:1:1:1 F:lp24:900:.3:.6 V1:fuzz:.35:.5:.1:0:.4 V2:ensemble:.5 T:pentode:.6 H:dark:.3
Rivet Gun|percussive,fast|A:sin:.4 M:0:.8:.001:.03:0 C:white:.6 Ep:.001:.08:.05 V1:stutter:.6:.7:.8:.2 F:bp:1400:.5:.6 H:hall:.15:.2 Di:hard:.5:.7
Toxic Reactor|bubbling,acid|A:saw:.5 F:sv:500:.8:.4 f_morph=.3 L1:sh:8:15 lfo1>f_cutoff=.25 L2:smooth:.2 lfo2>f_morph=.4 E:.01:1:1:.4 V1:exp._feedback:.35:.5:.3 Di:diode:.4:.7 H:dark:.2
Bone Saw|lead,harsh|A:pul:.6 a_pw=.08 B:cross:.35:1.5 E:.01:1:.9:.2 L1:smooth:9 lfo1>a_fine=.12 F:hp:300:.3:.6 V1:wavefolder:.5 g_mode=2 g_unidetune=22 H:hall:.2:.4
Concrete Lungs|breathing,noise|A:sqr:.3:-1 C:brown:.7 F:form:600:.6:.5 L1:sin:.25 lfo1>f_cutoff=.2 lfo1>c_level=.5 E:.3:1:1:1 V1:tube:.6:.6 T:starved:.6 H:dark:.35:.6
Chain Hoist|ratchet,machine|A:tri:.2 C:machine:.8 G:15:60:.7:-12:.2 L1:sh:10:18 lfo1>c_g_pos=.4 lfo1>v_level=.3 E:.005:1:1:.3 F:bp:900:.35:.6 V1:buffer_repeat:.5 Di:diode:.4:.6 H:hall:.2:.4
Overlord|lead,unison|A:saw:.6 Bl:saw:.5:-1:0 g_mode=2 g_unidetune=35 F:ladder:1800:.35:.7 Fe:.001:.5:.4:.3:1.5 E:.001:.5:.9:.25 T:pentode:.6 H:tape:.2 V1:soft_clip:.5:.7
Short Circuit|glitch,random|A:wt.digital:.6 L1:sh:13 sample_hold>a_wtpos=.8 lfo1>a_semi=.3 sh_rate=17 E:.001:.6:.7:.1 F:lp24:3500:.4 V1:glitch:.7:.7:.7 Di:experimental:.35:.6 H:hall:.15:.2
Black Oil|bass,slow filter|A:rsaw:.6:-1 Bl:sin:.5:-1:0 F:lp36:140:.5:.6 L1:sin:.5:6 lfo1>f_cutoff=.18 E:.005:1:1:.2 g_mode=1 v_glidemode=1 v_glide=.12 T:warm:.6 V1:octaver:.3
Turbine Failure|spin down,noise|A:rsaw:.5 C:metal:.3 M:0:-.9:4:1:1 E:.01:1:1:1 V1:ring_modulator:.4:.5:.3 V2:flanger:.5:.2:.8:.8 F:lp24:4000:.3:.5 H:dark:.25 T:pentode:.5
Nail Bomb|hit,distorted|A:sin:.6:-1 M:0:.9:.001:.2:0 C:digital:.7 Ep:.001:.6:.4 V1:foldback:.7:.8 V2:stutter:.8:.55:.9 F:lp24:5000:.2 Di:fold:.5:.7 H:hall:.45:.9:.4
Furnace Mouth|pad,burning|A:fold:.4 a_harm=.6 C:brown:.4 E:.8:1:1:1.5 L1:smooth:2 lfo1>a_harm=.4 lfo1>v_level=.2 F:lp24:1100:.4:.7 V1:tube:.5:.8 T:pentode:.7 H:dark:.3
Barbed Wire Lead|lead,cross-mod|A:sqr:.5 B:cross:.5:3 g_mode=1 v_glidemode=2 v_glide=.04 F:bp:1500:.4:.5 Fe:.001:.3:.4:.2:1.5 E:.001:.4:.9:.15 V1:hard_clip:.5:.5 V2:digital_delay:.25 L1:sin:6 l1_delay=.4 lfo1>a_fine=.1
Loading Dock 9|dub,metal|A:sqr:.5 ch:minor:3:0 Ep:.001:.25:.2 F:bp:900:.5:.4 Fe:.001:.15:0:.1:2 H:tape:.5:.7:.75:.4:.6:.3 H:dark:.25 V1:bitcrusher:.3 T:starved:.4
Pneumatic Hymn|organ,crushed|A:wt.organ:.6 a_wtpos=1 C:white:.08 E:.01:1:1:.2 V1:bitcrusher:.6:.35:.7 V2:stereo_mod:.4:.7 F:lp24:3000:.2:.5 T:pentode:.6 H:hall:.25
Piston|bass,gated|A:saw:.6:-1 L1:pul:1:15 l1_width=.5 l1_uni=1 l1_retrig=1 lfo1>v_level=-.8 F:ladder:450:.4:.6 E:.001:1:1:.05 V1:tube:.5:.7 Di:transistor:.4:.8
Scrapyard Gamelan|metal,hits|A:sin:.2 B:ring:.5:2.3 C:res:.9 R:1.2:.1:0:1:.9 Ep:.001:1.2:.6 note_random>c_r_inharm=.5 V1:soft_clip:.5:.8 V2:multitap:.25 H:hall:.25:.4
Martial Law|siren,command|A:sqr:.5 L1:tri:.35 lfo1>a_semi=.35 C:pink:.12 F:bp:1300:.45:.6 E:.1:1:1:.8 V1:fuzz:.5:.6 V2:analog_delay:.35 g_mode=1 H:dark:.3:.8
Gutter Bass|bass,formant|A:saw:.6:-1 B:pm:.25:.5 F:form:400:.7:.6 L1:tri:1:12 lfo1>f_morph=.7 E:.002:.5:.9:.1 g_mode=1 v_glidemode=1 v_glide=.07 T:pentode:.6 V1:soft_clip:.6
System Shock|bass,digital|A:wt.digital:.7:-1 M:3:.8:.001:.25:.1 F:lp24:2500:.3:.5 E:.001:.4:.6:.1 V1:bitcrusher:.5:.5:.5 g_mode=1 Di:hard:.4:.7 velocity>a_wtpos=.3
)QEX"
