"""Getting into and out of a car by its left door, for kimodo_act.py. The person stands beside the seat (engine/car_entry.h step_in_point) and faces the way the car does; the car
is to his right. Measured on the game's cars: the seat's hip joint (from where he stands to the right, over the road), the sill, the roof's edge, the wheel, the pedals.
  low    seat .93 .38   sill .30  roof 1.13 (the sports cars)        normal  seat .85 .50  sill .33  roof 1.40
  high   seat .80 .85   floor .50 roof 1.75 (SUV, pick-up, van)      climb   seat 1.00 1.35  steps .42 and .74, floor 1.02 (lorries)
Always the same way in: the leg nearest the car goes in first, the body goes down beside it with the head under the roof's edge, the other leg follows. Out: the outer leg first."""
def back(d, text):      # the same way round: a climb is come down as it was gone up, facing the cab
    n = d['n'] - 1; o = dict(d, text=text)
    o['hips'] = [(n - k[0],) + tuple(k[1:]) for k in reversed(d['hips'])]
    for s in ('L', 'R', 'LH', 'RH'): o[s] = [(n - k[1], n - k[0]) + tuple(k[2:]) if len(k) >= 5 else (n - k[0],) + tuple(k[1:]) for k in reversed(d[s])]
    return o
IN = 'A person standing beside a car lifts the right leg into it, ducks the head, lowers the body sideways onto the driver seat, pulls the left leg in and sits holding the steering wheel.'
OUT = 'A person sitting in a car puts the left foot out on the ground, leans forward and out, ducks the head, stands up beside the car and brings the right foot out.'
ACTS = {
 'car_in': dict(text=IN, n=48,
  hips=[(0, 0, .94, 0, 0, 3, 0), (8, -.02, .93, 0, 12, 6, -2), (16, .10, .90, .02, 22, 16, 4), (22, .28, .84, .03, 26, 30, 12), (28, .52, .72, .02, 24, 38, 14), (34, .74, .57, 0, 18, 34, 8), (38, .83, .51, .03, 12, 24, 2), (43, .85, .50, .05, 5, 6, 0), (47, .85, .50, .05, 0, -8, 0)],
  R=[(0, 6, .10, .075, 0, 4), (12, 12, .32, .43, .20), (17, 30, .74, .27, .50, 8), (40, 47, .93, .29, .76, 4)], L=[(0, 28, -.10, .075, 0, 4), (36, 36, .08, .28, .18), (40, 40, .45, .43, .42), (44, 47, .74, .29, .72, 0)],
  LH=[(6, 20, .02, 1.02, .46), (42, 47, .67, .87, .44)], RH=[(0, 2, .25, .82, .02), (24, 34, .84, .90, .42), (40, 47, 1.03, .87, .44)]),
 'car_in_low': dict(text=IN.replace('a car', 'a very low sports car'), n=54,
  hips=[(0, 0, .94, 0, 0, 3, 0), (8, -.02, .92, 0, 10, 8, -2), (16, .12, .84, .02, 20, 24, 6), (22, .32, .70, .02, 26, 40, 14), (28, .58, .55, 0, 24, 46, 14), (34, .80, .43, -.02, 18, 38, 8), (40, .90, .39, .03, 10, 20, 2), (46, .93, .38, .05, 4, 0, 0), (53, .93, .38, .05, 0, -16, 0)],
  R=[(0, 6, .10, .075, 0, 4), (12, 12, .32, .42, .22), (17, 32, .82, .24, .60, 8), (43, 53, 1.00, .27, .90, 4)], L=[(0, 27, -.10, .075, 0, 4), (36, 36, .04, .22, .16), (41, 41, .46, .41, .46), (46, 53, .82, .26, .86, 0)],
  LH=[(6, 20, 0, .96, .46), (47, 53, .76, .68, .48)], RH=[(0, 2, .25, .82, .02), (22, 34, .92, .70, .42), (44, 53, 1.10, .68, .48)]),
 'car_in_high': dict(text='A person standing beside a tall car holds the handle above the door, puts the right foot up inside, pulls the body up and sits down on the high driver seat, then brings the left leg in and holds the steering wheel.', n=54,
  hips=[(0, 0, .94, 0, 0, 3, 0), (8, -.02, .93, 0, 8, 6, -2), (16, .05, .94, .03, 14, 14, 2), (24, .22, 1.02, .05, 18, 20, 8), (30, .48, 1.05, .04, 16, 22, 8), (36, .70, .97, .02, 12, 16, 2), (42, .80, .86, .03, 6, 6, 0), (53, .80, .85, .05, 0, -6, 0)],
  R=[(0, 5, .10, .075, 0, 4), (10, 10, .28, .64, .26), (15, 30, .56, .57, .36, 8), (41, 53, .90, .61, .74, 4)], L=[(0, 21, -.10, .075, 0, 4), (30, 30, .10, .44, .12), (37, 37, .42, .74, .36), (43, 53, .68, .61, .70, 0)],
  LH=[(6, 22, .02, 1.10, .46), (45, 53, .62, 1.12, .46)], RH=[(0, 1, .25, .82, .02), (11, 30, .22, 1.62, .28), (42, 53, .98, 1.12, .46)]),
 'car_in_climb': dict(text='A person climbs up the steps into the cab of a big truck, both hands on the grab handles, one foot after the other, then turns, steps inside and sits down on the driver seat.', n=66,
  hips=[(0, 0, .94, 0, 0, 3, 0), (7, .02, .94, 0, 24, 4, 0), (14, .04, .97, .02, 46, 6, 0), (22, .10, 1.22, .04, 56, 8, 0), (30, .16, 1.48, .04, 56, 12, 0), (38, .38, 1.62, .04, 48, 24, 2), (46, .70, 1.55, .04, 34, 24, 2), (53, .94, 1.40, .04, 16, 10, 0), (58, 1.0, 1.35, .05, 6, 2, 0), (65, 1.0, 1.35, .05, 0, -6, 0)],
  L=[(0, 5, -.10, .075, 0, 10), (10, 10, .08, .40, .10), (14, 30, .24, .50, .12, 60), (39, 39, .30, .98, .22), (46, 46, .62, 1.26, .46), (52, 65, .87, 1.11, .70, 0)],
  R=[(0, 15, .10, .075, -.02, 30), (21, 21, .14, .60, 0), (26, 37, .30, .82, -.04, 60), (43, 43, .70, 1.22, .32), (48, 65, 1.10, 1.11, .72, 4)],
  LH=[(8, 40, .27, 1.74, .40), (56, 65, .85, 1.70, .52)], RH=[(9, 34, .27, 1.70, -.26), (55, 65, 1.15, 1.70, .52)]),
 'car_out': dict(text=OUT, n=50,
  hips=[(0, .85, .50, .05, 0, -8, 0), (5, .84, .50, .05, -8, 6, -2), (12, .74, .53, .05, -26, 16, -8), (19, .55, .63, .06, -36, 25, -11), (26, .30, .80, .06, -34, 21, -8), (33, .10, .90, .05, -24, 12, -3), (41, .01, .94, .02, -10, 7, 0), (49, 0, .945, 0, 0, 3, 0)],
  L=[(0, 3, .74, .29, .72, 0), (8, 8, .42, .43, .46), (13, 49, -.10, .075, .06, -14)], R=[(0, 17, .92, .27, .60, 0), (25, 25, .48, .43, .34), (31, 31, .22, .22, .12), (36, 49, .11, .075, -.02, -4)],
  LH=[(0, 2, .67, .87, .44), (12, 26, .10, .98, .44), (42, 49, -.25, .82, .02)], RH=[(0, 3, 1.03, .87, .44), (11, 22, .62, .58, -.06), (42, 49, .25, .82, .02)]),
 'car_out_low': dict(text=OUT.replace('a car', 'a very low sports car'), n=56,
  hips=[(0, .93, .38, .05, 0, -16, 0), (6, .92, .38, .05, -8, 4, -2), (14, .82, .41, .05, -26, 18, -9), (22, .60, .53, .07, -38, 30, -13), (30, .32, .72, .07, -34, 26, -9), (38, .10, .88, .05, -24, 14, -3), (46, .01, .935, .02, -10, 8, 0), (55, 0, .945, 0, 0, 3, 0)],
  L=[(0, 3, .82, .26, .86, 0), (9, 9, .44, .41, .50), (15, 55, -.10, .075, .08, -14)], R=[(0, 20, 1.0, .25, .70, 0), (28, 28, .52, .42, .38), (35, 35, .22, .22, .14), (41, 55, .11, .075, -.02, -4)],
  LH=[(0, 2, .76, .68, .48), (16, 30, .14, .92, .44), (48, 55, -.25, .82, .02)], RH=[(0, 3, 1.10, .68, .48), (13, 26, .60, .42, -.10), (48, 55, .25, .82, .02)]),
 'car_out_high': dict(text='A person sitting high in a tall car turns to the open door, holds the frame, lets the left foot down to the ground, slides off the seat and stands up beside the car.', n=50,
  hips=[(0, .80, .85, .05, 0, -6, 0), (6, .79, .86, .05, -10, 4, -2), (14, .64, .90, .06, -28, 16, -6), (22, .40, .92, .07, -34, 20, -6), (30, .16, .90, .06, -28, 14, -3), (39, .02, .93, .02, -12, 7, 0), (49, 0, .945, 0, 0, 3, 0)],
  L=[(0, 3, .68, .61, .70, 0), (9, 9, .36, .66, .46), (18, 49, -.10, .075, .08, -14)], R=[(0, 18, .90, .61, .62, 0), (25, 25, .50, .62, .34), (31, 31, .24, .30, .14), (36, 49, .11, .075, -.02, -4)],
  LH=[(0, 2, .62, 1.12, .46), (8, 28, .02, 1.12, .46), (42, 49, -.25, .82, .02)], RH=[(0, 3, .98, 1.12, .46), (10, 24, .24, 1.62, .20), (42, 49, .25, .82, .02)]),
}
ACTS['car_out_climb'] = back(ACTS['car_in_climb'], 'A person gets up from the seat of a big truck, turns to face the cab and climbs down the steps backwards, both hands on the grab handles, one foot after the other, then stands on the road.')
