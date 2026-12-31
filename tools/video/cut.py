# The film's cut, read by film.py: (clip, from s, length s, sounds ...); ('#', chapter, name) begins a chapter there.
# A sound: "<file> <dB>" the whole piece through (<file>~: as it sounds in a tunnel), "<file> <dB> @<from s>[+<length>]" once. '@name': levels/city/story; '%name': Neo City's own (assets/kits/neo/sound). Beats fall every half second.
FILM0 = 72.5                       # the opening's length: the score's drop is on the picture after it
INTRO = 'tools/video/intro.ogg'    # its sound, mixed: voice, score, bus, rain
LOOK = {'intro': 'eq=gamma=1.12', 'clubFloor': 'eq=gamma=1.1', 'clubLight': 'eq=gamma=1.1'}
def crash(at, *s): return [f"{'' if n.startswith('glass') else 'crash/'}{n} {g} @{'!' if at is None else ''}{(at or 0) + d:.2f}" for n, d, g in s]
def steps(kind, n, g=-15, first=.2, every=.54): return [f'step_{kind}_{i % 4 + 1} {g} @{first + i * every:.2f}+.45' for i in range(n)]
SEA = 'harbor/boat_wash -21'
FX = -6; SOFT = {}                          # dB on all the pieces' sounds, and where another figure holds (the owner: "effect sounds lower")
# The film ends to the club's own music (132 a minute, 72 bars). It comes up out of the black with the two bars before its drop, the drop is
# the first picture of the dance floor, the cuts fall on its bars, and it stops on the first beat of a bar with an echo (film.py ending).
BAR = 240 / 132
CLUB = ('assets/music/afterglow_techno1.ogg', 'club', 44, 2, 8, -5)      # the file, the chapter the drop is on, the drop's bar, bars before it, bars after it, dB
# THE SCORE'S ORDER (2026-12-30; before, its 24 loudest seconds went round and round): the piece has five parts, in bars of 2 s - a calm one (from bar 0), a groove (8), the
# theme (16), a break (32), the theme again, brighter (36), its end (48). (first bar, bars), one after the other from bar 4, which is on the take's first picture;
# a part goes on where its chords allow it (they go round in 16). 'neo': Neo City's own music (neo_music.py) while its lights are on, the theme is back with the sun.
SCORE = [(4, 43),                 # out in space, down past the satellite, the room, the football, the car park, the boat; the break round the power station; the bright theme with the walker
         (32, 4), (16, 8), (20, 4), (40, 5),       # into the tunnel: the break; the theme on the picture he puts his foot down (film.py times: bar 47 of the take); the bright one as he comes over the hill and there is Neo City
         ('neo', 8),              # its night
         (16, 16),                # the sun is back: its airport, the crashes
         (32, 4), (36, 12),       # the break over the coast; the castle and two races
         (16, 8), (8, 8),         # the end of the race; the groove: the night road and the bar
         (16, 16), (40, 8), (48, 4)]                # bowling, the jet's stairs, the lake; the rocket and the parachute; the end under the megalodon
