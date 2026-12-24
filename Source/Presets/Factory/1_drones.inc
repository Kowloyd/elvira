R"QEX(
Queen's Drone|dark,evolving|=Queen's Drone
Tidal Engine|slow,wavetable|=Tidal Engine
Three Kings|playable,plucked|=Three Kings
Royal Council|eight voices,chord|=Royal Council
Basement Turbine|dark,machine|drall:fifths:28 A:saw:.4 B:lin:.3:.5 C:fb:.4 X:.6:.2 F:ladder:300:.5:.4 L1:smooth:.11 lfo1>f_cutoff=.14 lfo1>c_f_amount=.3 dr_drift=.3 T:pentode:.5 H:dark:.3
Monastery Pipe|organ,calm|drall:octaves:36 A:wt.organ:.6 a_wtpos=[.2,.8,.4,1,.6,.1,.9,.3] F:lp24:1800:.1 V1:ensemble:.4 dr_pan=[0,-.4,.4,-.8,.8,-.2,.2,0] H:hall:.45:.9:.7 dr_evolve=0
Iron Horizon|metallic,wide|drall:sus:33 A:sin:0 C:res:.8 R:14:.15:.7:.9:.4 F:lp12:5000:.1 dr_pan=[-.9,.9,-.5,.5,-.2,.2,-.7,.7] L1:smooth:.07 lfo1>c_r_inharm=.3 lfo1>c_level=.3 H:shimmer:.25
Static Prayer|noise,vocal|drall:minor:40 A:wt.vocal:.5 C:pink:.25 F:form:900:.6 L1:smooth:.09 L2:sin:.05 lfo1>a_wtpos=.5 lfo2>f_morph=.5 V1:chorus:.4 H:dark:.45:.95:.8
Sub Glacier|sub,cold|drall:fifths:24 A:sin:.7 Bl:sin:.35:0:3 C:brown:.3 F:lp36:220:.3 L1:smooth:.05 lfo1>f_cutoff=.12 lfo1>c_level=.4 dr_in=4 H:dark:.35:1:.85:.9
Tanpura Machine|strings,meditative|dr:36,43,48,55 A:sin:0 C:res:.8 R:9:.2:.55:.25:.1 L1:saw:.23 1.l1_phase=0 2.l1_phase=.25 3.l1_phase=.5 4.l1_phase=.75 lfo1>c_r_excite=-.5 lfo1>c_level=-.4 V1:chorus:.25 H:hall:.3 dr_drift=.02
Hornet Parliament|aggressive,cluster|drall:dissonant:45 A:pul:.45 a_pw=[.1,.2,.3,.15,.4,.25,.12,.33] F:bp:900:.5:.4 L1:smooth:.6 L2:sin:5.3 lfo1>a_fine=.2 lfo2>v_level=.2 dr_drift=.5 dr_rate=.4 H:dark:.3
Slow Magnet|phasing,warm|dr:33,45,52,57,64 A:saw:.4 Bl:saw:.4:0:5 F:lp24:900:.25 V1:phaser:.7:.15:.9:.7:.4 dr_level=[.9,.7,.6,.5,.35] H:hall:.35 T:warm:.35
Radio Vatican|vocal,noise|dr:38,50,57 A:wt.vocal:.6 C:choir:.5 G:220:18:.4:0:.6 F:bp:1100:.35 V1:bitcrusher:.35:.55:.6 L1:rnd:.5 lfo1>c_g_pos=.5 lfo1>a_wtpos=.4 H:dark:.4
Copper Wire Hum|electric,60 Hz|1-4.dr_on=1 1-4.dr_byhz=1 dr_freq=[60,120,180,240,300,360,420,480] dr_drift=.02 A:pul:.4 a_pw=.2 F:lp24:1500:.2:.5 C:digital:.08 L1:smooth:3 lfo1>v_level=.15 Di:diode:.35:.6 H:hall:.15:.3:.3
Whale Bones|deep,moving|dr:29,41,48 dr_move=.5 dr_moverate=.12 v_glide=3 A:harm:.5 a_harm=.4 C:res:.4 R:12:.5:.5:.3 F:lp12:1300:.3 L1:sin:.13 lfo1>a_harm=.4 H:shimmer:.4:.9:.8:.3
Black Kettle|feedback,dark|dr:31,38 A:tri:.4 C:fb:.7 X:.75:.3 F:ladder:600:.6 fb3_filter=.6 fb_time=9 fb_cutoff=2500 L1:smooth:.2 lfo1>c_f_amount=.35 lfo1>f_cutoff=.15 V1:tape_delay:.4 H:dark:.35
Frozen Choir Loft|vocal,granular|drall:major:41 A:sin:.1 C:choir:.8 G:380:26:.3:0:.35 c_g_pos=[.1,.25,.4,.55,.7,.85,.2,.5] F:lp12:4500:.1 H:hall:.5:.9:.8 dr_drift=.08
Generator Room B|industrial,rhythmic|dr:26,38,45 A:sqr:.5 L1:pul:.9:8 l1_uni=1 L2:pul:1:11 l2_uni=1 1.lfo1>v_level=-.5 lfo1.1>f_cutoff.1=.2 lfo2.2>v_level.2=-.6 lfo1.3>f_reso.3=.4 F:lp24:500:.5:.6 C:machine:.4 Di:transistor:.4:.7 H:hall:.2:.4
Aurora Relay|bright,shimmer|drall:sus:45 A:add:.35 a_harm=.3 C:spec:.5 S:.7:.8:.3:0 L1:smooth:.12 lfo1>c_s_peak=.6 lfo1>c_s_tilt=.3 H:shimmer:.55:.9:.85:.8:.75 dr_in=3
Two Rooms Apart|stereo,slow beat|dr:36,36,43,43 dr_pan=[-1,1,-.7,.7] dr_fine=[-6,6,-4,5] A:tri:.6 a_harm=.2 F:lp24:1200:.2 V1:stereo_spread:.6 H:dark:.3 dr_drift=0
Rust in the Rain|granular,texture|dr:34,46 A:wt.metal:.3 C:machine:.6 G:60:70:.5:0:.9 F:bp:1600:.3 L1:rnd:2 lfo1>c_g_pos=.7 L2:smooth:.1 lfo2>f_cutoff=.2 V1:resonator:.35:.3:.8:.6 H:hall:.4
Transformer Station|FM,electric|drall:unison:33 A:sin:.7 B:lin:.35:2 b_ratio=[.5,1,2,3,1.5,5,7,.25] L1:smooth:.15 lfo1>b_amount=.35 F:lp12:3500:.1 dr_pan=[-.6,.6,-.3,.3,-.9,.9,0,0] dr_fine=[0,3,-3,5,-5,8,-8,2] T:starved:.4 H:dark:.25
Obsidian Lake|dark,calm|drall:minor:29 A:tri:.5 a_morph=.3 F:lp36:480:.15 L1:sin:.04 L2:sin:.07 lfo1>f_cutoff=.12 lfo2>v_pan=.5 H:dark:.6:1:.95:.8:.3 dr_evolve=.05
Harmonic Ladder|just,overtone|drall:harmonics:36 A:sin:.7 L1:smooth:.35 lfo1>v_level=.6 1.l1_rate=.11 2.l1_rate=.17 3.l1_rate=.23 4.l1_rate=.29 5.l1_rate=.31 6.l1_rate=.37 7.l1_rate=.41 8.l1_rate=.43 H:hall:.35 dr_drift=0
Dust on the Reactor|noise,sub|dr:24,36 A:sin:.6 C:metal:.35 F:sv:700:.5 f_morph=.4 L1:smooth:.3 lfo1>f_cutoff=.25 L2:sh:6 lfo2>c_level=.2 V1:bitcrusher:.3 H:dark:.4 MF:hp:30:.1
Hurdy Spirit|folk,rosin|dr:38,45,50 A:rsaw:.35 C:res:.6 R:3:.3:.9:.15:0 F:form:1500:.4 L1:tri:5.1 lfo1>c_r_excite=.25 lfo1>v_level=.15 V1:microshift:.5 H:hall:.25 dr_drift=.12
Molten Organ|distorted,organ|dr:31,43,50,55 A:wt.organ:.6 a_wtpos=.7 F:ladder:1400:.3:.5 V1:tube:.7:.7 L1:sin:6.4 lfo1>v_level=.12 H:hall:.35:.8 T:pentode:.55
Night Shift|machine,pulse|dr:33,40,45 A:saw:.4 F:lp24:350:.6 L1:rsaw:1:12 L2:sin:.06 lfo1>f_cutoff=.2 lfo2>f_cutoff=.12 V1:analog_delay:.35 H:dark:.25 T:warm:.4
Bowed Bridge|metal,large|dr:28,35,47 A:sin:0 C:res:1 R:22:.1:.9:1:.25 F:lp12:2600:.2 L1:smooth:.22 lfo1>c_r_excite=.5 lfo1>c_r_damp=.3 V1:shift:.2:.51 H:dark:.5:1:.9
Ghost Frequency|theremin,eerie|dr:57,64 dr_move=.6 dr_moverate=.25 v_glide=1.6 A:sin:.7 B:pm:.15:2 L1:sin:5.2 lfo1>a_fine=.12 F:lp12:4000:.1 V1:tape_delay:.45:.7:.6 H:shimmer:.35
Cable Forest|cross-mod,alive|drall:fifths:36 A:sin:.5 F:lp24:2500:.2 osc_a.1>a_phase.2=.25 osc_a.2>a_phase.3=.25 osc_a.3>a_phase.4=.2 osc_a.4>a_phase.1=.2 osc_a.5>a_phase.6=.3 osc_a.6>a_phase.5=.2 L1:smooth:.1 lfo1>v_level=.4 H:hall:.3
Desert Transmission|wide,phasey|dr:40,47,52 A:harm:.45 a_harm=.6 V1:flanger:.6:.1:.9:.7:.6 F:hp:180:.2 C:pink:.12 H:mtap:.35:.8:.5:.7 L1:smooth:.16 lfo1>a_harm=.4
Engine of Mercy|warm,major|drall:major:36 A:saw:.35 Bl:tri:.4:-1:0 F:lp24:700:.2 L1:sin:.08 lfo1>f_cutoff=.15 V1:ensemble:.55 H:hall:.4:.8:.7 dr_pan=[0,-.5,.5,-.8,.8,0,-.3,.3]
Cryo Vent|cold,air|dr:50,57 A:sin:.2 C:white:.45 F:comb:220:.85 f_key=1 L1:smooth:.13 lfo1>f_morph=.4 lfo1>c_level=.2 H:shimmer:.45:.8:.7:.6 MF:hp:120:.1
Oscillating Saints|vocal,tremolo|drall:minor:45 A:wt.vocal:.55 a_wtpos=[0,.2,.4,.6,.8,1,.3,.7] L1:sin:.5 lfo1>v_level=.5 l1_phase=[0,.125,.25,.375,.5,.625,.75,.875] F:lp12:3800:.1 H:hall:.45
Pressure Hull|sub,creak|dr:26,33 A:tri:.6 C:res:.5 R:6:.4:.35:.8:.7 L1:sh:.7 lfo1>c_r_inharm=.6 sample_hold>c_r_excite=.4 F:lp24:800:.3 H:dark:.45:1:.8 T:starved:.3
Long Wave 153|radio,detuned|dr:45,45,52 dr_fine=[-9,8,0] A:sqr:.4 a_morph=.4 F:bp:700:.4 V1:frequency_shifter:.35:.52 C:pink:.15 L1:smooth:.2 lfo1>f_cutoff=.18 H:tape:.4 H:dark:.25
Spinning Prayer Wheel|rotary,bells|dr:43,50,55,62 A:wt.organ:.3 a_wtpos=.4 C:res:.5 R:5:.2:.4:.7 V1:stereo_mod:.8:.6:.9:.4 L1:tri:.4 lfo1>c_r_excite=.4 H:hall:.4
Ash Meridian|evolving,all night|drall:quartal:31 dr_evolve=.2 dr_move=.2 dr_moverate=.07 v_glide=4 A:fold:.35 a_harm=.35 C:spec:.35 S:.4:.9:.4:.2 F:ladder:1100:.3 L1:smooth:.05 L2:smooth:.08 lfo1>a_harm=.4 lfo2>c_s_peak=.5 glfo1>f_cutoff=.1 H:dark:.45 H:sdel:.2
Velvet Abyss|soft,choir|drall:octaves:31 A:wt.vocal:.3 Bl:sin:.4:-1:2 C:spec:.35 S:.35:.9:.2:0 F:lp24:650:.2 L1:sin:.06 lfo1>a_wtpos=.5 L2:smooth:.11 lfo2>c_level=.4 V1:chorus:.4 H:shimmer:.35:.95:.9:.3:.4
)QEX"
