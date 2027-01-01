# The film's cut, read by film.py: (clip, from s, length s, sounds ...); ('#', chapter, name) begins a chapter there.
# A sound: "<file> <dB>" the whole piece through (<file>~: as it sounds in a tunnel), "<file> <dB> @<from s>[+<length>]" once. '@name': levels/city/story; '%name': Neo City's own (assets/kits/neo/sound). Beats fall every half second.
FILM0 = 72.5                       # the opening's length: the score's drop is on the picture after it
INTRO = 'tools/video/intro.ogg'    # its sound, mixed: voice, score, bus, rain
# (picture 1210, the first of the bus on the coast: its trees come a picture later, so the one before the cut stays a picture longer)
LOOK = {'intro': "select='not(eq(n,1210))',fps=60,eq=gamma=1.12", 'clubWay': 'eq=gamma=1.1', 'clubFloor': 'eq=gamma=1.1', 'clubLight': 'eq=gamma=1.1'}
def crash(*s): return [f"{'' if n.startswith('glass') else 'crash/'}{n} {g} @t{t}" for n, t, g in s]
def steps(kind, n, g=-15, first=.2, every=.54): return [f'step_{kind}_{i % 4 + 1} {g} @{first + i * every:.2f}+.45' for i in range(n)]
SEA = 'harbor/boat_wash -21'
FX = -6; SOFT = {}                          # dB on all the pieces' sounds, and where another figure holds (the owner: "effect sounds lower")
# The film ends to the club's own music (132 a minute, 72 bars). Its break, eight bars without a bass, comes up out of the black: two bars of it are the name's, six the way down
# the club's stair under the mirror balls; the drop (bar 44) is the first picture of the dance floor, the cuts fall on its bars, and it stops on the first beat of a bar with an echo (film.py ending).
BAR = 240 / 132
CLUB = ('assets/music/afterglow_techno1.ogg', 'club', 38, 2, 14, -5)     # the file, the chapter, the bar that falls on it, bars before it, bars after it, dB
# THE SCORE'S ORDER (2026-12-30; before, its 24 loudest seconds went round and round): the piece has five parts, in bars of 2 s - a calm one (from bar 0), a groove (8), the
# theme (16), a break (32), the theme again, brighter (36), its end (48). (first bar, bars), one after the other from bar 4, which is on the take's first picture;
# a part goes on where its chords allow it (they go round in 16). 'neo': Neo City's own music (neo_music.py) while its lights are on, the theme is back with the sun.
SCORE = [(4, 24),                 # out in space, down past the satellite, the room, the football, the car park
         (32, 4), (36, 9),        # the break round the power station; the bright theme with the walker on the volcano
         (32, 4), (16, 8), (40, 5),                 # into the tunnel: the break; the theme on the picture he puts his foot down (film.py times: bar 41 of the take), out of the mountain, along the road
         ('neo', 8),              # Neo City's night
         (24, 9), (17, 15),       # the sun is back: its airport; home again, the five crashes
         (32, 4), (36, 12),       # the break over the coast; the castle, the dirt, the river
         (16, 9), (9, 7),         # the race; the groove: the bar
         (16, 16), (36, 12),      # the ball leaves the hand (bar 118): the theme; the jet, the rocket and the parachute; the speedboat
         (48, 4)]                 # the lens goes under water
