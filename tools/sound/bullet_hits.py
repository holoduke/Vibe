"""The bullet hit sounds (assets/sounds/impact_reports): python bullet_hits.py <folder with the takes> <out folder>
Takes are <kind>_<take>.wav, 2 s, generated from text (their descriptions: PROMPT). Each hit is cut out at its own
start, so it is heard the moment the bullet lands, cleaned below 45 Hz, faded and brought to one level per 80 ms.
The ricochets are made here: a tumbling bullet's buzz that falls in pitch as it flies off."""
import os, struct, sys, wave
import numpy as np
RATE, EACH = 48000, 5
# How the takes were asked for: "One single bullet hitting <..>, close microphone: <..>. Dry recording", not wanted: gunshot, reverb, voice.
PROMPT = dict(earth='packed dry soil: a slap, a dull thump, clods falling', metal='a thick steel plate: a hard crack, a short clang',
 plastic='hard plastic: a brittle snap, pieces rattle', stone='solid rock: a very sharp crack, chips clatter', wood='a thick beam: a woody knock, splinters',
 concrete='a wall: a sharp crack, crumbs trickle down', sand='dry sand: a muffled thwack, a hiss of grains', glass='a pane: a glassy crack, a short tinkle',
 asphalt='a road: a gritty crack, gravel skitters', water='a lake: a slap, a short plunge, drops', flesh='a clothed torso: a dense smack, a heavy thump',
 head='a melon and a coconut shell: a hollow crack', vest='a plate carrier: a tight clack under fabric', panel='a car door: a tinny punch, a hollow panel',
 tyre='a tyre: a rubbery thwack, a burst of air')
