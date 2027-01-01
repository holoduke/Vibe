# The scenes of the one take, in order, and the flights between them (tools/video/one_take.py).
# A scene: name; `at`: where the player stands; `held` 0: he is not at the camera (he drives, walks, falls); `more`: what its run is told; `cut`: the first
# and the last picture (+ 1) of its run; `hour`: one, or [(picture, hour), ..]. Its camera: `move` (moves_cut.py), made from where the car went in a first
# run if `drive`; or what the game's own camera did in a first run that was told `cam`. (`one_take.py scout` lists the first runs.)
# `waves`: its first run has the clock of the film too (scout again when what is before it gets longer or shorter). `engine`: what drive_sound.py is told of its car (one_take_sound.py), loud: dB. `nudge`: (picture, pictures to and from it, metres) - that much farther forward there, past what hangs before the lens. `far`: how far off what it looks at is - a flight goes out from there; far_in, far_out: at its beginning, at its end. `own`: the first pictures of
# its run are the game's own camera's; `then_own`: the path leads in and the game's own camera has it from the cut on.
# `ramp`: time that runs faster for a while: [(picture of its run, how many of them go into one of the film's), ..].
# `fine`: how many of its run's pictures a 60th of a second is cut into (with `ramp`: time that goes slower for a while: crash_cut.py).
# `tight`, `open`: how far the evening out (even.py) may take its camera off its way: metres, where it goes close past things; where nothing stands near it.
# A flight (one_take.py flight): `s` seconds (longer by itself where its speed would grow too suddenly), all one way, from how the one ends to how the next begins. `via`: points it goes through; `ka`, `kb`: how long it holds on to the way it leaves,
# comes in (1; less: a tighter turn there); `leave`, `come`: that way, told (heading, pitch: degrees); `high`: how far over the straight line (`most`: at most so many times that, over a hill in its way: not up into the clouds); `look`: where to, up or down (degrees, or
# [(how far along, degrees) ..]); `clear`, `rim`: how high over the land it keeps, and how fast it gets there (metres; a metre);  `up`, `dn`: what part of it gets faster, slower (.5, .5); `hours`: how many the sun goes on (else to the next scene's; less than 0: back, so
# that no night comes between); tail, lead: pictures of it in the scenes' own runs; skip: from this height to that one in no time (a roof it goes through: a black picture otherwise).
# Where it looks is one curve from inside the one scene into the other (steer): `give`, `take`: how many pictures of the scene before and after it may have for that (34, 26); `aside`: how far off its
# way it may look (45 degrees); `lean`: into its bends (7 degrees); `fov`: its lens (76). A scene `stiff=1`: none of its pictures; `trim`: so many pictures off its end.
# (`fall=1`: the old way, out and in again, for the one that comes from space. `whip`: no flight but the head thrown round.)
# In `more`: {clock:<picture of the run>} is the film's clock then.
# (No picture may go dark for a moment and light up again: the owner sees every one. `film.py dips` looks for them.)
EVERY = 'VIBE_TEST_HIDE=1;cfg:hdr_output=0;cfg:render_scale=1;cfg:terrain_raymarch_scale=1;cfg:upscaler_auto=0;cfg:dlss_fg=0;cfg:cloud_coverage=0.3;cfg:weather_enabled=0;cfg:motion_blur=0.5;cfg:motion_blur_camera=1;cfg:day_length_minutes=1440'
DRIVE = 'VIBE_NO_CAR_DAMAGE=1;VIBE_TEST_JEEP=0.9,9;VIBE_NO_NPC=1;VIBE_TEST_JEEP_VIEW=0;'
ROUTE = [l.split() for l in open('tools/video/tunnel.route')][0]
# (Neo City's day: slowly while the sun goes and comes, the night as long as one is in its streets)
NEO_FIRST, NEO_LONG = 900, 24.0      # (the city's flight: the picture of its run it begins on, and how many seconds it is: moves_cut.py has the same)
_u = np.linspace(0, 1, 251); _s = _u * NEO_LONG; _e = lambda x: np.clip(x, 0, 1) ** 2 * (3 - 2 * np.clip(x, 0, 1))
NEO_HOUR = list(zip(_u, np.where(_s < 12, sun(17.9, 24.0, _e((_s - .3) / 5.6)), sun(24.0, 32.8, _e((_s - NEO_LONG + 6.6) / 6.5)))))
exec(open('tools/video/crash_cut.py', encoding='utf8').read())      # crash()
# (the race car's flames)
for _c in CRASHES: _c.setdefault('open', {'cAlley': .4, 'cQueue': .6}.get(_c['name'], 1.0))
TUN = (1828, 2704)      # (the pictures `plan` names: he is in, the camera is out)
TUN_FLAMES = [(TUN[0] + a, b) for a, b in [(-300, .6), (-292, .3), (-150, .7), (-141, .35), (118, .85), (127, .5), (212, 1), (222, .6)]]      # (as he changes up)
RACE_FLAMES = [(2522, .7), (2531, .35), (2546, .55), (2565, .4), (2582, .72), (2601, .35), (2640, .5), (2668, .62)]      # (and in the race: he brakes for the first corner, the camera behind his pipes)
TRIM_END = 80      # (what is left of the boat's run after the megalodon's bite)
SCENES = [
 dict(name='space', move='space', cut=None, hour=8.9, far_out=60000, at=(1700, 60, 4080, 0, 0), more='VIBE_TEST_WEATHER_SEQ=3:clear;cfg:cloud_res=0.5'),      # (from 9000 km to the satellite, tools/planet/satellite.py; the flight after it is the rest of the way down)
 dict(name='apartment', tight=.25, move='apartment', cut=(700, 1525), hour=9.0, far_in=700, far_out=44),
 dict(name='sports', open=2.0, move='sports', drive=1, cut=(1400, 1860), hour=9.1, at=(1636, 68, 4053, 3.0, 0), more='VIBE_FILM_BALL=1'),
 dict(name='carPark', move='carPark', cut=None, hour=9.2, far_in=60, far_out=90, at=(1757, 68, 4060, 3.1, 0)),
 dict(name='powerRound', move='powerRound', cut=None, hour=9.9, far_in=220, far_out=1500, at=(1705, 32, -3850, 0, 0)),
 dict(name='hike', open=.6, move='hike', drive=1, till=1560, cut=None, hour=10.6, held=0, far_in=9, far_out=900, at=(-2682.0, 200, 1666.8, 3.14, 0),
      more='VIBE_TEST_TPS=1;VIBE_TEST_WEAPON=3;cfg:player_mh=1;VIBE_FILM_WALK=260:walk:-2682.0,1666.8/-2686.0,1673.7/-2689.9,1680.6/-2693.7,1687.6/-2690.3,1694.6/-2691.4,1702.4/-2693.8,1710.1/-2691.2,1717.2/-2696.2,1722.7/-2703.1,1726.7/-2710.3,1730.1/-2711.1,1736.4/-2716.1,1741.9/-2723.1,1745.7',
      cam='VIBE_FILM_CAM=0:60:pe0.25:4.5,1.3,-11,0,2.9,3,62'),
 dict(name='tunThrough', open=[(2850, 9999, 4.0)], under=1, move='tunThrough', drive=1, engine=f'comet27 tunnel={TUN[0]},{TUN[1]} whine=1.2 pitch=1.26 near=13 bang=' + ':'.join(f'{a},{b}' for a, b in TUN_FLAMES), cut=None, till=3260, hour=[(0, 11.3), (1, 11.6)], held=0, far_out=140,
      at=(float(ROUTE[0]), float(ROUTE[1]) + 1.6, float(ROUTE[2]), 0, 0),
      more=f'VIBE_NO_WILDLIFE=1;VIBE_TEST_CAR=46;VIBE_TEST_JEEP_AT={ROUTE[0]},{ROUTE[2]};VIBE_TEST_DRIVE_GO=600;VIBE_TEST_DRIVE=file:20:tools/video/tunnel.route;VIBE_FILM_FLAMES=' + '|'.join(f'{a},{b}' for a, b in TUN_FLAMES) + ';cfg:exposure_speed_up=3;' + DRIVE),
 dict(name='neoCity', under=1, move='neoCity', cut=(NEO_FIRST, NEO_FIRST + 1 + int(60 * NEO_LONG)), hour=NEO_HOUR, far_in=800, far_out=800, at=(-22666, 51.4, -1900, 0, 0)),      # the city of towers through a day and a night (held: what is small there - the shops' goods, stools, lamps, people - comes with him)
 dict(name='neoAir', open=2.0, move='neoAir', drive=1, till=2600, cut=None, trim=30, hour=9.0, held=0, under=1, far_in=300, far_out=60, at=(-23740, 61, 330, 0, 0), more='VIBE_FILM_JET=1;VIBE_TEST_CHARTER=2,outneo,30'),      # its airport: one of the charter's aircraft goes
 *CRASHES,
 dict(name='overHarbour', open=4.0, move='overHarbour', cut=None, hour=16.05, far_in=240, far_out=240, at=(2190, 27, 4470, 0, 0)),
 dict(name='overIsland', open=4.0, move='overIsland', cut=None, hour=16.1, far_in=240, far_out=200, at=(3500, 46, 830, 0, 0)),
 dict(name='overCastle', open=3.0, move='overCastle', cut=None, hour=16.15, far_in=120, far_out=120, at=(0, 36, 40, 0, 0)),
 dict(name='dirtRace', open=1.0, move='dirtRace', drive=1, engine='banger', cut=None, till=2600, hour=16.2, held=0, far_out=30, at=(1355, 78, 2350, 0, 0), more='VIBE_TEST_RACE=run;VIBE_TEST_JEEP_VIEW=0'),
 dict(name='riverRace', open=1.0, under=1, move='riverRace', drive=1, engine='apex8 bang=' + ':'.join(f'{a},{b}' for a, b in RACE_FLAMES), loud=1, cut=None, trim=150, till=4400, hour=16.4, held=0, far_out=40, at=(634, 61, -3576, -1.42, -0.07), more='VIBE_NO_CAR_DAMAGE=1;VIBE_FILM_FLAMES=' + '|'.join(f'{a},{b}' for a, b in RACE_FLAMES) + ';VIBE_TEST_RACE=northbank-apex;VIBE_TEST_RACE_COUNT=20;VIBE_TEST_JEEP_VIEW=0'),
 dict(name='barEve', tight=.15, move='barEve', cut=(760, 1140), hour=19.4, far_in=24, far_out=16, at=(2040, 26, 2690, 0, 0), more='VIBE_TEST_BEACH=21.6,1;VIBE_TEST_BEACH_FULL=1'),
 dict(name='bowling', tight=.12, move='bowling', cut=(1120, 1420), hour=[(0, 19.6), (.2, 19.6), (.9, 31), (1, 31)], far_in=10, far_out=6, at=(485, 58, 1651, 0, 0), more='VIBE_TEST_PARTY_LOOK=1;VIBE_TEST_PARTY_HOUR=22.6;VIBE_TEST_PARTY_ROLL=3,{clock:1011}'),
 dict(name='boarding', tight=.25, move='boarding', cut=(860, 1130), hour=10.2, far_out=14, at=(1330, 67, -500, 0, 0), more='VIBE_TEST_REGIONAL=174'),
 dict(name='jetLake', open=3.0, move='jetLake', drive=1, till=1560, cut=(760, 1400), hour=17.4, held=0, far_out=30, at=(1400, 44, 940, 0.738, 0.22), more='VIBE_TEST_PILOT=100,3;VIBE_TEST_PILOT_CAM=3;VIBE_TEST_PILOT_PATH=130,0.2|315|-2900,7100,326|-2840,4860,316|-2400,4818,313|-1100,4700,640|1400,4500,700|3000,3000,700'),
 dict(name='rocket', open=2.5, move='rocket', cut=(700, 1100), hour=18.9, far_out=70, at=(1440, 37.7, 905, 0, 0), more='VIBE_TEST_ROCKET=1', cam='VIBE_TEST_ROCKET_CAM=1', eye='rocketRide'),
 dict(name='chute', open=2.0, drive=1, waves=1, cut=(200, 410), hour=14.2, held=0, far=14, at=(1550, 76, 730, 1.14, -0.05), more='VIBE_TEST_ROCKET_UP=9.35;VIBE_TEST_DROP=210;VIBE_TEST_TPS=1;BODY=1;VIBE_TEST_PLAY=218:D|319:-'),
 dict(name='boat', under=1, move='boat', drive=1, waves=1, cut=None, trim=TRIM_END, jump=(1454, 1455, 0), till=1900, hour=14.4, held=0, far_in=12, at=(1864, 1.6, -1106, 0, 0),      # (at full speed when the camera comes; it lets go of the boat, goes under water and the megalodon has it: cut on its bite. jump: the one picture in which the water next to the lens comes out dark)
      more='VIBE_TEST_BOAT=520,1,1,0,9;VIBE_TEST_BOAT_AT=1858,-1100,0;BODY=1;VIBE_TEST_MEGALODON=3,1400,70,22,0.08;VIBE_TEST_SHARK_PREY=1;VIBE_TEST_SHARK_EATS=2,0.3,0'),
]
FLIGHTS = {
 # (the owner, 2026-12-31: "in a lot of cases the camera shortly moves backwards and then suddenly fast forwards to the new location. Not nice. Move in one dir action": each goes on as its
 # scene ends, over as a ball that is thrown - "I like the parabolic movement to the airplane. Things like that, use it more" - and comes in as the next one begins)
 ('space', 'apartment'): dict(s=5.2, via=[(2035, 5200, 2350)], high=0, clear=0, look=-62, lean=4, give=10, take=60, aside=180, pulls=(0,), short=1),      # straight down upon the town, the picture upright all the way, and out of it toward the tower
 ('apartment', 'sports'): dict(s=2.4, look=-24, high=0, clear=12),      # down round the tower to the field
 ('sports', 'carPark'): dict(s=2.4, look=-14),                          # (round the foot of the tower)
 ('carPark', 'powerRound'): dict(s=4.4, tail=56, lead=70, look=[(.3, -6), (.6, -8)], high=260),      # out over the coast and along it
 ('powerRound', 'hike'): dict(s=4.7, lead=70, look=-6),                 # over the woods to the mountain
 ('hike', 'tunThrough'): dict(s=5.0, lead=64, look=-9),                 # through the clouds, half a day on, and down again
 ('tunThrough', 'neoCity'): dict(s=4.6, tail=60, lead=60, look=-7, give=80, most=1.2),     # from the road into the air, over the last hills and the crest before the city
 ('neoCity', 'neoAir'): dict(s=3.0, tail=60, lead=60, look=-8),
 ('neoAir', CRASHES[0]['name']): dict(s=4.5, tail=40, lead=50, look=-7, ka=.5, clear=45, rim=.3),      # home again
 (CRASHES[0]['name'], CRASHES[1]['name']): dict(s=1.5, tail=45, lead=45, look=-10, high=24, give=38),
 (CRASHES[1]['name'], CRASHES[2]['name']): dict(s=2.6, tail=40, lead=50, look=-8, high=60, give=40),
 (CRASHES[2]['name'], CRASHES[3]['name']): dict(s=1.5, tail=24, lead=36, high=0, look=-14, give=40),
 (CRASHES[3]['name'], CRASHES[4]['name']): dict(s=1.5, tail=18, lead=42, high=0, look=-16, give=38),
 (CRASHES[4]['name'], 'overHarbour'): dict(s=3.4, tail=40, look=-7, give=64),
 ('overHarbour', 'overIsland'): dict(s=3.2, look=-6),
 ('overIsland', 'overCastle'): dict(s=3.4, look=-6),
 ('overCastle', 'dirtRace'): dict(s=3.4, look=-9),
 ('dirtRace', 'riverRace'): dict(s=3.9, tail=60, look=-7),
 ('riverRace', 'barEve'): dict(s=5.4, tail=60, look=-7, take=40, leave=(172, 50), more='VIBE_TEST_BEACH=21.6,1;VIBE_TEST_BEACH_FULL=1'),      # along the coast into the evening (the bar has its evening's guests and lamps as it comes in sight)
 ('barEve', 'bowling'): dict(s=3.0, more='VIBE_TEST_PARTY_HOUR=22.6', look=-9),
 ('bowling', 'boarding'): dict(s=4.0, tail=66, look=-6, skip=(58.2, 105.0), more='VIBE_TEST_REGIONAL=183;VIBE_TEST_PARTY_HOUR=22.6'),   # (the night went over inside: from the black behind the pins to over the trees, in the morning)
 ('boarding', 'jetLake'): dict(s=4.0, tail=60, lead=56, look=-5, more='VIBE_TEST_REGIONAL=192'),     # to the mountain and its lake, the day running
 ('jetLake', 'rocket'): dict(s=3.4, tail=64, look=-7),
 ('rocket', 'chute'): dict(s=4.4, tail=100, hours=-4.7, look=-8, more='VIBE_TEST_ROCKET_UP=8.9'),          # up with it, from the evening back into the day, down with him
 ('chute', 'boat'): dict(s=4.2, tail=75, lead=60, look=-9, more='VIBE_TEST_ROCKET_UP=16.85'),      # with the parachute's height in hand down along the cliffs to the boat
}