NEO = ('tools/video/neo.ogg', 2.0, -5.4)            # (its first beat is so many seconds into the file; dB)
# THE FILM IS ONE TAKE between the opening and the name (tools/video/one_take.py; its scenes: one_take_cut.py): the clip `take`, cut nowhere. What is heard at
# each place, from .4 s before the camera is there until .4 s before it is at the next; its own sound (cars, the air of the flights) is take.wav.
UNDER, BITE = 8.0, 12.5             # the last scene's seconds: the lens goes under water, the megalodon has it
AT = {
 'space': ('space', 'From space', ['beep -30 @5.2', 'beep -32 @5.75', 'beep -30 @7.9', '@city_air -13 @11.5']),
 'apartment': ('island', 'Island life', ['@city_air -17']),
 'sports': (0, 0, ['party/crowd -24', 'football/03 -14 @1.4', 'tennis/04 -14 @3.37+.4', 'tennis/23 -17 @4.48', 'tennis/00 -8 @4.87', 'tennis/24 -18 @5.28', 'tennis/01 -12 @5.65', 'tennis/23 -19 @5.95', 'tennis/17 -13 @6.37', 'tennis/23 -16 @7.47', 'tennis/01 -8 @7.87+.3']),
 'carPark': ('cars', 'The car park', ['@city_air -15', 'bird_3 -22 @2.2']),
 'powerRound': ('power', 'The power station', ['waterfall_loop -29', 'harbor/quay -26']),
 'hike': ('hike', 'Up the volcano', [*steps('crunch', 13, -17, .5), 'bird_7 -20 @3.7']),
 'barEve': ('night', 'The beach bar', ['party/crowd -14', SEA]),
 'bowling': (0, 0, ['party/crowd -18', 'party/strike -20 @-.6+2.4', 'party/drop -9 @1.72', 'party/roll -5 @1.74+2.6', 'party/strike -4 @4.33']),
 'boarding': ('morning', 'Boarding', ['@city_air -12', *steps('hard', 6, -18, .8, .5)]),
 'tunThrough': ('tunnel', 'Through the mountain', []),
 'neoCity': ('neo', 'Neo City', ['%city -11', '%neon -20 @8.6+9', '%passage -9 @10.3+6', 'party/crowd -22 @10.3+5.6']),
 'neoAir': (0, 0, ['@morning_air -18', 'jet_flyby_3 -9 @.3']),
 # (the crashes: sounds at moments of the run itself, "@t<60ths of a second after he is set on his way>": crash_cut.py; slow motion counts as it is seen)
 'cBales': ('crash', 'Five crashes', crash(('knock_3', 63, -12), ('knock_6', 89, -7), ('mid_2', 103, -5), ('heavy_6', 119, -8), ('mid_6', 121, -9))),
 'cTyres': (0, 0, crash(('light_2', 128, -12), ('mid_5', 181, -3), ('knock_1', 183, -5), ('knock_6', 187, -7), ('knock_3', 194, -9), ('scrape_1', 204, -11), ('light_5', 222, -13))),
 'cAlley': (0, 0, crash(('knock_1', 136, -3), ('mid_1', 137, -4), ('knock_4', 142, -7), ('knock_5', 150, -10), ('heavy_3', 172, -4), ('glass_shatter', 174, -8), ('light_7', 200, -13))),
 'cQueue': (0, 0, crash(('heavy_1', 166, -1), ('heavy_5', 168, -4), ('glass_shatter', 169, -8), ('mid_4', 184, -6), ('heavy_4', 198, -4), ('scrape_1', 206, -12), ('mid_3', 222, -7), ('glass_crack_2', 224, -10), ('heavy_6', 240, -8))),
 'cLeap': (0, 0, [*crash(('light_2', 178, -14), ('heavy_1', 297, 0), ('heavy_3', 299, -4), ('glass_shatter', 299, -7), ('knock_2', 306, -8), ('scrape_1', 312, -9), ('mid_3', 330, -11)), SEA]),
 'overHarbour': ('coast', 'Over the coast', [SEA, 'harbor/horn -15 @.5']),
 'overIsland': (0, 0, [SEA, 'bird_5 -20 @.6']),
 'overCastle': (0, 0, ['@morning_air -14', 'bird_7 -21 @.8']),
 'dirtRace': ('race', 'Two races', ['party/crowd -26']),
 'riverRace': (0, 0, []),
 'jetLake': ('flight', 'Flight and launch', ['jet_flyby_3 -10 @0']),
 'rocket': (0, 0, ['rocket_roar -6']),
 'chute': (0, 0, ['@morning_air -9', 'bird_5 -22 @2']),
 # (the boat goes on without the camera, which goes under at UNDER s; it comes, the jaws are round the lens at BITE s: cut, nothing from inside it)
 'boat': ('boat', 'Speedboat and megalodon', [f'harbor/boat_run -9 @0+{UNDER - 1.6:.2f}', f'harbor/boat_wash -11 @0+{UNDER:.2f}', f'harbor/boat_slap -9 @{UNDER - .1:.2f}', f'mega_dread -8 @{BITE - 2.85:.2f}+2.8', *(f'mega_heart {d} @{BITE - t:.2f}' for d, t in ((-10, 3.0), (-9, 2.35), (-8, 1.73), (-6, 1.2), (-5, .8), (-4, .45))),
          f'mega_rush -4 @{BITE - 1.6:.2f}+1.6', f'mega_crash -5 @{BITE - .03:.2f}+1.0', f'crash/heavy_5 -7 @{BITE + .03:.2f}']),
}
DUCK = {'boat': (UNDER, .12)}                         # how much of the score is left at a place, from so many seconds into it
def when(name, tick, j, T0=640, FINE=2):
    """That moment of a crash's run in the film, in seconds of the take."""
    q = next(s for s in j['seq'] if s['clip'] == name); k = T0 + FINE * tick - q['first']; n = 0; at = 0
    for at, m in enumerate(q['parts'] if isinstance(q['parts'], list) else [q['parts']] * q['frames']):
        n += m
        if n > k: break
    return (q['start'] + at) / 60
def one_take():
    import json, os
    j = json.load(open(os.environ.get('TAKE', 'build/trshot/video/take') + '/take.json')); q = [(s['clip'], s['scene'] / 60) for s in j['seq'] if 'scene' in s]; out = []; end = j['frames'] / 60
    begin = [0.0] + [t - .4 for _, t in q[1:]] + [end]
    for (name, t), a, b in zip(q, begin, begin[1:]):
        c, title, snd = AT[name]
        snd = [x.split('@t')[0] + f"@{max(when(name, int(x.split('@t')[1]), j) - a, 0):.2f}" if '@t' in x else x for x in snd]
        if c: out.append(('#', c, title, t - a))
        out.append(('take', round(a * 60) / 60, round(b * 60) / 60 - round(a * 60) / 60, *(['+take -2'] if not out[1:] else []), *snd))
    return out, {round(a * 60) / 60: DUCK[n] for (n, _), a in zip(q, begin) if n in DUCK}
TAKE, DUCK = one_take()                               # (DUCK: from where in the take)
CUT = [
 ('intro', 0, 72.5),
 *TAKE,
 ('logo', 0, 2 * BAR),                                                         # out of the black the name
 ('#', 'club', 'The club'),
 ('clubWay', .2, 6 * BAR, 'party/crowd -22'),                                   # in under the river of mirror balls, down the stair, across the lobby, in at the door on the drop
 ('clubFloor', 19.8, 3 * BAR, 'party/crowd -16'),
 ('clubLight', 6.0, 3 * BAR, 'party/crowd -16'),
 ('title', 0, 2 * BAR + 1.6),
]