# kind: longest length (s), then (take, start in ms, length in ms or 0, pitch)
PICK = [
 ('earth',    .80, [(0,149,0,1),(1,1,0,1),(2,123,0,1),(3,346,147,1),(3,501,0,1.06)]),
 ('metal',    .90, [(1,421,0,1),(2,151,0,1),(0,1203,797,1),(2,151,0,.87),(1,421,0,1.11)]),
 ('plastic',  .60, [(0,532,0,1),(1,119,0,1),(3,336,0,1),(0,1800,200,1),(2,1800,200,1)]),
 ('stone',    .90, [(0,5,0,1),(1,414,0,1),(2,4,0,1),(3,10,0,1),(2,4,0,.88)]),
 ('wood',     .70, [(0,1062,0,1),(1,589,0,1),(2,756,0,1),(3,82,0,1),(3,1664,336,1)]),
 ('concrete', .90, [(0,1046,0,1),(1,24,0,1),(2,286,0,1),(3,28,0,1),(2,286,0,.89)]),
 ('sand',     .70, [(0,681,0,1),(1,12,0,1),(2,218,0,1),(3,181,0,1),(1,12,0,1.12)]),
 ('glass',    .80, [(0,505,0,1),(1,876,0,1),(2,1653,347,1),(3,175,401,1),(3,584,0,1)]),
 ('asphalt',  .90, [(0,24,0,1),(1,837,0,1),(2,286,0,1),(3,0,0,1),(1,837,0,1.12)]),
 ('water',    .90, [(1,134,0,1),(3,246,0,1),(0,273,0,1),(1,134,0,.88),(3,246,0,1.1)]),
 ('flesh',    .35, [(0,114,0,1),(1,959,0,1),(2,669,0,1),(2,1732,268,1),(3,1842,158,1)]),
 ('head',     .40, [(0,2,0,1),(1,1493,0,1),(2,1830,170,1),(3,11,0,1),(1,1493,0,.88)]),
 ('vest',     .35, [(0,40,0,1),(1,189,0,1),(2,380,0,1),(3,762,0,1),(1,189,0,.88)]),
 ('panel',    .70, [(0,244,0,1),(1,691,0,1),(3,624,0,1),(1,691,0,.87),(3,624,0,1.13)]),
 ('ricochet', .95, []),
 ('tyre',     .60, [(0,719,0,1),(1,1082,0,1),(2,1693,307,1),(3,274,0,1),(1,1082,0,.88)]),
]
def read(path):
    b = open(path, 'rb').read(); i = 12
    while i < len(b) - 8:
        k, n = b[i:i+4], struct.unpack('<I', b[i+4:i+8])[0]; d = b[i+8:i+8+n]
        if k == b'fmt ':
            t, ch, rate, _, _, bits = struct.unpack('<HHIIHH', d[:16])
            if t == 65534: t = struct.unpack('<H', d[24:26])[0]
        if k == b'data':
            if t == 3: a = np.frombuffer(d[:len(d)//4*4], np.float32).astype(float)
            elif bits == 16: a = np.frombuffer(d[:len(d)//2*2], np.int16) / 32768.
            else:
                x = np.frombuffer(d[:len(d)//3*3], np.uint8).reshape(-1, 3).astype(np.int64)
                a = x[:,0] + 256*x[:,1] + 65536*x[:,2]; a = np.where(a >= 1 << 23, a - (1 << 24), a) / float(1 << 23)
            assert rate == RATE, path
            return a[:len(a)//ch*ch].reshape(-1, ch).mean(1)
        i += 8 + n + (n & 1)
def band(a, lo, hi):
    n = 2*len(a); f = np.fft.rfftfreq(n, 1/RATE); g = f**4/(f**4 + lo**4)
    if hi: g = g/(1 + (f/hi)**6)
    return np.fft.irfft(np.fft.rfft(a, n)*g)[:len(a)]
def strike(a, start, length, pitch):
    x = a[max(0, int((start - 1)*RATE/1000)):int((start + length)*RATE/1000)]
    if pitch != 1: x = np.interp(np.arange(0, len(x) - 1, pitch), np.arange(len(x)), x)
    x = x.copy(); x[:24] *= np.linspace(0, 1, 24)
    n = min(len(x)//2, int(.16*RATE)); x[-n:] *= np.cos(np.linspace(0, np.pi/2, n))**2
    return x
def ricochet(seed):
    r = np.random.default_rng(seed); s = r.uniform(.6, .95); t = np.arange(int(s*RATE))/RATE
    f = r.uniform(900, 1300) + r.uniform(1500, 2400)*np.exp(-t/r.uniform(.16, .30))      # falls as it slows and flies off
    ph = 2*np.pi*np.cumsum(f*(1 + .004*np.sin(2*np.pi*r.uniform(23, 37)*t)))/RATE
    tumble = 2*np.pi*np.cumsum(r.uniform(70, 115)*np.exp(-t/1.4))/RATE
    beat = .45 + .55*(.5 + .5*np.sin(tumble))**2
    air = band(r.standard_normal(len(t)), 1400, 6500); air /= np.abs(air).max()
    tone = np.sin(ph) + .38*np.sin(2*ph + .7) + .16*np.sin(3*ph + 1.9)
    env = np.minimum(1, t/.012)*np.exp(-t/r.uniform(.17, .27))
    x = (tone*beat*.62 + air*beat*.75)*env
    n = int(.1*RATE); x[-n:] *= np.cos(np.linspace(0, np.pi/2, n))**2
    return x
def main(src, out):
    os.makedirs(out, exist_ok=True)
    for k, (name, longest, picks) in enumerate(PICK):
        takes = {v: band(read(f'{src}/{k:02d}_{v}.wav'), 45., 0) for v in {p[0] for p in picks}}
        for v in range(EACH):
            if picks: take, start, length, pitch = picks[v]; x = strike(takes[take], start, length or longest*1000, pitch)
            else: x = ricochet(700 + v)
            n = int(.08*RATE); x = x*(.17/np.sqrt((x[:n]**2).mean()))
            knee = .7; y = np.abs(x); x = np.sign(x)*np.where(y > knee, knee + (.97 - knee)*np.tanh((y - knee)/(.97 - knee)), y)
            loud = np.flatnonzero(np.abs(x) > .0012); x = x[:loud[-1] + 1]
            with wave.open(f'{out}/{k*EACH + v}.wav', 'wb') as w:
                w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE); w.writeframes((x*32767).astype('<i2').tobytes())
            f = np.abs(np.fft.rfft(x))**2; q = np.fft.rfftfreq(len(x), 1/RATE)
            print(f'{k*EACH+v:3d} {name:9s} {len(x)/RATE*1000:4.0f} ms  peak {np.abs(x).max():.2f} at {np.abs(x).argmax()/RATE*1000:5.1f} ms  centre {(f*q).sum()/f.sum():5.0f} Hz')
if __name__ == '__main__': main(sys.argv[1], sys.argv[2])
