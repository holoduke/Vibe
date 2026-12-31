# The trailer, cut and mixed: docs/video/trailer.mp4 and its poster (2026-12-25; docs/systems/build-and-release.md "The trailer").
#   python tools/video/film.py sheet      two pictures of every piece (build/trshot/video/cut.jpg): is each what it should be
#   python tools/video/film.py sound      the sound alone (build/trshot/video/mix.wav)
#   python tools/video/film.py film       sound and picture, two passes, each file under GitHub's 100 MiB: trailer_av1.mp4 (1080p, what the page plays first) and
#                                         trailer.mp4 (H.264, 720p: for who cannot play the other; at this length and pace 1080p in H.264 falls to blocks:
#                                         VMAF 48 against 59 at 720p and 71 of AV1 at 1080p, all of the same size)
#   python tools/video/film.py dips [<film>]   where the picture goes dark for less than a second and lights up again (the take, before it is cut): each has to have a
#                                         reason one sees (a fade, a lamp gone by), and none may go to black on the way from one place to another
#   python tools/video/film.py flashes [<film>]   what is before the lens for a picture or a few (a tree flown through): a picture unlike the one before and the one
#                                         after it, which are alike. The strongest forty: look at each over 12 (a flame, a gate, a window gone through are what they are)
#   python tools/video/film.py times      where the chapters begin
# The clips are tools/video/capture.sh's of tools/video/shots.txt, and the one take between them (tools/video/one_take.py). Every shot plays at the speed it was recorded.
# Needs numpy, scipy, ffmpeg. The score (music.mp3, 120 a minute) is not in the repository: VIDEO_MUSIC=<file>.
import os, subprocess, sys
import numpy as np

W = 'build/trshot/video/'; C = W + 'clips/'; SR = 48000
MUSIC = os.environ.get('VIDEO_MUSIC', '../quake-like/build/trshot/video/music.mp3')
CARDS = ('logo', 'title')      # (still pictures: cards.py; each once in the film)
LIMIT = 103_000_000

exec(open('tools/video/cut.py', encoding='utf8').read())      # CUT: the pieces and their sounds; INTRO; CLUB, the club's music

def ff(*a): subprocess.run(['ffmpeg', '-nostdin', '-hide_banner', '-v', 'error', '-y', *map(str, a)], check=True)
_c = {}
def load(p):
    if p not in _c:
        r = subprocess.run(['ffmpeg', '-nostdin', '-v', 'error', '-i', p, '-ac', '2', '-ar', str(SR), '-f', 'f32le', '-'], capture_output=True, check=True)
        _c[p] = np.frombuffer(r.stdout, np.float32).reshape(-1, 2).astype(np.float64)
    return _c[p]
def find(n):
    if n[0] == '@': return f'levels/city/story/{n[1:]}.ogg'
    if n[0] == '%': return f'assets/kits/neo/sound/{n[1:]}.ogg'
    for e in ('', '.wav', '.ogg', '.mp3'):
        if os.path.isfile(f'assets/sounds/{n}{e}'): return f'assets/sounds/{n}{e}'
    raise SystemExit('no sound ' + n)

def pieces():
    t = 0.0
    for name, at, n, *snd in CUT:
        if name == '#': yield ('#', t + (snd[0] if snd else 0), at, n, []); continue
        yield (name, t, at, n, snd); t += n
def total(): return sum(p[2] for p in CUT if p[0] != '#')

def put(out, x, t, gain, fi=.01, fo=.05):
    i = int(round(t * SR)); x = x[max(-i, 0):]; i = max(i, 0); x = x[:max(len(out) - i, 0)].copy()
    if not len(x): return
    a, b = min(int(fi * SR), len(x)), min(int(fo * SR), len(x))
    if a: x[:a] *= np.linspace(0, 1, a)[:, None]
    if b: x[-b:] *= np.linspace(1, 0, b)[:, None]
    out[i:i + len(x)] += x * 10 ** (gain / 20)

