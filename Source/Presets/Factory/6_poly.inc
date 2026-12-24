R"QEX(
Sync Blade|lead,sync|=Sync Blade
Folded Organ|organ,bright|=Folded Organ
Divided Throne|split,bass|=Divided Throne
Stacked Court|layer,rich|=Stacked Court
One Finger Fanfare|chord,strum|=One Finger Fanfare
Royal Poly|analog,brass|A:saw:.5 Bl:pul:.4:0:6 F:ladder:800:.25 Fe:.02:.6:.4:.4:2.5 E:.005:.6:.8:.4 V1:chorus:.4 velocity>f_env=.1 H:hall:.15
Velvet Eighty-Four|chorus,pad|A:saw:.4 Bl:sqr:.3:-1:0 F:lp24:1500:.15 E:.25:1:.9:.9 V1:ensemble:.65 H:hall:.25 L1:tri:.35 lfo1>f_cutoff=.03
Glass Tines|electric piano,FM|A:sin:.7 B:lin:.22:14 M:1:.35:.001:.1:0 Ep:.001:2.5:.4 velocity>b_amount=.15 V1:stereo_mod:.3:.6:.6 H:hall:.15
Wurlitz Ghost|electric piano,dirty|A:tri:.7 a_harm=.15 B:pm:.12:2 Ep:.002:1.8:.25 V1:tube:.6:.55 V2:stereo_mod:.4:.55:.2:.7 velocity>fx1_p1=.2
Clavichord 3000|keys,funky|A:pul:.6 a_pw=.18 F:bp:1100:.3 Fe:.001:.12:.3:.1:1.5 Ep:.001:.9:.08 velocity>f_cutoff=.15 V1:phaser:.3
Cheap Holiday Organ|organ,retro|A:sqr:.4 Bl:tri:.4:1:0 E:.003:.1:1:.06 V1:vibrato:.6:.6:.3:0:.6 F:lp12:3500:.1 H:hall:.15:.3
House Piano Lies|stab,house|A:saw:.35 C:res:.5 R:1.5:.2:0:.2 Ep:.001:.9:.2 ch:minor7:4:0 F:lp12:5000:.1 V1:soft_clip:.3 H:hall:.2:.4
Silver Strings|strings,classic|A:saw:.4 Bl:saw:.35:1:-6 F:hp:200:.1 E:.35:1:.95:.9 V1:ensemble:.7:.5:.6:.6 V2:phaser:.25:.15 H:hall:.25
Soft Square Society|mellow,poly|A:sqr:.5 a_morph=.35 F:lp24:900:.1 Fk:.5 Fe:.01:.8:.4:.4:1 E:.01:.8:.7:.5 V1:chorus:.35 H:hall:.2
Digital Breakfast|FM,bright|A:sin:.6 B:pm:.4:1 b_feed=.25 Bl:sin:.3:1:0 E:.002:1:.5:.35 M:1:.3:.001:.4:0 V1:chorus:.4 H:hall:.2
Stadium Lights|supersaw,wide|A:saw:.4 Bl:saw:.4:0:14 C:add:.25 D:24:.7 g_mode=5 g_layers=2 a_fine=[-9,9] v_pan=[-.6,.6] F:lp24:6000:.1 E:.01:.5:.9:.5 V1:microshift:.5 H:hall:.3 T:warm:.3
Pluck of the Irish|pluck,strummed harp|A:tri:.4 C:res:.7 R:2.2:.2:0:.1 ch:sus2:5:75:.5 Ep:.001:2:.9 F:lp12:5500:.1 velocity>c_level=.2 V1:digital_delay:.3 H:hall:.3
Rubber Poly|squelch,short|A:saw:.6 F:lp24:350:.55 Fe:.001:.18:.1:.15:3.5 E:.001:.3:.4:.15 velocity>f_env=.2 V1:chorus:.25
Hollow Reed|clarinet,hollow|A:sqr:.4 a_harm=.1 C:pink:.05 F:lp24:1100:.2 Fk:.8 E:.05:.3:.85:.18 L1:sin:5 l1_delay=.5 l1_fade=.6 lfo1>a_fine=.04 lfo1>v_level=.06 H:hall:.25
Vox Mechanica|vocal,keys|A:wt.vocal:.6 M:3:.5:.03:.5:.3 E:.02:.6:.8:.3 F:lp12:4500:.1 V1:ensemble:.35 wheel>a_wtpos=.5 H:hall:.2
Prism Keys|wavetable,morph|A:wt.sweep:.55 M:3:.8:.001:.9:.1 Ep:.001:1.6:.5 F:lp12:7000:.1 key>a_wtpos=.2 V1:ping_pong:.25 H:hall:.2
Tape Reel Keys|lo-fi,mellotron|C:choir:.6 G:140:40:.3:0:.1 A:tri:.3 E:.04:1:.85:.3 V1:tape_delay:.15 V2:vibrato:.8:.5:.25:.7 F:bp:1300:.1 C:choir:.6
Octave Doubler|keys,bold|A:saw:.4 Bl:saw:.35:1:0 V1:octaver:.45:.6:.1 F:ladder:1600:.2 Fe:.001:.5:.4:.3:1 E:.002:.6:.7:.25 T:warm:.3 H:hall:.12
Wide Awake|bright,fifths|A:pul:.45 M:4:.8:.001:.7:0 Bl:sqr:.3:0:-9 b_semi=7 F:lp24:1500:.3 Fe:.001:.5:.2:.4:2 E:.002:.6:.6:.4 V1:microshift:.55 H:hall:.2
Toy Accordion|reeds,detuned|A:pul:.4 a_pw=.3 Bl:pul:.35:0:16 F:lp12:3000:.1 E:.04:.3:.95:.12 C:white:.03 V1:chorus:.2 H:hall:.18
Nylon Circuit|guitar,pluck|A:sin:0 C:res:.9 R:2.8:.45:0:0 Ep:.001:2:.3 F:lp12:3500:.05 velocity>c_r_damp=-.3 V1:chorus:.15 H:hall:.22
Chrome Vibes|vibraphone|A:sin:.7 B:pm:.08:4 Ep:.001:3:.7 L1:sin:5.5 lfo1>v_level=.3 V1:stereo_mod:.4 H:hall:.25
Mono Poly Mono|unison,glide|A:saw:.5 Bl:sqr:.4:-1:0 g_mode=2 g_unidetune=16 v_glidemode=1 v_glide=.09 F:ladder:1300:.35 Fe:.001:.4:.3:.3:2 E:.001:.4:.8:.2 H:tape:.18
Seven Bridges|power,quint|A:saw:.4 Bl:saw:.35:0:0 b_semi=7 F:lp24:1800:.2 Fe:.05:1:.5:.5:1 E:.03:1:.85:.6 V1:chorus:.4 H:hall:.25
Whispering Harpsichord|baroque,thin|A:pul:.4 a_pw=.1 Bl:pul:.35:1:2 Ep:.001:1.1:.1 F:hp:400:.1 C:res:.3 R:1:.1:0:.3 H:hall:.25
)QEX"
