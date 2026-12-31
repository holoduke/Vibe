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
TUN = (1071, 1443, 1518, 2907)      # (the pictures `plan` names: he is in, he lifts, he is slowest, he is out)
TUN_FLAMES = [(TUN[1] + a, b) for a, b in [(5, .8), (16, .45), (27, .95), (41, .5), (52, 1), (66, .6)]] + [(TUN[2] + a, b) for a, b in [(3, 1), (38, .8), (84, .7), (139, .75)]] + [(TUN[3] - 70, .7), (TUN[3] - 40, .8), (TUN[3] - 12, .5)]
RACE_FLAMES = [(2522, .7), (2531, .35), (2546, .55), (2565, .4), (2582, .72), (2601, .35), (2640, .5), (2668, .62)]      # (and in the race: he brakes for the first corner, the camera behind his pipes)
SCENES = [
 dict(name='space', move='space', cut=None, hour=8.9, far_out=60000, at=(1700, 60, 4080, 0, 0), more='VIBE_TEST_WEATHER_SEQ=3:clear;cfg:cloud_res=0.5'),      # (from 9000 km to the satellite, tools/planet/satellite.py; the flight after it is the rest of the way down)
 dict(name='apartment', move='apartment', cut=(700, 1045), hour=9.0, far_in=24, far_out=44),
 dict(name='sports', move='sports', drive=1, cut=(1400, 1850), hour=9.1, at=(1636, 68, 4053, 3.0, 0), more='VIBE_FILM_BALL=1'),
 dict(name='carPark', move='carPark', cut=None, hour=9.2, far_in=60, far_out=90, at=(1757, 68, 4060, 3.1, 0)),
 dict(name='boat', move='boat', drive=1, waves=1, cut=None, till=1700, hour=9.4, held=0, far_in=12, far_out=26, at=(1864, 1.6, -1106, 0, 0), more='VIBE_TEST_BOAT=520,1,1,0,9;VIBE_TEST_BOAT_AT=1858,-1100,0;BODY=1'),      # (at full speed when the camera comes)
 dict(name='powerRound', move='powerRound', cut=None, hour=9.9, far_in=220, far_out=1500, at=(1705, 32, -3850, 0, 0)),
 dict(name='hike', move='hike', drive=1, till=1560, cut=None, hour=10.6, held=0, far_in=9, far_out=900, at=(-2682.0, 200, 1666.8, 3.14, 0),
      more='VIBE_TEST_TPS=1;VIBE_TEST_WEAPON=3;cfg:player_mh=1;VIBE_FILM_WALK=260:walk:-2682.0,1666.8/-2686.0,1673.7/-2689.9,1680.6/-2693.7,1687.6/-2690.3,1694.6/-2691.4,1702.4/-2693.8,1710.1/-2691.2,1717.2/-2696.2,1722.7/-2703.1,1726.7/-2710.3,1730.1/-2711.1,1736.4/-2716.1,1741.9/-2723.1,1745.7',
      cam='VIBE_FILM_CAM=0:60:pe0.25:4.5,1.3,-11,0,2.9,3,62'),
 dict(name='tunThrough', under=1, move='tunThrough', drive=1, engine=f'comet27 tunnel={TUN[0]},{TUN[3]} gear=0,{TUN[1] + 6},5:{TUN[1] + 6},{TUN[1] + 27},4:{TUN[1] + 27},{TUN[1] + 52},3:{TUN[1] + 52},{TUN[2]},2:{TUN[2]},{TUN[2] + 83},1 whine=1.2 pitch=1.26 near=13 bang=' + ':'.join(f'{a},{b}' for a, b in TUN_FLAMES), cut=None, till=3400, hour=[(0, 11.3), (1, 11.6)], held=0, far_out=140, ramp=[(TUN[2] + 180, 1), (TUN[2] + 270, 8), (TUN[3] - 310, 8), (TUN[3] - 200, 1)],
      at=(float(ROUTE[0]), float(ROUTE[1]) + 1.6, float(ROUTE[2]), 0, 0),
      more=f'VIBE_TEST_CAR=46;VIBE_TEST_JEEP_AT={ROUTE[0]},{ROUTE[2]};VIBE_TEST_DRIVE_GO=600;VIBE_TEST_DRIVE=file:20:tools/video/tunnel.route;VIBE_FILM_FLAMES=' + '|'.join(f'{a},{b}' for a, b in TUN_FLAMES) + ';cfg:exposure_speed_up=3;' + DRIVE),
 dict(name='neoHill', under=1, move='neoHill', drive=1, engine='comet27', loud=-6, cut=None, till=2300, hour=[(0, 17.1), (1, 17.5)], held=0, far_in=60, far_out=1250, at=(float(HILL[0]), float(HILL[1]) + 1.6, float(HILL[2]), 0, 0),      # the race car again, up the hill before the city: over its top there it all is
      more=f'VIBE_TEST_CAR=46;VIBE_TEST_JEEP_AT={HILL[0]},{HILL[2]};VIBE_TEST_DRIVE_GO=600;VIBE_TEST_DRIVE=file:20:tools/video/hill.route;' + DRIVE),
 dict(name='neoCity', under=1, move='neoCity', cut=(NEO_FIRST, NEO_FIRST + 1 + int(60 * NEO_LONG)), hour=NEO_HOUR, far_in=800, far_out=800, at=(-22666, 51.4, -1900, 0, 0)),      # the city of towers through a day and a night (held: what is small there - the shops' goods, stools, lamps, people - comes with him)
 dict(name='neoAir', move='neoAir', drive=1, till=2600, cut=None, hour=9.0, held=0, under=1, far_in=300, far_out=60, at=(-23740, 61, 330, 0, 0), more='VIBE_FILM_JET=1;VIBE_TEST_CHARTER=2,outneo,30'),      # its airport: one of the charter's aircraft goes
 *CRASHES,
 dict(name='overHarbour', move='overHarbour', cut=None, hour=16.05, far_in=240, far_out=240, at=(2190, 27, 4470, 0, 0)),
 dict(name='overIsland', move='overIsland', cut=None, hour=16.1, far_in=240, far_out=200, at=(3500, 46, 830, 0, 0)),
 dict(name='overCastle', move='overCastle', cut=None, hour=16.15, far_in=120, far_out=120, at=(0, 36, 40, 0, 0)),
 dict(name='dirtRace', move='dirtRace', drive=1, engine='banger', cut=None, till=2600, hour=16.2, held=0, far_out=30, at=(1355, 78, 2350, 0, 0), more='VIBE_TEST_RACE=run;VIBE_TEST_JEEP_VIEW=0'),
 dict(name='riverRace', under=1, move='riverRace', drive=1, engine='apex8 bang=' + ':'.join(f'{a},{b}' for a, b in RACE_FLAMES), loud=1, cut=None, till=4400, hour=16.4, held=0, far_out=40, at=(634, 61, -3576, -1.42, -0.07), more='VIBE_NO_CAR_DAMAGE=1;VIBE_FILM_FLAMES=' + '|'.join(f'{a},{b}' for a, b in RACE_FLAMES) + ';VIBE_TEST_RACE=northbank-apex;VIBE_TEST_RACE_COUNT=20;VIBE_TEST_JEEP_VIEW=0'),
 dict(name='nightRoad', move='nightRoad', drive=1, engine='muscle', loud=-2, cut=(760, 1060), hour=19.0, held=0, at=(1556, 70, -330, 0, 0), more='VIBE_TEST_CAR=17;VIBE_TEST_CAR_PAINT=17:.03,.17,.60;VIBE_TEST_JEEP_AT=road,11000;' + DRIVE),
 dict(name='barEve', move='barEve', cut=(760, 1140), hour=19.4, far_in=24, far_out=16, at=(2040, 26, 2690, 0, 0), more='VIBE_TEST_BEACH=21.6,1;VIBE_TEST_BEACH_FULL=1'),
 dict(name='bowling', move='bowling', cut=(1120, 1420), hour=[(0, 19.6), (.2, 19.6), (.9, 31), (1, 31)], far_in=10, far_out=6, at=(485, 58, 1651, 0, 0), more='VIBE_TEST_PARTY_LOOK=1;VIBE_TEST_PARTY_HOUR=22.6;VIBE_TEST_PARTY_ROLL=3,{clock:1011}'),
 dict(name='boarding', move='boarding', cut=(860, 1130), hour=10.2, far_out=14, at=(1330, 67, -500, 0, 0), more='VIBE_TEST_REGIONAL=174'),
 dict(name='jetLake', move='jetLake', drive=1, till=1300, cut=(840, 1240), hour=17.4, held=0, far_out=30, at=(1400, 44, 940, 0.738, 0.22), more='VIBE_TEST_PILOT=100,3;VIBE_TEST_PILOT_CAM=3;VIBE_TEST_PILOT_PATH=140,0.34|315|-2900,7100,330|-2830,5020,313|-1200,4760,312|1400,4300,340|3000,3000,340'),
 dict(name='rocket', move='rocket', cut=(700, 1100), hour=18.9, far_out=70, at=(1440, 37.7, 905, 0, 0), more='VIBE_TEST_ROCKET=1', cam='VIBE_TEST_ROCKET_CAM=1', eye='rocketRide'),
 dict(name='chute', drive=1, waves=1, cut=(200, 440), hour=14.2, held=0, far=14, at=(1550, 76, 730, 1.14, -0.05), more='VIBE_TEST_ROCKET_UP=9.35;VIBE_TEST_DROP=210;VIBE_TEST_TPS=1;BODY=1;VIBE_TEST_PLAY=218:A|319:-'),
 dict(name='mega', under=1, cut=(590, 765), hour=14.4, then_own=1, far_in=40, at=(2700, 1, 4800, 0, 0), more='VIBE_TEST_MEGALODON=3,592,46,9,0.94;VIBE_TEST_SHARK_PREY=1;VIBE_TEST_SHARK_EATS=1',
      cam='=VIBE_FILM_CAM=0:1:w:2700,-0.6,4800,2694,-3.0,4792,78|608:1.7:we0.6s3:2700,-0.6,4800,2694,-3.0,4792,78/2700,-0.6,4800,2702.9,-3.0,4790.4,78|742:5:ws5:2700,-0.6,4800,2702.9,-3.0,4790.4,78/2700,-0.7,4800.4,2702.9,-3.0,4790.4,78'),
]
FLIGHTS = {
 # (up, over and down, as a ball that is thrown; the owner: "I like the parabolic movement to the airplane. Things like that, use it more". What each looks at on its way: `look`)
 ('space', 'apartment'): dict(s=4.2, down=-62, tail=40, look=[(.2, -84), (.45, -72), (.7, -30), (.86, -11)], tip_in=.5, clear=0),      # down upon the town, and flat out to the window
 ('apartment', 'sports'): dict(s=2.4, w=170, down=-20, yaw=205, sway=.08, look=[(.4, -10), (.64, -14)]),
 ('sports', 'carPark'): dict(s=3.2, w=145, down=-25, up=20, yaw=122, side=-46, side_at=.5, look=[(.35, -5), (.62, -12)]),               # (round the foot of the tower)
 ('carPark', 'boat'): dict(s=4.4, tail=56, lead=130, w=900, down=-13, up=30, side=520, side_at=.5, look=[(.3, 1), (.55, -2), (.78, -5)]),       # out over the coast and along it
 ('boat', 'powerRound'): dict(s=3.4, tail=60, down=-12, w=760, sway=.07, look=[(.35, 1), (.65, -1)]),      # up from the water, along the shore
 ('powerRound', 'hike'): dict(s=4.7, lead=70, down=-14, w=2100, sway=-.09, look=[(.26, 7), (.52, -1), (.76, -4)]),       # over the woods to the mountain
 ('hike', 'tunThrough'): dict(s=5.5, down=-20, w=5200, lead=64, sway=.07, look=[(.24, 9), (.5, -3), (.76, -8)]),            # up through the clouds, half a day on, and down through them again
 ('tunThrough', 'neoHill'): dict(s=4.2, down=-14, w=2300, tail=70, lead=64, sway=.07, look=[(.3, -1), (.65, -6)]),       # up from the mountain road, over the last hills to the one before the city
 ('neoHill', 'neoCity'): dict(s=2.9, down=-9, yaw=-146, tail=54, lead=50, w=1300, look=[(.35, -4), (.65, -7)]),        # and on into it
 ('neoCity', 'neoAir'): dict(s=3.4, yaw=262, down=-14, w=1300, tail=60, lead=60, sway=-0.05, look=[(.35, 0), (.65, -6)]),        # out of it again, to its airport
 **{(a, b): dict(s=.5, whip=d) for (a, b), d in zip(zip(['neoAir'] + [c['name'] for c in CRASHES], [c['name'] for c in CRASHES]), [125, -125, 125, -125, 125, -125, 125])},      # the head thrown round, from each crash into the next
 (CRASHES[-1]['name'], 'overHarbour'): dict(s=3.6, down=-15, w=900, tail=34, sway=0.04, look=[(.35, 1), (.62, -8)]),
 ('overHarbour', 'overIsland'): dict(s=3.4, down=-13, w=1000, sway=-0.05, look=[(.35, 2), (.65, -2)]),
 ('overIsland', 'overCastle'): dict(s=3.6, down=-15, w=1700, sway=.10, look=[(.3, 4), (.6, -5)]),
 ('overCastle', 'dirtRace'): dict(s=3.4, down=-15, w=1000, sway=-0.05, look=[(.3, 3), (.62, -8)]),
 ('dirtRace', 'riverRace'): dict(s=3.9, yaw=186, down=-15, tail=60, sway=-0.04, look=[(.27, 8), (.55, -7), (.72, -8)]),
 ('riverRace', 'nightRoad'): dict(s=3.8, yaw=4, tail=60, down=-14, w=1600, lead=54, sway=0.05, look=[(.3, 1), (.65, -7)], more='VIBE_NO_NPC=1'),
 ('nightRoad', 'barEve'): dict(s=3.4, yaw=242, down=-8, w=460, tail=48, sway=-0.05, look=[(.4, -1), (.65, -6)]),        # along the coast
 ('barEve', 'bowling'): dict(s=3.0, more='VIBE_TEST_PARTY_HOUR=22.6', down=-16, w=420, sway=0.05, look=[(.35, -3), (.62, -10)]),
 ('bowling', 'boarding'): dict(s=4.0, yaw=292, tail=66, down=-7, w=820, sway=0.04, look=[(.35, 2), (.6, -5)], skip=(61.9, 64.2), more='VIBE_TEST_REGIONAL=183;VIBE_TEST_PARTY_HOUR=22.6'),   # (the night went over inside: out through the roof into the morning)
 ('boarding', 'jetLake'): dict(s=4.0, tail=60, lead=56, down=-15, w=1900, sway=-0.05, look=[(.3, 8), (.6, 0)], more='VIBE_TEST_REGIONAL=192'),     # up through the clouds to the mountain and its lake, the day running
 ('jetLake', 'rocket'): dict(s=3.4, tail=64, down=-12, w=1300, sway=0.05, look=[(.35, 0), (.62, -6)]),
 ('rocket', 'chute'): dict(s=4.4, tail=100, down=-15, out=1100, hours=-4.7, look=[(.42, 8), (.68, -6)], more='VIBE_TEST_ROCKET_UP=8.9'),          # up with it, from the evening back into the day, down with him
 ('chute', 'mega'): dict(s=2.8, yaw=335, tail=75, down=-20, sway=.08, look=[(.4, -6), (.65, -10)], more='VIBE_TEST_ROCKET_UP=16.85'),
}
