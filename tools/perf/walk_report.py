# HOW THE PEOPLE WALK, in numbers: reads what VIBE_DUMP_WALK=<file.csv> wrote (vk_engine/npc_walk_trace.h).
#   python tools/perf/walk_report.py <file.csv> [more.csv ...]      (needs numpy)
# One line per file; the lower the better, but for the walkers' count and pace:
#   slide    cm/s the foot that bears the weight moves over the ground, in the stillest 0.2 s of a step (median, worst tenth)
#   wobble   how often a minute a walker's heading swings one way and back (turns of over 3 degrees)
#   crab     degrees between where he faces and where he goes (median, worst tenth)
#   stops    how often a minute somebody who walks stands still for under 2 s and walks on
#   surge    how often a minute his pace drops by a third and comes back
#   track    of the people whose way lies within 1.2 m of a walker's own, the same way: the share within 12 cm of his very line
#            (everybody on rails: 100 %; lines of their own on a footway 1.5 m wide: some 15 - 25 %)
#   bob      cm the hips go up and down within a step (a person: 3 - 5)
import sys, math
import numpy as np

def runs(mask):
    d = np.diff(np.concatenate(([0], mask.astype(int), [0])))
    return zip(np.where(d == 1)[0], np.where(d == -1)[0])

def report(path):
    rows = [l.rstrip("\n").split(",") for l in open(path)][1:]
    who = {}
    for r in rows:
        if len(r) == 19: who.setdefault(int(r[1]), []).append(r)
    slide, crab, bob, wob, stops, surge, minutes, pace, lines = [], [], [], 0, 0, 0, 0.0, [], []
    worst = []
    for pid, rr in who.items():
        a = np.array([[float(x) for k, x in enumerate(r) if k != 9] for r in rr])
        clips = [r[9] for r in rr]
        cut = np.where((np.diff(a[:, 0]) > 0.2) | (np.hypot(np.diff(a[:, 2]), np.diff(a[:, 4])) > 1.0))[0] + 1
        for seg in np.split(np.arange(len(a)), cut):
            s = a[seg]
            if len(s) < 60 or s[-1, 0] - s[0, 0] < 2.0: continue
            t = s[:, 0]; tt = np.arange(t[0], t[-1], 1 / 60.0)
            g = lambda k: np.interp(tt, t, s[:, k])
            x, z, sp = g(2), g(4), g(6)
            yaw = np.interp(tt, t, np.unwrap(s[:, 5]))
            k = np.ones(13) / 13
            sm = lambda q: np.convolve(np.pad(q, 6, mode="edge"), k, mode="valid")
            vx, vz = np.gradient(sm(x), 1 / 60.0), np.gradient(sm(z), 1 / 60.0)
            v = np.hypot(vx, vz)
            walk = (v > 0.5) & (v < 2.2)
            if walk.sum() < 60: continue
            minutes += walk.sum() / 3600.0; pace.append(np.median(v[walk]))
            off = np.degrees(np.abs((np.arctan2(vx, -vz) - yaw + math.pi) % (2 * math.pi) - math.pi))
            crab += list(off[walk][::6])
            for f in (8, 11):          # (without the clip column: the left foot is 9..11, the right 12..14)
                fx, fy, fz = g(f + 1), g(f + 2), g(f + 3)
                fv = np.hypot(np.gradient(fx, 1 / 60.0), np.gradient(fz, 1 / 60.0))
                if s[0, 8] > 1: continue
                w = 12                              # (0.2 s)
                far = np.hypot(fx[w:] - fx[:-w], fz[w:] - fz[:-w]) / 0.2 * 100
                i = 0
                while i + 60 < len(far):            # (a stride a second: each foot stands once in it)
                    if walk[i:i + 60].all():
                        m = far[i:i + 60].min()
                        slide.append(m); worst.append((m, pid, tt[i], clips[seg[min(len(seg) - 1, np.searchsorted(t, tt[i]))]]))
                    i += 60
            hy = g(16)
            for b, e in runs(walk):
                n = 36 if s[0, 8] <= 1 else 10 ** 9
                for i in range(b, e - n, n): bob.append((hy[i:i + n].max() - hy[i:i + n].min()) * 100)
                # the heading: swings one way and back
                y = np.degrees(sm(yaw[b:e])) if e - b > 13 else np.array([])
                if len(y):
                    ext, last, d = [y[0]], y[0], 0
                    hi = lo = y[0]
                    for q in y:
                        if d >= 0 and q < hi - 3: 
                            if d > 0: wob += 1
                            d = -1; lo = q
                        elif d <= 0 and q > lo + 3:
                            if d < 0: wob += 1
                            d = 1; hi = q
                        hi = max(hi, q) if d >= 0 else hi; lo = min(lo, q) if d <= 0 else lo
            for b, e in runs(v < 0.12):
                if 6 <= e - b < 120 and b > 30 and e < len(v) - 30 and v[max(0, b - 45)] > 0.6 and v[min(len(v) - 1, e + 60)] > 0.6: stops += 1
            med = np.median(v[walk])
            for b, e in runs(v < 0.67 * med):
                if 6 <= e - b < 150 and v[b:e].min() > 0.12 and b > 30 and e < len(v) - 30: surge += 1
            w = np.where(walk)[0][::12]
            lines.append((pid, np.stack([x[w], z[w], vx[w] / v[w], vz[w] / v[w]], 1)))
    same = tot = 0
    for i, (p, a) in enumerate(lines):
        for q, b in lines:
            if q == p or q % 1000000 == p % 1000000 or q < 1000000 or p < 1000000: continue
            a2 = a[::3]
            d = np.hypot(a2[:, None, 0] - b[None, :, 0], a2[:, None, 1] - b[None, :, 1])
            al = a2[:, None, 2] * b[None, :, 2] + a2[:, None, 3] * b[None, :, 3]
            d = np.where(al > 0.9, d, 1e9)
            j = d.argmin(1); near = d[np.arange(len(a2)), j] < 1.3
            if not near.any(): continue
            dx, dz = b[j, 0] - a2[:, 0], b[j, 1] - a2[:, 1]
            lat = np.abs(-dx * a2[:, 3] + dz * a2[:, 2])[near]
            tot += (lat < 1.2).sum(); same += (lat < 0.12).sum()
    if not minutes: print(path, "nobody walked"); return
    p = lambda q, n: np.percentile(q, n) if len(q) else float("nan")
    print(f"{path}: {len(lines)} walks, {minutes:.1f} min, pace {np.median(pace):.2f} m/s | slide {p(slide,50):.1f} ({p(slide,90):.1f}) cm/s | wobble {wob/minutes:.1f} | crab {p(crab,50):.1f} ({p(crab,90):.1f}) deg"
          f" | stops {stops/minutes:.2f} | surge {surge/minutes:.2f} | track {100*same/max(tot,1):.0f} % | bob {p(bob,50):.1f} cm")
    if len(sys.argv) == 2:
        by = {}
        for m, pid, tm, c in worst: by.setdefault(c, []).append(m)
        for c, q in sorted(by.items(), key=lambda x: -len(x[1])): print(f"   {c}: {len(q)} steps, slide {np.median(q):.1f} ({np.percentile(q, 90):.1f}) cm/s")
        for m, pid, tm, c in sorted(worst, reverse=True)[:8]: print(f"   slides most: person {pid} at {tm:.1f} s: {m:.0f} cm/s, clip {c}")

for f in sys.argv[1:]: report(f)
