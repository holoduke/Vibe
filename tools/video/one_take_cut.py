# The scenes of the one take, in order, and the flights between them (tools/video/one_take.py).
# A scene: name; `move` (moves_cut.py) with the `track` it was made from, or `eye`: what VIBE_FILM_EYE wrote; `cut`: the first and the last picture
# (+ 1) of its run; `hour`; `more`: what the run is told; `held` 0: the player is not at the camera (he drives); `at`: where he starts.
# `far`: how far off what it looks at is (a flight goes out from there); far_in, far_out: at its beginning, at its end.
# A flight: `s` seconds; `w`: how far out at most (metres); `down`: degrees, how it looks at the land; `yaw`: which way (degrees, else where it goes);
# spin_out, spin_in: whole turns; `hours`: how many the sun goes on (else to the next scene's); tail, lead: pictures of it in the scenes' own runs.
K = 'build/trshot/promo/'
EVERY = 'VIBE_TEST_HIDE=1;cfg:hdr_output=0;cfg:render_scale=1;cfg:terrain_raymarch_scale=1;cfg:upscaler_auto=0;cfg:dlss_fg=0;cfg:cloud_coverage=0.3;cfg:weather_enabled=0;cfg:motion_blur=0.5;cfg:motion_blur_camera=1'
SCENES = [
 dict(name='cliffs', move='cliffs', cut=(700, 1180), hour=9.3, far_out=90),
 dict(name='balloonRound', eye=K + 'balloon.eye', cut=(910, 1330), hour=16.8, held=0, far=22, at=(60, 75, 140, 0, 0),
      more='VIBE_TEST_BALLOON=1,0.01,0'),
 dict(name='nightRoad', move='nightRoad', track=K + 'night.trk', cut=(760, 1060), hour=19.3, held=0, at=(1556, 70, -330, 0, 0),
      more='VIBE_TEST_CAR=17;VIBE_TEST_CAR_PAINT=17:.03,.17,.60;VIBE_TEST_JEEP=0.9,9;VIBE_TEST_JEEP_AT=road,11000;VIBE_NO_NPC=1;VIBE_TEST_JEEP_VIEW=0'),
]
FLIGHTS = {
 ('cliffs', 'balloonRound'): dict(s=3.2),
 ('balloonRound', 'nightRoad'): dict(s=3.2, down=-28),
}