def echo(n):
    # A sound between a tunnel's walls: itself, and the noise of its thousand echoes dying away over two seconds, the high ones first.
    if n + '~' not in _c:
        from scipy.signal import butter, fftconvolve, sosfilt
        x = load(find(n)); x = np.tile(x, (int(8 * SR // len(x)) + 1, 1))[:8 * SR]; t = np.arange(int(2.2 * SR)) / SR; r = np.random.default_rng(5)
        h = r.standard_normal((len(t), 2)) * (np.exp(-t / .55) * np.minimum(1, t / .012))[:, None]
        h = .5 * h * np.exp(-t / .12)[:, None] + sosfilt(butter(2, (140, 2600), 'band', fs=SR, output='sos'), h, axis=0); h /= np.sqrt((h ** 2).sum(0))
        y = .55 * x + .75 * np.stack([fftconvolve(x[:, c], h[:, c])[:len(x)] for c in (0, 1)], 1); _c[n + '~'] = y[int(1.5 * SR):]      # (from where the echoes are there)
    return _c[n + '~']

def ending(x, beat):
    # Music that stops ON a beat: `x` to that beat, the beat itself struck once more, and its echo dying away over a beat's time each.
    n = int(beat * SR); hit = x[-n:].copy()      # (the caller hands one beat more than is played through)
    hit *= np.minimum(1, np.linspace(1, 0, n) * 2.2)[:, None]
    from scipy.signal import butter, sosfilt
    out = np.zeros((len(x) + 5 * n, 2)); out[:len(x) - n] = x[:-n]
    for k, g in enumerate((1, .34, .17, .08, .035)):
        i = len(x) - n + k * n; out[i:i + n] += g * (hit if not k else sosfilt(butter(2, (350, 5200 / k), 'band', fs=SR, output='sos'), hit, axis=0))
    return out

def sound():
    # A piece's sounds: "name level" runs the whole piece (looped, blending over the cuts); "name level @from[+length]" once.
    N = int(round(total() * SR)); out = np.zeros((N, 2)); start = {}
    for name, t, at, n, snd in pieces():
        if name == '#': start[at] = t; continue
        for s in snd:
            w = s.split()
            if s[0] == '=':      # (a planned take's own sound, drive_sound.py: the same seconds of it)
                x = load(f'{C}{w[0][1:]}.wav'); a = max(at - .15, 0); put(out, x[int(a * SR):int((at + n + .15) * SR)], t - (at - a), float(w[1]), .15, .3); continue
            if s[0] == '+': put(out, load(f'{C}{w[0][1:]}.wav'), t - at, float(w[1])); continue      # (the whole of it from there on, whatever pieces it is shown in)
            x = echo(w[0][:-1]) if w[0].endswith('~') else load(find(w[0])); g = float(w[1]) + SOFT.get(name, FX)
            if len(w) > 2:
                f, _, l = w[2][1:].partition('+'); put(out, x[:int(float(l) * SR)] if l else x, t + float(f), g, .003, .25 if l else .02)
            else:
                k = int((n + .3) * SR); y = np.tile(x, (k // len(x) + 1, 1))[:k]; put(out, y, t - .15, g, .3, .3)
    intro = load(INTRO)[:int(FILM0 * SR)]; f = int(.2 * SR); intro = intro.copy(); intro[-f:] *= np.linspace(1, 0, f)[:, None]
    out[:len(intro)] += intro
    # The score: its bar 4 (at 9.23 s) falls on the first picture of the take; from there its parts in the order of cut.py SCORE.
    m = load(MUSIC); x = int(.06 * SR); at = lambda bar: int((1.23 + 2 * bar) * SR)
    song, chapter, drop, lead, after, level = CLUB; bar = BAR * SR; club = start[chapter]; end = club - lead * BAR
    need = int((end - FILM0 + 9.23 + 1) * SR); score = np.zeros((need, 2)); score[:at(4)] = m[:at(4)]; bar4 = 4; r = np.linspace(0, 1, x)[:, None]; was = 4
    for first, bars in SCORE:      # (one part goes over into the next in the .06 s before the beat)
        i, j = at(bar4), min(at(bar4 + bars), need); neo = first == 'neo'
        if first != was: score[i - x:i] *= 1 - r; score[i - x:i] += 0 if neo else m[at(first) - x:at(first)] * r
        if neo: put(out, load(NEO[0]), FILM0 - 9.23 + i / SR - NEO[1], NEO[2])
        else: y = m[at(first):at(first) + j - i]; score[i:i + len(y)] = y
        bar4 += bars; was = None if neo else first + bars
    env = np.ones(need)      # (cut.py DUCK: it sinks under some pieces and is back with the next)
    for name, t, at, n, _ in pieces():
        if name == 'take' and at in DUCK: late, left = DUCK[at]; i = int((t - FILM0 + 9.23) * SR); env[i + int(late * SR):i + int(n * SR)] = left
    r = int(.4 * SR); c = np.cumsum(np.concatenate([np.ones(r), env])); score = score[:need] * ((c[r:] - c[:-r]) / r)[:need, None]
    score = score[:int((end - FILM0 + 9.23) * SR)]; put(out, score, FILM0 - 9.23, -3.3, 9.0, .06)
    k = load(song); k = k[int((drop - lead) * bar):int((drop + after) * bar + bar / 4)]; put(out, ending(k, BAR / 4), end, level, .02, .5)
    # A soft ceiling: what is over it is bent, not cut.
    p = np.abs(out); lim = .72; over = p > lim
    out[over] = np.sign(out[over]) * (lim + (.87 - lim) * np.tanh((p[over] - lim) / (.87 - lim)))
    from scipy.io import wavfile
    wavfile.write(W + 'mix.wav', SR, out.astype(np.float32))
    r = subprocess.run(['ffmpeg', '-nostdin', '-hide_banner', '-i', W + 'mix.wav', '-af', 'ebur128=peak=true', '-f', 'null', '-'], capture_output=True, text=True).stderr
    print('\n'.join(l.strip() for l in r.splitlines()[-14:] if any(q in l for q in ('I:', 'LRA:', 'Peak:'))))

def film():
    seg = [p for p in pieces() if p[0] != '#']; names = list(dict.fromkeys(p[0] for p in seg if p[0] not in CARDS))
    inp = [q for n in names for q in ('-i', f'{C}{n}.mp4')] + [q for n in CARDS for q in ('-loop', '1', '-r', '60', '-t', '6', '-i', f'tools/video/{n}.png')]
    g = []; use = {n: sum(p[0] == n for p in seg) for n in names}; seen = dict.fromkeys(names, 0)
    for i, n in enumerate(names): g.append(f'[{i}:v]split={use[n]}' + ''.join(f'[{n}_{k}]' for k in range(use[n])))
    for j, (n, t, at, l, _) in enumerate(seg):
        a = round(at * 60); b = a + round((t + l) * 60) - round(t * 60); src = f'[{len(names) + CARDS.index(n)}:v]' if n in CARDS else f'[{n}_{seen[n]}]'
        if n not in CARDS: seen[n] += 1
        fx = ',fade=t=in:st=0:d=0.5' if j == 0 else ''
        if n in CARDS: fx = f',fade=t=in:st=0:d=0.35,fade=t=out:st={l - .8}:d=0.75'
        look = ',' + LOOK.get(n, '') if LOOK.get(n) else ''
        g.append(f'{src}trim=start_frame={a}:end_frame={b},setpts=PTS-STARTPTS,fps=60,scale=1920:1080,format=yuv420p,setsar=1{look}{fx}[s{j}]')
    g.append(''.join(f'[s{j}]' for j in range(len(seg))) + f'concat=n={len(seg)}:v=1[v]')
    open(W + 'film.graph', 'w').write(';\n'.join(g))
    kb = int((LIMIT * 8 / total() / 1000 - 164) * .985); n = len(names) + len(CARDS); bt = ['-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709']
    # (the cut once, all but lossless: both are made from it, two passes each)
    ff(*inp, '-/filter_complex', W + 'film.graph', '-map', '[v]', '-c:v', 'libx264', '-preset', 'ultrafast', '-qp', '10', *bt, '-r', '60', W + 'master.mp4')
    def make(out, *enc):
        for k in (1, 2):
            snd = ['-an', '-f', 'null', '-'] if k == 1 else ['-map', '0:v', '-map', '1:a', '-c:a', 'aac', '-b:a', '160k', '-movflags', '+faststart', out]
            ff('-i', W + 'master.mp4', '-i', W + 'mix.wav', *enc, '-b:v', f'{kb}k', *bt, '-r', '60', '-passlogfile', out + '.pass', '-pass', k, *snd)
        print(out, os.path.getsize(out), 'bytes,', kb, 'kbit/s,', total(), 's')
    make(W + 'trailer_av1.mp4', '-pix_fmt', 'yuv420p10le', '-c:v', 'libsvtav1', '-preset', '3', '-g', '300', '-svtav1-params', 'tune=0')
    make(W + 'trailer.mp4', '-vf', 'scale=1280:720:flags=lanczos', '-pix_fmt', 'yuv420p', '-c:v', 'libx264', '-preset', 'slower', '-profile:v', 'high', '-maxrate', '9000k', '-bufsize', '18M')

def flashes(film=C + 'take.mp4', least=8.0):
    w, h = 96, 54; r = subprocess.run(['ffmpeg', '-nostdin', '-v', 'error', '-i', film, '-vf', f'scale={w}:{h}:flags=area', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], capture_output=True, check=True).stdout
    f = np.frombuffer(r, np.uint8).reshape(-1, h * w * 3).astype(np.int16); S = np.zeros(len(f)); L = []
    for k in (1, 2, 3, 5, 7):
        a, b, c = np.abs(f[k:-k] - f[:-2 * k]), np.abs(f[k:-k] - f[2 * k:]), np.abs(f[2 * k:] - f[:-2 * k]); S[k:-k] = np.maximum(S[k:-k], np.maximum(np.minimum(a, b) - c, 0).mean(1))
    while S.max() > least and len(L) < 40: i = int(S.argmax()); L.append((i, S[i])); S[max(0, i - 30):i + 30] = 0
    for i, s in sorted(L): print(f'{int(i / 3600)}:{i / 60 % 60:05.2f} (picture {i}) {s:.1f}')

def sheet():
    seg = [p for p in pieces() if p[0] not in ('#', *CARDS, 'intro')]; os.makedirs(W + 'cut', exist_ok=True)
    from concurrent.futures import ThreadPoolExecutor
    def one(k):
        j, e = divmod(k, 2); n, t, at, l, _ = seg[j]; o = f'{W}cut/{k:03d}.jpg'
        if os.path.exists(o): os.remove(o)
        if os.path.exists(f'{C}{n}.mp4'): ff('-ss', at + (l - .1 if e else .02), '-i', f'{C}{n}.mp4', '-frames:v', '1', '-vf', f"scale=384:-1,drawtext=fontfile='C\\:/Windows/Fonts/arial.ttf':text='{n} {t:.1f}':fontcolor=yellow:fontsize=20:x=5:y=4", o)
    with ThreadPoolExecutor(6) as p: list(p.map(one, range(2 * len(seg))))
    from PIL import Image
    s = Image.new('RGB', (384 * 6, 216 * ((2 * len(seg) + 5) // 6)))
    for k in range(2 * len(seg)):
        if os.path.exists(o := f'{W}cut/{k:03d}.jpg'): s.paste(Image.open(o), (k % 6 * 384, k // 6 * 216))
    s.save(W + 'cut.jpg', quality=85)

def times():
    for name, t, at, n, _ in pieces():
        if name == '#': print(f'{int(t // 60)}:{t % 60:04.1f}  t={t:g}  {at}')
    print('total', total())

def dips(film=C + 'take.mp4', ratio=.8, near=60):
    v = np.frombuffer(subprocess.run(['ffmpeg', '-nostdin', '-v', 'error', '-i', film, '-vf', 'scale=160:90:flags=area,format=gray', '-f', 'rawvideo', '-'], capture_output=True).stdout, np.uint8).reshape(-1, 90 * 160).mean(1)
    low = [i for i in range(1, len(v) - 1) if v[i] < min(v[max(0, i - near):i].max(), v[i + 1:i + 1 + near].max()) * ratio - 1]; runs = np.split(low, np.where(np.diff(low) > 5)[0] + 1) if low else []
    for r in runs: k = r[np.argmin(v[r])]; print(f"{int(k / 3600)}:{k / 60 % 60:05.2f} (picture {k}) {v[k]:.0f} between {v[max(0, k - near):k].max():.0f} and {v[k + 1:k + 1 + near].max():.0f}, {len(r) / 60:.2f} s")
{'sheet': sheet, 'sound': sound, 'film': lambda: (sound(), film()), 'times': times, 'dips': lambda: dips(*sys.argv[2:3]), 'flashes': lambda: flashes(*sys.argv[2:3])}[sys.argv[1] if len(sys.argv) > 1 else 'times']()