NEO = ('tools/video/neo.ogg', 2.0, -5.4)            # (its first beat is so many seconds into the file; dB)
# THE FILM IS ONE TAKE between the opening and the name (tools/video/one_take.py; its scenes: one_take_cut.py): the clip `take`, cut nowhere. What is heard at
# each place, from .4 s before the camera is there until .4 s before it is at the next; its own sound (cars, the air of the flights) is take.wav.
AT = {
 'space': ('space', 'From space', ['beep -30 @5.2', 'beep -32 @5.75', 'beep -30 @7.9', '@city_air -13 @11.5']),
 'apartment': ('island', 'Island life', ['@city_air -17']),
 'sports': (0, 0, ['party/crowd -24', 'football/03 -14 @1.4', 'tennis/04 -14 @3.37+.4', 'tennis/23 -17 @4.48', 'tennis/00 -8 @4.87', 'tennis/24 -18 @5.28', 'tennis/01 -12 @5.65', 'tennis/23 -19 @5.95', 'tennis/17 -13 @6.37', 'tennis/23 -16 @7.47', 'tennis/01 -8 @7.87+.3']),
 'carPark': ('cars', 'The car park', ['@city_air -15', 'bird_3 -22 @2.2']),
 'boat': ('boat', 'Speedboat', ['harbor/boat_run -9', 'harbor/boat_wash -11']),
 'powerRound': ('power', 'The power station', ['waterfall_loop -29', 'harbor/quay -26']),
 'hike': ('hike', 'Up the volcano', [*steps('crunch', 13, -17, .5), 'bird_7 -20 @3.7']),
 'nightRoad': ('night', 'The night', []),
 'barEve': (0, 0, ['party/crowd -14', SEA]),
 'bowling': (0, 0, ['party/crowd -18', 'party/strike -20 @-.6+2.4', 'party/drop -9 @1.72', 'party/roll -5 @1.74+2.6', 'party/strike -4 @4.33']),
 'boarding': ('morning', 'Boarding', ['@city_air -12', *steps('hard', 6, -18, .8, .5)]),
 'tunThrough': ('tunnel', 'Through the mountain', []),
 'neoHill': ('neo', 'Neo City', ['@morning_air -16']),
 'neoCity': (0, 0, ['%city -11', '%neon -20 @8.6+9', '%passage -9 @10.3+6', 'party/crowd -22 @10.3+5.6']),
 'neoAir': (0, 0, ['@morning_air -18', 'jet_flyby_3 -9 @.3']),
 **{n: (0, 0, crash(None, *q)) for n, q in dict(                    # (each from the moment it hits)
    cStop=[('heavy_3', 0, -3), ('mid_1', .06, -5), ('glass_shatter', .05, -6), ('heavy_6', .55, -8), ('knock_3', 1.05, -10), ('knock_5', 1.4, -13)],
    cHead=[('heavy_1', 0, -1), ('heavy_5', .02, -4), ('glass_shatter', .04, -9), ('mid_4', .35, -8), ('scrape_1', .5, -13), ('light_2', .9, -13)],
    cLamp=[('heavy_4', 0, -3), ('mid_3', .05, -6), ('glass_crack_2', .08, -8), ('knock_2', .8, -8), ('light_5', 1.0, -13)],
    cGate=[('mid_6', 0, -3), ('knock_1', .02, -5), ('knock_4', .45, -11), ('light_7', .7, -13)],
    cDirt=[('mid_5', 0, -5), ('knock_6', .06, -6), ('mid_2', .4, -8), ('light_1', .7, -12), ('knock_3', .9, -11)]).items()},
 'overHarbour': ('coast', 'Over the coast', [SEA, 'harbor/horn -15 @.5']),
 'overIsland': (0, 0, [SEA, 'bird_5 -20 @.6']),
 'overCastle': (0, 0, ['@morning_air -14', 'bird_7 -21 @.8']),
 'dirtRace': ('race', 'Two races', ['party/crowd -26']),
 'riverRace': (0, 0, []),
 'jetLake': ('flight', 'Flight and launch', ['jet_flyby_3 -10 @0']),
 'rocket': (0, 0, ['rocket_roar -6']),
 'chute': (0, 0, ['@morning_air -9', 'bird_5 -22 @2']),
 'mega': ('mega', 'The megalodon', ['mega_dread -8 @.5+2.8', 'mega_heart -8 @1.62', 'mega_heart -6 @2.15', 'mega_heart -5 @2.55', 'mega_heart -4 @2.90', 'mega_rush -4 @1.75+1.6',
          'mega_crash -5 @3.32+1.0', 'crash/heavy_5 -7 @3.38']),                       # it comes, the jaws are round the lens: cut (nothing from inside it)
}
DUCK = {'mega': .12}                                  # how much of the score is left at a place
def hit(T, name, j):
    """When the driven car of a scene hits something, in seconds after the scene's own beginning: the hardest jolt of its track."""
    q = next(s for s in j['seq'] if s['clip'] == name); a = [[float(v) for v in l.split()[1:]] for l in open(f'{T}/{name}.trk') if l.startswith('c ')]; f = {int(r[0]): r[1:4] for r in a}; best = (0, 0)
    for k in range(max(q['first'] + 30, 640 + 30), q['first'] + q['frames'] - 20):      # (crash_cut.py THROW: not the bump of being set down)
        if all(i in f for i in (k - 3, k, k + 3)): u, v, w = f[k - 3], f[k], f[k + 3]; best = max(best, (sum((w[i] - 2 * v[i] + u[i]) ** 2 for i in range(3)), k))
    return (q['start'] + best[1] - q['first'] - q['scene']) / 60
def one_take():
    import json, os
    j = json.load(open(os.environ.get('TAKE', 'build/trshot/video/take') + '/take.json')); q = [(s['clip'], s['scene'] / 60) for s in j['seq'] if 'scene' in s]; out = []; end = j['frames'] / 60
    begin = [0.0] + [t - .4 for _, t in q[1:]] + [end]
    for (name, t), a, b in zip(q, begin, begin[1:]):
        c, title, snd = AT[name]
        if any('@!' in x for x in snd): h = hit(os.environ.get('TAKE', 'build/trshot/video/take'), name, j) + t - a; snd = [x.split('@!')[0] + f"@{max(h + float(x.split('@!')[1]), 0):.2f}" if '@!' in x else x for x in snd]
        if c: out.append(('#', c, title, t - a))
        out.append(('take', round(a * 60) / 60, round(b * 60) / 60 - round(a * 60) / 60, *(['+take -2'] if not out[1:] else []), *snd))
    return out, {round(a * 60) / 60: DUCK[n] for (n, _), a in zip(q, begin) if n in DUCK}
TAKE, DUCK = one_take()                               # (DUCK: from where in the take)
CUT = [
 ('intro', 0, 72.5),
 *TAKE,
 ('logo', 0, 2 * BAR),                                                         # out of the black the name
 ('#', 'club', 'The club'),
 ('clubFloor', 19.8, 3 * BAR, 'party/crowd -16'),
 ('clubLight', 6.0, 3 * BAR, 'party/crowd -16'),
 ('title', 0, 2 * BAR + 1.6),
]
