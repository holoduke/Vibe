# The scenes of the one take, in order, and the flights between them (tools/video/one_take.py).
# A scene: name; `at`: where the player stands; `held` 0: he is not at the camera (he drives, walks, falls); `more`: what its run is told; `cut`: the first
# and the last picture (+ 1) of its run; `hour`: one, or [(picture, hour), ..]. Its camera: `move` (moves_cut.py), made from where the car went in a first
# run if `drive`; or what the game's own camera did in a first run that was told `cam`. (`one_take.py scout` lists the first runs.)
# `waves`: its first run has the clock of the film too (scout again when what is before it gets longer or shorter). `engine`: what drive_sound.py is told of its car (one_take_sound.py), loud: dB. `nudge`: (picture, pictures to and from it, metres) - that much farther forward there, past what hangs before the lens. `far`: how far off what it looks at is - a flight goes out from there; far_in, far_out: at its beginning, at its end. `own`: the first pictures of
# its run are the game's own camera's; `then_own`: the path leads in and the game's own camera has it from the cut on.
# `ramp`: time that runs faster for a while: [(picture of its run, how many of them go into one of the film's), ..].
# A flight: `s` seconds; `w`: how far out at most (metres); `down`: degrees, how it looks at the land; `yaw`: which way (degrees, else where it goes);
# spin_out, spin_in: whole turns; `hours`: how many the sun goes on (else to the next scene's; less than 0: back, so that no night comes between); tail, lead:
# pictures of it in the scenes' own runs; skip: from this height to that one in no time (a roof it goes through: a black picture otherwise).
# `whip`: no flight but the head thrown round, that many degrees to the right, and where it comes to rest it is elsewhere (the crashes: crash_cut.py).
# In `more`: {clock:<picture of the run>} is the film's clock then.
# (No picture may go dark for a moment and light up again: the owner sees every one. `film.py dips` looks for them.)
EVERY = 'VIBE_TEST_HIDE=1;cfg:hdr_output=0;cfg:render_scale=1;cfg:terrain_raymarch_scale=1;cfg:upscaler_auto=0;cfg:dlss_fg=0;cfg:cloud_coverage=0.3;cfg:weather_enabled=0;cfg:motion_blur=0.5;cfg:motion_blur_camera=1;cfg:day_length_minutes=1440'
DRIVE = 'VIBE_NO_CAR_DAMAGE=1;VIBE_TEST_JEEP=0.9,9;VIBE_NO_NPC=1;VIBE_TEST_JEEP_VIEW=0;'
ROUTE = [l.split() for l in open('tools/video/tunnel.route')][0]
# (Neo City's day: slowly while the sun goes and comes, the night as long as one is in its streets)
NEO_FIRST, NEO_LONG = 900, 24.0      # (the city's flight: the picture of its run it begins on, and how many seconds it is: moves_cut.py has the same)
_u = np.linspace(0, 1, 251); _s = _u * NEO_LONG; _e = lambda x: np.clip(x, 0, 1) ** 2 * (3 - 2 * np.clip(x, 0, 1))
NEO_HOUR = list(zip(_u, np.where(_s < 12, sun(17.9, 24.0, _e((_s - .3) / 5.6)), sun(24.0, 32.8, _e((_s - NEO_LONG + 6.6) / 6.5)))))
HILL = [l.split() for l in open('tools/video/hill.route')][0]
exec(open('tools/video/crash_cut.py', encoding='utf8').read())      # crash()
# (the race car's flames: he lifts, the gears go down one after the other, and off he goes)
TUN = (1070, 1399, 1646, 2996)      # (the pictures `plan` names: he is in, he lifts, he is slowest, he is out)
TUN_FLAMES = [(TUN[1] + a, b) for a, b in [(6, .95), (14, .5), (25, .8), (37, .4), (51, .9), (70, .6), (88, 1), (101, .45), (123, .85), (145, .5), (167, 1), (190, .7), (208, .95), (226, .5), (244, 1)]] + [(TUN[2] + 61, .6), (TUN[2] + 137, .7), (TUN[3] - 63, .8), (TUN[3] - 49, .5)]
RACE_FLAMES = [(2522, .7), (2531, .35), (2546, .55), (2565, .4), (2582, .72), (2601, .35), (2640, .5), (2668, .62)]      # (and in the race: he brakes for the first corner, the camera behind his pipes)
SCENES = [
 dict(name='space', cut=(600, 1180), hour=14.6, own=1, far=420, at=(1700, 60, 4080, 0, 0),
      more='VIBE_SHOT_CAM=glide,600,11,9000000,125,1700,92,4040,200,14,89.5;VIBE_TEST_WEATHER_SEQ=3:clear;cfg:cloud_res=0.5'),
 dict(name='apartment', move='apartment', cut=(700, 1045), hour=15.0, far_in=24, far_out=44),
 dict(name='sports', move='sports', drive=1, cut=(1400, 1850), hour=15.2, at=(1636, 68, 4053, 3.0, 0), more='VIBE_FILM_BALL=1'),
 dict(name='ship', move='ship', waves=1, cut=(900, 1290), hour=15.6, far_in=200, far_out=120, at=(2760, 30, 4640, 0, 0)),      # (at sea in the film's 29th second: CLOCK)
 dict(name='boat', drive=1, waves=1, cut=(1000, 1450), hour=9.3, held=0, far=9, at=(1866, 1.6, -1236, 0, 0), more='VIBE_TEST_BOAT=858,1,1,0,9;VIBE_TEST_BOAT_AT=1860,-1230,0;BODY=1',
      cam='VIBE_FILM_CAM=980:8.2:pe0.25:16,7,-20,0,1.2,3,62/11,2.4,-8,0,1.0,1,62/7.2,1.1,2.5,0,1.1,1.5,62/5.2,1.0,8.5,0,1.2,0,60/3.2,1.5,11,0,1.3,-2,60/7.5,2.6,5,0,1.2,0,62/14,7,-6,0,1.2,5,64'),
 dict(name='cliffsRaven', move='cliffsRaven', cut=(720, 1230), hour=9.3, far_out=80),
 dict(name='balloonRound', drive=1, waves=1, cut=(970, 1330), hour=16.8, held=0, far=20, at=(60, 75, 140, 0, 0), more='VIBE_TEST_BALLOON=1,0.01,0',
      cam='VIBE_FILM_CAM=890:8.2:pe0.3:-62.0,0,22.6,0,13.5,0,60/-23.7,5,50.8,0,13.5,0,60/15.7,9.5,43.2,0,13,0,60/32.6,11.5,15.2,0,11.5,0,60/24.4,10,-8.9,0,9,0,60/6.8,7,-14.5,0,5.5,0,60/-3.2,4.4,-8.9,0,3.2,0,60/-5.5,2.7,-4.6,0,2.1,0,60/-6.3,2.2,-2.0,0,1.9,0,60'),
 dict(name='hike', drive=1, waves=1, cut=(830, 1180), hour=17.5, held=0, far=6, at=(-2682.0, 200, 1666.8, 3.14, 0),
      more='VIBE_TEST_TPS=1;VIBE_TEST_WEAPON=3;cfg:player_mh=1;VIBE_FILM_WALK=260:walk:-2682.0,1666.8/-2686.0,1673.7/-2689.9,1680.6/-2693.7,1687.6/-2690.3,1694.6/-2691.4,1702.4/-2693.8,1710.1/-2691.2,1717.2/-2696.2,1722.7/-2703.1,1726.7/-2710.3,1730.1/-2711.1,1736.4/-2716.1,1741.9/-2723.1,1745.7',
      cam='VIBE_FILM_CAM=770:7.2:pe0.25:4.5,1.3,-11,0,2.9,3,62/2.8,1.0,-5.0,0,2.0,2,62/2.6,1.1,1.0,0,1.35,0.4,58/1.6,1.4,3.6,0,1.25,0,58/-2.4,.9,3.6,0,1.5,0,62/-4.6,1.2,3.4,0,2.2,0,66'),
 dict(name='crater', move='crater', cut=(880, 1170), hour=18.45, far_in=60, far_out=60, at=(-3080, 850, 2690, 0, 0)),
 dict(name='nightRoad', move='nightRoad', drive=1, engine='muscle', loud=-2, cut=(760, 1060), hour=19.0, held=0, at=(1556, 70, -330, 0, 0), more='VIBE_TEST_CAR=17;VIBE_TEST_CAR_PAINT=17:.03,.17,.60;VIBE_TEST_JEEP_AT=road,11000;' + DRIVE),
 dict(name='barEve', move='barEve', cut=(760, 1140), hour=19.4, far_in=24, far_out=16, at=(2040, 26, 2690, 0, 0), more='VIBE_TEST_BEACH=21.6,1;VIBE_TEST_BEACH_FULL=1'),
 dict(name='bowling', move='bowling', cut=(1120, 1420), hour=[(0, 19.6), (.2, 19.6), (.9, 31), (1, 31)], far_in=10, far_out=6, at=(485, 58, 1651, 0, 0), more='VIBE_TEST_PARTY_LOOK=1;VIBE_TEST_PARTY_HOUR=22.6;VIBE_TEST_PARTY_ROLL=3,{clock:1011}'),
 dict(name='boarding', move='boarding', cut=(860, 1130), hour=10.2, far_out=14, at=(1330, 67, -500, 0, 0), more='VIBE_TEST_REGIONAL=174'),
 dict(name='tunThrough', under=1, move='tunThrough', drive=1, engine=f'comet27 tunnel={TUN[0]},{TUN[3]} bang=' + ':'.join(f'{a},{b}' for a, b in TUN_FLAMES), cut=None, till=3400, hour=[(0, 10.9), (.3, 10.9), (.7, 15.2), (1, 15.2)], held=0, far_out=260, ramp=[(TUN[2] + 91, 1), (TUN[2] + 211, 9), (TUN[3] - 175, 9), (TUN[3] - 65, 1)],
      at=(float(ROUTE[0]), float(ROUTE[1]) + 1.6, float(ROUTE[2]), 0, 0),
      more=f'VIBE_TEST_CAR=46;VIBE_TEST_JEEP_AT={ROUTE[0]},{ROUTE[2]};VIBE_TEST_DRIVE_GO=600;VIBE_TEST_DRIVE=file:20:tools/video/tunnel.route;VIBE_FILM_FLAMES=' + '|'.join(f'{a},{b}' for a, b in TUN_FLAMES) + ';cfg:exposure_speed_up=3;' + DRIVE),
 dict(name='neoHill', under=1, move='neoHill', drive=1, engine='comet27', loud=-6, cut=None, till=2300, hour=[(0, 17.1), (1, 17.5)], held=0, far_in=60, far_out=1250, at=(float(HILL[0]), float(HILL[1]) + 1.6, float(HILL[2]), 0, 0),      # the race car again, up the hill before the city: over its top there it all is
      more=f'VIBE_TEST_CAR=46;VIBE_TEST_JEEP_AT={HILL[0]},{HILL[2]};VIBE_TEST_DRIVE_GO=600;VIBE_TEST_DRIVE=file:20:tools/video/hill.route;' + DRIVE),
 dict(name='neoCity', under=1, move='neoCity', cut=(NEO_FIRST, NEO_FIRST + 1 + int(60 * NEO_LONG)), hour=NEO_HOUR, far_in=800, far_out=800, at=(-22666, 51.4, -1900, 0, 0)),      # the city of towers through a day and a night (held: what is small there - the shops' goods, stools, lamps, people - comes with him)
 dict(name='coastOne', move='coastOne', drive=1, engine='sportscar', loud=-1, cut=(760, 1150), hour=15.2, held=0, at=(1556, 70, -330, 0, 0), more='VIBE_TEST_CAR=1;VIBE_TEST_JEEP_AT=road,11000;' + DRIVE),
 dict(name='crash', cut=(600, 800), hour=16.0, held=0, nudge=(630, 21, 2.2), far=11, at=(1490, 60, 2024, 0, 0),
      more='VIBE_TEST_CAR=8;VIBE_TEST_CAR_PAINT=8:.62,.66,.68;VIBE_TEST_JEEP=0,0;VIBE_TEST_JEEP_AT=1492,2025,1.5708;VIBE_NPC_FAST=5;VIBE_NPC_FAST_UNTIL=245;VIBE_TEST_CAR_ROW=1466,2027,0.5,4.5;VIBE_TEST_CAR_PICK=3,2;VIBE_TEST_CRASH=600,2,160;VIBE_TEST_JEEP_VIEW=0;cfg:fov_deg=62',
      cam='VIBE_TEST_JEEP_DRONE=w598:2.5,-0.16,11.5,0.9|690:2.8,-0.14,9.5,0.9|890:3.5,-0.2,13,1.1'),
 *CRASHES,
 dict(name='dirtRace', move='dirtRace', drive=1, engine='banger', cut=None, till=2600, hour=16.2, held=0, far_out=30, at=(1355, 78, 2350, 0, 0), more='VIBE_TEST_RACE=run;VIBE_TEST_JEEP_VIEW=0'),
 dict(name='riverRace', under=1, move='riverRace', drive=1, engine='apex8 bang=' + ':'.join(f'{a},{b}' for a, b in RACE_FLAMES), loud=1, cut=None, till=4400, hour=16.4, held=0, far_out=40, at=(634, 61, -3576, -1.42, -0.07), more='VIBE_NO_CAR_DAMAGE=1;VIBE_FILM_FLAMES=' + '|'.join(f'{a},{b}' for a, b in RACE_FLAMES) + ';VIBE_TEST_RACE=northbank-apex;VIBE_TEST_RACE_COUNT=20;VIBE_TEST_JEEP_VIEW=0'),
 dict(name='jetLake', move='jetLake', drive=1, till=1300, cut=(840, 1240), hour=17.4, held=0, far_out=30, at=(1400, 44, 940, 0.738, 0.22), more='VIBE_TEST_PILOT=100,3;VIBE_TEST_PILOT_CAM=3;VIBE_TEST_PILOT_PATH=140,0.34|315|-2900,7100,330|-2830,5020,313|-1200,4760,312|1400,4300,340|3000,3000,340'),
 dict(name='rocket', move='rocket', cut=(700, 1100), hour=18.9, far_out=70, at=(1440, 37.7, 905, 0, 0), more='VIBE_TEST_ROCKET=1', cam='VIBE_TEST_ROCKET_CAM=1', eye='rocketRide'),
 dict(name='chute', drive=1, waves=1, cut=(200, 440), hour=14.2, held=0, far=14, at=(1550, 76, 730, 1.14, -0.05), more='VIBE_TEST_ROCKET_UP=9.35;VIBE_TEST_DROP=210;VIBE_TEST_TPS=1;BODY=1;VIBE_TEST_PLAY=218:A|319:-'),
 dict(name='mega', under=1, cut=(590, 765), hour=14.4, then_own=1, far_in=40, at=(2700, 1, 4800, 0, 0), more='VIBE_TEST_MEGALODON=3,592,46,9,0.94;VIBE_TEST_SHARK_PREY=1;VIBE_TEST_SHARK_EATS=1',
      cam='=VIBE_FILM_CAM=0:1:w:2700,-0.6,4800,2694,-3.0,4792,78|608:1.7:we0.6s3:2700,-0.6,4800,2694,-3.0,4792,78/2700,-0.6,4800,2702.9,-3.0,4790.4,78|742:5:ws5:2700,-0.6,4800,2702.9,-3.0,4790.4,78/2700,-0.7,4800.4,2702.9,-3.0,4790.4,78'),
]
FLIGHTS = {
 # (now low, now high: the owner. What each looks at on its way: `look`)
 ('space', 'apartment'): dict(s=2.0, down=-10, look=-8),
 ('apartment', 'sports'): dict(s=2.0, w=150, down=-24, yaw=205, look=[(.4, -12), (.62, -14)]),
 ('sports', 'ship'): dict(s=2.3, out=120, down=-38, tip_out=.2, look=[(.35, -3), (.62, -9)], side=-110, side_at=.55),               # (past the tower)
 ('ship', 'boat'): dict(s=4.0, tail=60, lead=90, w=700, down=-7, hours=-6.3, sway=.06, look=[(.3, 1), (.55, -2), (.75, -4)], more='VIBE_TEST_BOAT=368,1,1,0,9;VIBE_TEST_BOAT_AT=1860,-1230,0'),       # low over the sea to the cliffs, the sun going back
 ('boat', 'cliffsRaven'): dict(s=2.0, tail=60, down=-6, w=140, look=[(.4, 0), (.7, -2)]),      # up from the water to the rock
 ('cliffsRaven', 'balloonRound'): dict(s=3.4, lead=64, down=-20, sway=-.10, look=[(.26, 9), (.52, -11), (.7, -12)]),       # up into the clouds, and down
 ('balloonRound', 'hike'): dict(s=3.0, tail=76, down=-9, w=620, sway=.10, look=[(.35, -2), (.65, -1)]),       # low over the woods to the mountain
 ('hike', 'crater'): dict(s=2.0, tail=52, w=300, down=-12, look=[(.45, 5), (.7, -2)]),                       # up its flank
 ('crater', 'nightRoad'): dict(s=3.2, down=-9, w=1500, lead=54, sway=.10, look=[(.3, -3), (.65, -7)], more='VIBE_NO_NPC=1'),
 ('nightRoad', 'barEve'): dict(s=2.6, down=-8, w=420, tail=48, sway=-.12, look=[(.4, -2), (.65, -6)]),        # along the coast
 ('barEve', 'bowling'): dict(s=2.4, more='VIBE_TEST_PARTY_HOUR=22.6', down=-16, w=420, sway=.12, look=[(.35, -3), (.62, -10)]),
 ('bowling', 'boarding'): dict(s=4.0, tail=66, down=-7, w=560, sway=.09, look=[(.35, 2), (.6, -5)], skip=(61.9, 64.2), more='VIBE_TEST_REGIONAL=183;VIBE_TEST_PARTY_HOUR=22.6'),   # (the night went over inside: out through the roof into the morning)
 ('boarding', 'tunThrough'): dict(s=4.8, down=-11, w=4600, lead=64, side=900, side_at=.5, look=[(.24, 12), (.5, -3), (.76, -8)], more='VIBE_TEST_REGIONAL=192'),            # up through the clouds, and down through them again
 ('tunThrough', 'neoHill'): dict(s=3.2, down=-9, w=1500, tail=70, lead=64, sway=.06, look=[(.3, -2), (.65, -6)]),       # up from the mountain road, over the last hills to the one before the city
 ('neoHill', 'neoCity'): dict(s=2.0, down=-9, yaw=-146, tail=54, lead=50, w=1300, look=[(.35, -4), (.65, -7)]),        # and on into it
 ('neoCity', 'coastOne'): dict(s=5.0, down=-13, w=4200, tail=70, lead=48, sway=-.07, look=[(.35, -3), (.65, -8)]),        # and home again
 ('coastOne', 'crash'): dict(s=2.2, down=-10, w=260, tail=44, sway=.12, look=[(.4, -4), (.65, -6)]),           # low along the road
 **{(a, b): dict(s=.5, whip=d) for (a, b), d in zip(zip(['crash'] + [c['name'] for c in CRASHES], [c['name'] for c in CRASHES]), [125, -125, 125, -125, 125, -125, 125])},      # the head thrown round, from each crash into the next
 (CRASHES[-1]['name'], 'dirtRace'): dict(s=2.4, down=-26, out=130, tail=34, look=[(.35, -6), (.62, -12)]),
 ('dirtRace', 'riverRace'): dict(s=3.7, down=-15, tail=60, sway=.08, look=[(.27, 8), (.55, -7), (.72, -8)]),
 ('riverRace', 'jetLake'): dict(s=3.4, tail=60, lead=56, down=-10, w=1500, sway=-.10, look=[(.4, 2), (.65, 0)]),     # to the mountain, and up to its lake
 ('jetLake', 'rocket'): dict(s=3.0, tail=64, down=-14, w=1300, sway=.09, look=[(.35, -2), (.62, -7)]),
 ('rocket', 'chute'): dict(s=4.4, tail=100, down=-15, out=1100, hours=-4.7, look=[(.42, 8), (.68, -6)], more='VIBE_TEST_ROCKET_UP=8.9'),          # up with it, from the evening back into the day, down with him
 ('chute', 'mega'): dict(s=2.4, tail=75, down=-20, sway=.08, look=[(.4, -6), (.65, -10)], more='VIBE_TEST_ROCKET_UP=16.85'),
}
