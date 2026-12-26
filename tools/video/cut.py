# The film's cut, read by film.py: (clip, from s, length s, sounds ...); ('#', chapter, name) begins a chapter there.
# A sound: "<file> <dB>" the whole piece through, "<file> <dB> @<from s>[+<length>]" once. '@name': assets/story. Beats fall every half second.
FILM0 = 72.5                       # the opening's length: the score's drop is on the picture after it
INTRO = 'tools/video/intro.ogg'    # its sound, mixed: voice, score, bus, rain
LOOK = {'megaBite': 'eq=gamma=1.08,fade=t=out:st=2.54:d=0.12', 'intro': 'eq=gamma=1.12', 'clubFloor': 'eq=gamma=1.1', 'clubLight': 'eq=gamma=1.1', 'clubOut': 'eq=gamma=1.06'}
def crash(at, *s): return [f'crash/{n} {g} @{at + d:.2f}' for n, d, g in s]
def steps(kind, n, g=-15, first=.2, every=.54): return [f'step_{kind}_{i % 4 + 1} {g} @{first + i * every:.2f}+.45' for i in range(n)]
SEA = 'harbor/boat_wash -21'
DUCK = {'megaBite': .12, 'logo': .0}                     # how much of the score is left under a piece
CUT = [
 ('intro', 0, 72.5),
 ('#', 'island', 'Island life'),
 ('cloudDive', .5, 7),                                                          # from over the clouds down to the castle
 ('isleMore', 14.2, 3.5),                                                        # the tower, the volcano behind it
 ('isleDay', 13.6, 3, SEA),                                                    # the beach
 ('isleDay', 6.8, 3.5, SEA),                                                   # the harbour
 ('isleDay', 35.4, 3, 'party/crowd -22', 'football/03 -12 @1.1'),              # football
 ('#', 'tennis', 'Tennis'),
 ('tennisServe', 1.2, 2.5, 'tennis/04 -9 @1.35+.4'),
 ('tennisRally', 4.1, 5.0, 'tennis/04 -14 @.2+.4', 'tennis/23 -17 @1.32', 'tennis/00 -6 @1.7', 'tennis/23 -19 @2.78', 'tennis/17 -15 @3.2', 'tennis/23 -16 @4.3', 'tennis/01 -6 @4.7+.3'),
 ('#', 'boat', 'Speedboat'),
 ('boat', 1.3, 3, 'harbor/boat_run -9', 'harbor/boat_wash -11'),
 ('boat', 7.1, 2, 'harbor/boat_run -11', 'harbor/boat_wash -12'),
 ('boat', 14.2, 4, 'harbor/boat_run -12', 'harbor/boat_wash -11'),
 ('#', 'coast', 'Along the coast'),
 ('isleDay', 21.0, 4, SEA),                                                    # the lighthouse
 ('isleDay', 29.0, 2.5, SEA),                                                    # the General's house
 ('yacht', .5, 3, SEA),
 ('isleMorning', 5.9, 1.5, 'waterfall_loop -10'),
 ('isleMorning', 14.6, 3, 'bird_2 -18 @.4', 'bird_5 -19 @1.7'),                # the chapel
 ('balloon', 1.2, 3.5),                                                          # the burner lights
 ('#', 'hike', 'Up the volcano'),
 ('hikeShed', .5, 7, 'bird_1 -17 @.8', 'bird_7 -19 @3.7'),                       # he stands at the shed, the camera goes round him and back
 ('hikeRock', 2.0, 4.5, 'bird_3 -20 @1.9', *steps('crunch', 8)),
 ('hikeRock', 7.2, 5, *steps('crunch', 9, -17)),                                # up over the black stones
 ('craterFly', 6.0, 4.5, 'thunder_2 -22'),
 ('#', 'road', 'On the road'),
 ('carHighway', 0, 2, 'engines/apex8_03950_on -11', 'tyre_roll -14'),
 ('carHighway', 2.9, 2, 'engines/apex8_05950_on -9', 'tyre_roll -11'),
 ('carHighway', 5.6, 2.5, 'engines/apex8_04950_on -10', 'tyre_roll -13'),
 ('carHighway', 8.5, 2, 'engines/apex8_05950_on -12', 'tyre_roll -15'),
 ('carDusk', .6, 2, 'engines/apex8_04950_on -11', 'tyre_roll -13'),
 ('junction', 1.0, 3, '@city_air -8'),
 ('crashJunction', 0, 3, 'engines/apex8_08950_on -9 @0+.35', *crash(.3, ('heavy_1', 0, -3), ('heavy_6', .3, -6), ('scrape_1', .5, -10), ('light_2', .9, -10))),
 ('dirtJump', .4, 2.5, 'engines/jeep_03886_on -9'),
 ('isleMorning', 41.8, 2.5),                                                   # the airfield
 ('carNight', 2.5, 2.5, 'engines/apex8_03950_on -11', 'tyre_roll -13'),
 ('#', 'night', 'Afterglow and bowling'),
 ('clubOut', .1, 3, 'party/crowd -20'),
 ('clubFloor', .5, 3, 'party/crowd -14'),
 ('bowling', 5.1, 3, 'party/roll -6', 'party/crowd -18', 'party/strike -10 @2.2'),
 ('#', 'race', 'Northbank Park'),
 ('race', 1.0, 4, 'engines/apex8_05950_on -9', 'engines/apex8_03950_on -11'),
 ('raceChase', 3.0, 3, 'engines/apex8_07950_on -9', 'engines/apex8_05950_on -12'),   # its nose, the others behind it
 ('racePile', 1.2, 2.5, 'engines/apex8_05950_on -11', *crash(1.0, ('mid_3', 0, -6), ('scrape_3', .2, -11))),
 ('raceChase', 8.6, 2.5, 'engines/apex8_08950_on -8', 'tyre_roll -13'),           # its tail
 ('race', 6.3, 3, 'engines/apex8_07950_on -8', 'tyre_roll -11'),
 ('raceChase', 12.2, 2.5, 'engines/apex8_05950_on -9', 'tyre_squeal -16 @.6+1.2'),   # over the kerb
 ('race', 12.3, 2.5, 'engines/apex8_08950_on -8', 'tyre_squeal -16 @.9+1.2'),
 ('#', 'crashes', 'Crashes'),
 ('crashHigh', .9, 2, 'engines/jeep_03886_on -12 @0+1', *crash(1.01, ('heavy_1', 0, -5), ('scrape_1', .15, -11), ('light_2', .5, -12))),
 ('crashRunway', 0, 2, *crash(.38, ('heavy_8', 0, -5), ('mid_3', .27, -7), ('scrape_3', .4, -11))),
 ('crashHead', 1.5, 2.25, 'engines/sportscar_04950_on -13 @0+1', *crash(1.05, ('heavy_6', 0, -4), ('light_7', .35, -11))),
 ('crashBreach', 0, 2.25, 'engines/banger_05429_on -12', *crash(.33, ('mid_1', 0, -5), ('knock_2', .1, -8), ('light_5', .6, -7), ('knock_5', .72, -9))),
 ('#', 'flight', 'Flight and launch'),
 ('jetBeacon', .8, 2.5, 'jet_flyby_1 -9 @0'),
 ('jetSlope', .3, 2, 'jet_flyby_3 -10 @0'),
 ('jetLake', .8, 2),
 ('jetPass', 1.2, 3, 'jet_flyby_2 -9 @0'),
 ('chute', 2.6, 3),
 ('rocketPad', .8, 3.5, 'rocket_roar -7'),
 ('rocketRide', .8, 2.5, 'rocket_roar -9'),
 ('rocketPad', 6.0, 3, 'rocket_roar -10'),
 ('#', 'mega', 'The megalodon'),
 ('megaBite', 2.4, 3.5, 'mega_dread -8 @0+2.5', 'mega_heart -9 @.2', 'mega_heart -8 @.8', 'mega_heart -6 @1.3', 'mega_heart -5 @1.7', 'mega_heart -4 @2.05', 'mega_rush -4 @.9+1.7',
  'mega_crash -5 @2.5+1.0', 'crash/heavy_1 -7 @2.62'),                        # one shot: it comes, the cameraman is eaten (at 2.5 s), black
 ('logo', 0, 3.0, 'crash/heavy_1 -13 @.3'),                                    # out of the black the name
 ('#', 'club', 'The club'),
 ('clubFloor', 19.8, 4, 'party/crowd -16'),
 ('clubLight', 6.0, 5, 'party/crowd -16'),
 ('title', 0, 3.5),
]
CLUB = ('assets/music/afterglow_techno1.ogg', 'club', 84.5, -5)
