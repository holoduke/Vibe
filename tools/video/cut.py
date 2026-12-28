# The film's cut, read by film.py: (clip, from s, length s, sounds ...); ('#', chapter, name) begins a chapter there.
# A sound: "<file> <dB>" the whole piece through (<file>~: as it sounds in a tunnel), "<file> <dB> @<from s>[+<length>]" once. '@name': levels/city/story. Beats fall every half second.
FILM0 = 72.5                       # the opening's length: the score's drop is on the picture after it
INTRO = 'tools/video/intro.ogg'    # its sound, mixed: voice, score, bus, rain
LOOK = {'castleRiver': 'eq=gamma=1.1:saturation=1.12', 'megaBite': 'eq=gamma=1.08', 'intro': 'eq=gamma=1.12', 'clubFloor': 'eq=gamma=1.1', 'clubLight': 'eq=gamma=1.1', 'clubOut': 'eq=gamma=1.06'}
def crash(at, *s): return [f'crash/{n} {g} @{at + d:.2f}' for n, d, g in s]
def steps(kind, n, g=-15, first=.2, every=.54): return [f'step_{kind}_{i % 4 + 1} {g} @{first + i * every:.2f}+.45' for i in range(n)]
SEA = 'harbor/boat_wash -21'
FX = -6; SOFT = {'megaBite': -3, 'tennisServe': -9, 'tennisRally': -9}                          # dB on all the pieces' sounds, and where another figure holds (the owner: "effect sounds lower")
DUCK = {'megaBite': .12}                                  # how much of the score is left under a piece
# The film ends to the club's own music (132 a minute, 72 bars). It comes up out of the black with the two bars before its drop, the drop is
# the first picture of the dance floor, the cuts fall on its bars, and it stops on the first beat of a bar with an echo (film.py ending).
BAR = 240 / 132
CLUB = ('assets/music/afterglow_techno1.ogg', 'club', 44, 2, 8, -5)      # the file, the chapter the drop is on, the drop's bar, bars before it, bars after it, dB
# The build-up before the shark: a look at each place, 2 s, then 1, then quicker and quicker (11 s, every cut on the beat or its half).
TOUR = [
 ('police', .6, 2, 'siren_police -10', 'tyre_roll -13'),
 ('tourA', 1.5, 1), ('tourA', 4.95, 1), ('tourC', 7.9, 1), ('tourA', 11.3, 1),    # the fuel station, the beach bar, the tow yard, the quarry
 ('tourB', 1.5, .75), ('tourB', 4.7, .75),                                       # the power station, the fire station
 ('tourN', 1.5, .5), ('tourA', 14.7, .5), ('tourC', 1.5, .5), ('tourC', 4.7, .5), ('tourA', 18.9, .5),      # Afterglow, the shops, the airfield, the hospital, the houses
 ('tourB', 8.2, .25), ('tourB', 11.5, .25), ('tourB', 14.8, .25), ('tourB', 18.2, .25),                     # recycling, the fishing club, the prison, the circuit
]
CUT = [
 ('intro', 0, 72.5),
 ('#', 'island', 'Island life'),
 ('isleMore', 14.2, 3.5),                                                        # the tower, the volcano behind it
 ('apartment', 1.0, 3),                                                          # the hero's flat on floor 33
 ('apartment', 6.0, 2.5),                                                        # and what hangs on his wall
 ('isleDay', 13.6, 3, SEA),                                                    # the beach
 ('isleDay', 6.8, 3.5, SEA),                                                   # the harbour
 ('quay', .3, 2.5, 'harbor/crane -12', 'harbor/quay -15'),                       # under the crane, a box comes down
 ('quay', 7.0, 2, 'harbor/crane -13', 'harbor/forklift -13'),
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
 ('castleRiver', .5, 7, 'river_loop -16'),                                      # over the castle, down the river, over the stone bridge
 ('balloon', 1.4, 2.0),                                                          # the burner lights
 ('#', 'hike', 'Up the volcano'),
 ('hikeShed', .5, 7, 'bird_1 -17 @.8', 'bird_7 -19 @3.7'),                       # he stands at the shed, the camera goes round him and back
 ('hikeRock', 2.0, 4.5, 'bird_3 -20 @1.9', *steps('crunch', 8)),
 ('hikeRock', 7.2, 5, *steps('crunch', 9, -17)),                                # up over the black stones
 ('craterFly', 6.0, 4.5, 'thunder_2 -22'),
 ('#', 'tunnel', 'Through the mountain'),                                       # (in all 12 s, six bars of the score: what comes after lies on the beat as before)
 ('tunPass', .15, 2, 'engines/apex8_05950_on -11', 'tyre_roll -13'),             # past the camera and into the dark
 ('tunIn', .6, 3, 'engines/apex8_04950_on -11 @0+1.35', 'engines/apex8_04950_on~ -9.5 @1.2', 'tyre_roll -14'),      # with it, till the eye is used to the lamps
 ('tunMid', .9, 3.5, 'engines/apex8_05950_on~ -9.5', 'tyre_roll~ -15'),            # round it, under the lamps
 ('tunOut', .4, 3.5, 'engines/apex8_05950_on~ -9.5 @0+1.6', 'engines/apex8_05950_on -11 @1.4', 'tyre_roll -14'),      # out into the white, and the mountains are there
 ('#', 'road', 'On the road'),
 ('carHighway', 0, 2, 'engines/apex8_03950_on -11', 'tyre_roll -14'),
 ('carHighway', 2.6, 2, 'engines/apex8_05950_on -9', 'tyre_roll -11'),
 ('carHighway', 5.6, 2.5, 'engines/apex8_04950_on -10', 'tyre_roll -13'),
 ('carHighway', 8.5, 2, 'engines/apex8_05950_on -12', 'tyre_roll -15'),
 ('junction', 1.0, 3.5, '@city_air -8'),
 ('crashJunction', 0, 2, 'engines/apex8_08950_on -9 @0+.35', *crash(.3, ('heavy_2', 0, -2), ('heavy_1', .025, -4), ('mid_7', 0, -6), ('mid_4', .95, -11))),
 ('dirtJump', .4, 2.5, 'engines/jeep_03886_on -9'),
 ('crashHigh', .9, 2, 'engines/jeep_03886_on -12 @0+1', *crash(1.01, ('heavy_7', 0, -3), ('heavy_4', .02, -6), ('scrape_1', .35, -11), ('scrape_3', .65, -13))),
 ('isleMorning', 41.8, 2.5),                                                   # the airfield
 ('squad', .1, 3, *steps('hard', 9, -13, .1, .34)),                            # soldiers on the run
 ('carNight', 2.6, 2.0, 'engines/apex8_03950_on -11', 'tyre_roll -13'),
 ('#', 'night', 'The night'),
 ('barEve', .5, 3.5, 'party/crowd -14', SEA),                                      # an evening at the beach bar
 ('bowling', 5.1, 3, 'party/roll -6', 'party/crowd -18', 'party/strike -10 @2.2'),
 ('#', 'race', 'Northbank Park'),
 ('formula', .4, 2.5, 'engines/apex8_08950_on -9', 'engines/apex8_05950_on -12'),      # off the grid, the single-seaters
 ('race', 2.9, 2, 'engines/apex8_07950_on -9', 'tyre_roll -12'),                 # the GTs, side by side
 ('formula', 2.9, 2, 'engines/apex8_07950_on -8', 'engines/apex8_05950_on -12'),
 ('formula', 10.6, 2, 'engines/apex8_08950_on -8', 'tyre_squeal -17 @.6+1.0'),   # behind it, up to the kerb
 ('race', 12.3, 2.5, 'engines/apex8_08950_on -8', 'tyre_squeal -16 @.9+1.2'),
 ('#', 'flight', 'Flight and launch'),
 ('boardA', 3.5, 3, '@city_air -12'),                                           # up the stairs, the volcano behind
 ('jetBeacon', .8, 2.5, 'jet_flyby_1 -9 @0'),
 ('jetSide', .5, 2.5, 'jet_flyby_3 -10 @0'),                                    # from beside it, the volcano far behind
 ('jetLake', .8, 2),
 ('jetWide', .8, 2.5, 'jet_flyby_2 -9 @0'),
 ('chute', 2.6, 3),
 ('rocketPad', .8, 3.5, 'rocket_roar -7'),
 ('rocketRide', .8, 2.5, 'rocket_roar -9'),
 ('rocketPad', 6.0, 3, 'rocket_roar -10'),
 ('spaceDown', .65, 10, 'rocket_roar -24 @3.5+5', '@city_air -12 @7.5'),       # and from space all the way down to the city
 *TOUR,
 ('#', 'mega', 'The megalodon'),
 ('megaBite', 2.88, 2.0, 'mega_dread -8 @0+1.95', 'mega_heart -8 @.3', 'mega_heart -6 @.8', 'mega_heart -5 @1.2', 'mega_heart -4 @1.55', 'mega_rush -4 @.4+1.6',
  'mega_crash -5 @1.97+1.0', 'crash/heavy_5 -7 @2.03'),                        # it comes, the jaws are round the lens: cut (at 4.88 s; nothing from inside it)
 ('logo', 0, 2 * BAR),                                                         # out of the black the name
 ('#', 'club', 'The club'),
 ('clubFloor', 19.8, 3 * BAR, 'party/crowd -16'),
 ('clubLight', 6.0, 3 * BAR, 'party/crowd -16'),
 ('title', 0, 2 * BAR + 1.6),
]
