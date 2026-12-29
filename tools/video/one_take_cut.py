# The scenes of the one take, in order, and the flights between them (tools/video/one_take.py).
# A scene: name; `at`: where the player stands; `held` 0: he is not at the camera (he drives, walks, falls); `more`: what its run is told; `cut`: the first
# and the last picture (+ 1) of its run; `hour`: one, or [(picture, hour), ..]. Its camera: `move` (moves_cut.py), made from where the car went in a first
# run if `drive`; or what the game's own camera did in a first run that was told `cam`. (`one_take.py scout` lists the first runs.)
# `waves`: its first run has the clock of the film too (scout again when what is before it gets longer or shorter). `engine`: what drive_sound.py is told of its car (one_take_sound.py), loud: dB. `far`: how far off what it looks at is - a flight goes out from there; far_in, far_out: at its beginning, at its end. `own`: the first pictures of
# its run are the game's own camera's; `then_own`: the path leads in and the game's own camera has it from the cut on.
# A flight: `s` seconds; `w`: how far out at most (metres); `down`: degrees, how it looks at the land; `yaw`: which way (degrees, else where it goes);
# spin_out, spin_in: whole turns; `hours`: how many the sun goes on (else to the next scene's); tail, lead: pictures of it in the scenes' own runs.
EVERY = 'VIBE_TEST_HIDE=1;cfg:hdr_output=0;cfg:render_scale=1;cfg:terrain_raymarch_scale=1;cfg:upscaler_auto=0;cfg:dlss_fg=0;cfg:cloud_coverage=0.3;cfg:weather_enabled=0;cfg:motion_blur=0.5;cfg:motion_blur_camera=1;cfg:day_length_minutes=1440'
DRIVE = 'VIBE_NO_CAR_DAMAGE=1;VIBE_TEST_JEEP=0.9,9;VIBE_NO_NPC=1;VIBE_TEST_JEEP_VIEW=0;'
ROUTE = [l.split() for l in open('tools/video/tunnel.route')][0]
SCENES = [
 dict(name='space', cut=(600, 1180), hour=14.6, own=1, far=420, at=(1700, 60, 4080, 0, 0),
      more='VIBE_SHOT_CAM=glide,600,11,9000000,125,1700,92,4040,200,14,89.5;VIBE_TEST_WEATHER_SEQ=3:clear;cfg:cloud_res=0.5'),
 dict(name='apartment', move='apartment', cut=(700, 1045), hour=15.0, far_in=24, far_out=44),
 dict(name='sports', move='sports', cut=(1400, 1850), hour=15.2, at=(1636, 68, 4053, 3.0, 0)),
 dict(name='harbour', move='harbour', cut=(700, 1040), hour=15.5, far_out=14),
 dict(name='boat', drive=1, waves=1, cut=(1000, 1450), hour=15.8, held=0, far=9, at=(2312, 1.6, 4410, 1.93, 0), more='VIBE_TEST_BOAT=858,1,1,0,9;VIBE_TEST_BOAT_AT=2312,4416,1.93;BODY=1',
      cam='VIBE_FILM_CAM=980:8.2:pe0.25:9,7,-17,0,1.2,3,62/8,2.2,-7,0,1.0,1,64/6.4,1.1,2.5,0,1.0,1.5,64/3.2,1.2,9.5,0,1.1,0,60/-4.5,1.4,8.5,0,1.0,0,60/-8.5,2.4,-1,0,1.0,0,62/-7,6,-14,0,1.2,5,64'),
 dict(name='cliffsRaven', move='cliffsRaven', cut=(700, 1375), hour=9.3, far_out=80),
 dict(name='balloonRound', drive=1, waves=1, cut=(910, 1330), hour=16.8, held=0, far=20, at=(60, 75, 140, 0, 0), more='VIBE_TEST_BALLOON=1,0.01,0',
      cam='VIBE_FILM_CAM=890:8.2:pe0.3:-62.0,0,22.6,0,13.5,0,60/-23.7,5,50.8,0,13.5,0,60/15.7,9.5,43.2,0,13,0,60/32.6,11.5,15.2,0,11.5,0,60/24.4,10,-8.9,0,9,0,60/6.8,7,-14.5,0,5.5,0,60/-3.2,4.4,-8.9,0,3.2,0,60/-5.5,2.7,-4.6,0,2.1,0,60/-6.3,2.2,-2.0,0,1.9,0,60'),
 dict(name='hike', drive=1, waves=1, cut=(780, 1180), hour=17.5, held=0, far=6, at=(-2682.0, 200, 1666.8, 3.14, 0),
      more='VIBE_TEST_TPS=1;VIBE_TEST_WEAPON=3;cfg:player_mh=1;VIBE_FILM_WALK=260:walk:-2682.0,1666.8/-2686.0,1673.7/-2689.9,1680.6/-2693.7,1687.6/-2690.3,1694.6/-2691.4,1702.4/-2693.8,1710.1/-2691.2,1717.2/-2696.2,1722.7/-2703.1,1726.7/-2710.3,1730.1/-2711.1,1736.4/-2716.1,1741.9/-2723.1,1745.7',
      cam='VIBE_FILM_CAM=770:7.2:pe0.25:7,5,-12,0,1.4,3,60/3.4,2.2,-5.0,0,1.4,2,62/2.7,1.3,1.0,0,1.25,0.4,58/1.6,1.4,3.6,0,1.25,0,58/-2.6,1.9,3.4,0,1.3,0,60/-6,5,2,0,1.2,1,62'),
 dict(name='crater', cut=(900, 1190), hour=18.45, far=60, at=(-3080, 850, 2690, 0, 0),
      cam='VIBE_FILM_CAM=780:8.4:we0.1:-3053,1055,2644,-3113,925,2944,68/-3043,1040,2729,-3113,925,2944,68/-3023,1017,2809,-3113,931,2944,70/-3001,997,2884,-3113,945,2944,72/-2995,997,2959,-3113,960,2944,73/-3005,1013,3029,-3113,969,2944,73/-3025,1040,3094,-3113,975,2944,72/-3053,1070,3149,-3113,975,2944,72'),
 dict(name='nightRoad', move='nightRoad', drive=1, engine='muscle', loud=-2, cut=(760, 1060), hour=19.2, held=0, at=(1556, 70, -330, 0, 0), more='VIBE_TEST_CAR=17;VIBE_TEST_CAR_PAINT=17:.03,.17,.60;VIBE_TEST_JEEP_AT=road,11000;' + DRIVE),
 dict(name='barEve', cut=(760, 1060), hour=19.8, far=16, at=(2040, 26, 2690, 0, 0), more='VIBE_TEST_BEACH=21.6,1;VIBE_TEST_BEACH_FULL=1',
      cam='VIBE_FILM_CAM=750:5.4:ge0.2:2060,10,2726,2030,3,2684,64/2047,4.2,2708,2029,2.6,2684,64/2039,3.3,2701,2028,2.3,2684,64/2034,2.9,2695,2024,2.2,2683,66'),
 dict(name='bowling', move='bowling', cut=(1120, 1420), hour=22.6, far_in=10, far_out=9, at=(485, 58, 1651, 0, 0), more='VIBE_TEST_PARTY_LOOK=1'),
 dict(name='boarding', move='boarding', cut=(860, 1130), hour=10.2, far_out=14, at=(1330, 67, -500, 0, 0), more='VIBE_TEST_REGIONAL=174'),
 dict(name='tunThrough', move='tunThrough', drive=1, engine='comet27 tunnel=1619,2205', cut=None, till=2700, hour=[(0, 10.9), (.5, 10.9), (.72, 14.6), (1, 14.6)], held=0, far_out=260, at=(float(ROUTE[0]), float(ROUTE[1]) + 1.6, float(ROUTE[2]), 0, 0),
      more=f'VIBE_TEST_CAR=4;VIBE_TEST_CAR_PAINT=4:.90,.40,.012;VIBE_TEST_JEEP_AT={ROUTE[0]},{ROUTE[2]};VIBE_TEST_DRIVE_GO=600;VIBE_TEST_DRIVE=file:20:tools/video/tunnel.route;' + DRIVE),
 dict(name='coastOne', move='coastOne', drive=1, engine='sportscar', loud=-1, cut=(640, 1150), hour=15.2, held=0, at=(1556, 70, -330, 0, 0), more='VIBE_TEST_CAR=1;VIBE_TEST_JEEP_AT=road,11000;' + DRIVE),
 dict(name='crash', cut=(600, 800), hour=16.0, held=0, far=11, at=(1490, 60, 2024, 0, 0),
      more='VIBE_TEST_CAR=8;VIBE_TEST_CAR_PAINT=8:.62,.66,.68;VIBE_TEST_JEEP=0,0;VIBE_TEST_JEEP_AT=1492,2025,1.5708;VIBE_NPC_FAST=5;VIBE_NPC_FAST_UNTIL=245;VIBE_TEST_CAR_ROW=1466,2027,0.5,4.5;VIBE_TEST_CAR_PICK=3,2;VIBE_TEST_CRASH=600,2,160;VIBE_TEST_JEEP_VIEW=0;cfg:fov_deg=62',
      cam='VIBE_TEST_JEEP_DRONE=w598:2.5,-0.16,11.5,0.9|690:2.8,-0.2,9.5,0.9|890:3.5,-0.42,14,1.1'),
 dict(name='riverRace', move='riverRace', drive=1, engine='comet27 water=2150', loud=1, cut=None, till=4400, hour=16.4, held=0, far_out=40, at=(634, 61, -3576, -1.42, -0.07), more='VIBE_TEST_RACE=northbank;VIBE_TEST_RACE_COUNT=20;VIBE_TEST_JEEP_VIEW=0'),
 dict(name='jetVolcano', move='jetVolcano', drive=1, cut=(725, 995), hour=17.2, held=0, far_out=30, at=(1400, 44, 940, 0.738, 0.22), more='VIBE_TEST_PILOT=100,3;VIBE_TEST_PILOT_CAM=3;VIBE_TEST_PILOT_PATH=153|360|-1192,991|-1870,5150'),
 dict(name='rocket', move='rocket', cut=(640, 1100), hour=18.9, far_out=70, at=(1440, 37.7, 905, 0, 0), more='VIBE_TEST_ROCKET=1', cam='VIBE_TEST_ROCKET_CAM=1', eye='rocketRide'),
 dict(name='chute', drive=1, waves=1, cut=(200, 440), hour=14.2, held=0, far=14, at=(1550, 76, 730, 1.14, -0.24), more='VIBE_TEST_ROCKET_UP=9.35;VIBE_TEST_DROP=210;VIBE_TEST_TPS=1;BODY=1;VIBE_TEST_PLAY=218:A|319:-'),
 dict(name='mega', cut=(590, 765), hour=14.4, then_own=1, far_in=40, at=(2700, 1, 4800, 0, 0), more='VIBE_TEST_MEGALODON=3,592,46,9,0.94;VIBE_TEST_SHARK_PREY=1;VIBE_TEST_SHARK_EATS=1',
      cam='=VIBE_FILM_CAM=0:1:w:2700,-0.6,4800,2694,-3.0,4792,78|608:1.7:we0.6s3:2700,-0.6,4800,2694,-3.0,4792,78/2700,-0.6,4800,2702.9,-3.0,4790.4,78|742:5:ws5:2700,-0.6,4800,2702.9,-3.0,4790.4,78/2700,-0.7,4800.4,2702.9,-3.0,4790.4,78'),
]
FLIGHTS = {
 ('space', 'apartment'): dict(s=2.0, down=-10),
 ('apartment', 'sports'): dict(s=2.0, w=190, down=-36, yaw=205),
 ('sports', 'harbour'): dict(s=2.3, out=190, down=-32, side=-110, side_at=.55),               # (past the tower)
 ('harbour', 'boat'): dict(s=2.4, lead=62, w=150, down=-26, out=92, side=34, side_at=.66, more='VIBE_TEST_BOAT=368,1,1,0,9;VIBE_TEST_BOAT_AT=2312,4416,1.93'),
 ('boat', 'cliffsRaven'): dict(s=4.6, tail=124, down=-9, w=900),                  # a sunset, a night and a sunrise over the sea
 ('cliffsRaven', 'balloonRound'): dict(s=3.4, lead=64, down=-22),
 ('balloonRound', 'hike'): dict(s=3.0, tail=76, down=-24),
 ('hike', 'crater'): dict(s=2.0, tail=52, w=420, down=-26),
 ('crater', 'nightRoad'): dict(s=3.2, down=-14, lead=54, more='VIBE_NO_NPC=1'),
 ('nightRoad', 'barEve'): dict(s=2.6, down=-22, tail=48),
 ('barEve', 'bowling'): dict(s=2.4, down=-24),
 ('bowling', 'boarding'): dict(s=4.0, tail=66, down=-8, w=700, more='VIBE_TEST_REGIONAL=183'),                   # the night goes over, and the sun comes up
 ('boarding', 'tunThrough'): dict(s=4.8, down=-20, w=5200, lead=64, more='VIBE_TEST_REGIONAL=192'),            # up through the clouds, and down through them again
 ('tunThrough', 'coastOne'): dict(s=4.6, down=-20, w=5200, tail=64, lead=48),
 ('coastOne', 'crash'): dict(s=2.2, down=-30, tail=44),
 ('crash', 'riverRace'): dict(s=3.7, down=-20, tail=80),
 ('riverRace', 'jetVolcano'): dict(s=3.0, tail=60, lead=56, down=-14),
 ('jetVolcano', 'rocket'): dict(s=3.0, tail=64, down=-20, tip_in=.24, w=1500),
 ('rocket', 'chute'): dict(s=4.4, tail=100, down=-15, out=1100, more='VIBE_TEST_ROCKET_UP=8.9'),                      # up with it, a night on the way, down with him
 ('chute', 'mega'): dict(s=2.4, tail=75, down=-30, more='VIBE_TEST_ROCKET_UP=16.85'),
}
