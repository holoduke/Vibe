// Bakes the long mountain range west of the volcano (levels/city/world/range.vgeo): a chain 130 km long, parallel to the coast.
// Procedural, no random seed from the machine: the land is lifted along a wandering main divide with lower chains beside it, and
// rivers cut it down while it rises (the stream power law, solved downstream to upstream), so valleys, spurs, saddles and
// peaks hang together as they do in nature. Run make_range.ps1 from any directory. Coordinates: src/engine/range.h.
using System;
using System.IO;
using System.IO.Compression;
using System.Threading.Tasks;
using System.Drawing;
using System.Drawing.Imaging;

public static class Range
{
    const int W = 4096, H = 512;              // along the chain (south), across it (from the east side to the west)
    public static double KK = .021, UU = 4.8;   // how fast the rivers cut, how fast the land rises (m a step)
    const double Cell = 32, Peak = 985;       // m a sample; the highest summit over the plain (m)
    static double Sat(double t) { return Math.Max(0, Math.Min(1, t)); }
    static double Ease(double t) { t = Sat(t); return t*t*(3-2*t); }
    static double Mix(double a, double b, double t) { return a+(b-a)*t; }
    static double Hash(int x, int y, int seed) {
        unchecked {
            uint a = (uint)(x*17431 + y*47057 + seed*110831);
            a ^= a>>16; a *= 0x7feb352d; a ^= a>>15; a *= 0x846ca68b; a ^= a>>16;
            return a/4294967296.0;
        }
    }
    static double Noise(double x, double y, int seed) {
        int i = (int)Math.Floor(x), j = (int)Math.Floor(y);
        double u = Ease(x-i), v = Ease(y-j);
        return Mix(Mix(Hash(i,j,seed), Hash(i+1,j,seed), u), Mix(Hash(i,j+1,seed), Hash(i+1,j+1,seed), u), v);
    }
    static double Fbm(double x, double y, int seed, int n) {
        double s = 0, a = .5, t = 0;
        for (int k = 0; k < n; ++k) { s += a*Noise(x, y, seed+k); t += a; a *= .5; double q = x*.8-y*.6; y = (x*.6+y*.8)*2.03+7.7; x = q*2.03+3.1; }
        return s/t;
    }
    static double Bell(double d) { return Math.Exp(-d*d); }

    // How fast the ground rises at (s along, c across), m. 0 at the map's edges: the range ends there.
    static double Uplift(double s, double c) {
        double L = W*Cell, B = H*Cell;
        double wander = 1900*(Fbm(s/21000, .5, 11, 3)-.5)*2;
        double main = B*.41 + wander;
        double wide = 2100 + 800*(Noise(s/17000, 3.5, 21)-.5)*2;
        // the crest rises and sinks along the chain: high massifs, and saddles between them
        double crest = .96 + .52*(Fbm(s/13000, 8.5, 31, 3)-.5)*2;
        double u = crest*Bell((c-main)/wide);
        // a front range toward the sea and one behind, broken into pieces
        double f = main-3300-600*(Noise(s/9000, 1.5, 41)-.5)*2, b = main+3900+800*(Noise(s/11000, 2.5, 51)-.5)*2;
        u += .50*Ease((Noise(s/8000, 4.5, 61)-.22)/.45)*Bell((c-f)/1250);
        u += .46*Ease((Noise(s/9000, 5.5, 71)-.25)/.45)*Bell((c-b)/1500);
        u *= .50+1.0*Fbm(s/5200, c/3600, 81, 5);          // (massifs a few km across: the rivers go round them)
        double end = Ease(s/16000)*Ease((L-s)/16000), side = Ease(c/2300)*Ease((B-c)/2300);
        return Math.Max(0, u)*end*side;
    }

    // The surface with its hollows filled to the lowest way out, a hair of slope on every pool (priority flood, buckets of 0.25 m).
    static float[] Fill(float[] h, int w, int d) {
        int n = w*d; float[] f = new float[n]; bool[] seen = new bool[n];
        const float bin = .25f; int bins = 16000;
        int[] head = new int[bins], next = new int[n];
        for (int i = 0; i < bins; ++i) head[i] = -1;
        Action<int> put = i => { int b = Math.Max(0, Math.Min(bins-1, (int)(f[i]/bin))); next[i] = head[b]; head[b] = i; };
        for (int y = 0; y < d; ++y) for (int x = 0; x < w; ++x) if (x == 0 || y == 0 || x == w-1 || y == d-1) { int i = y*w+x; seen[i] = true; f[i] = h[i]; put(i); }
        for (int b = 0; b < bins;) {
            int i = head[b]; if (i < 0) { ++b; continue; }
            head[b] = next[i];
            int x0 = i%w, y0 = i/w;
            for (int y = Math.Max(0,y0-1); y <= Math.Min(d-1,y0+1); ++y) for (int x = Math.Max(0,x0-1); x <= Math.Min(w-1,x0+1); ++x) {
                int j = y*w+x; if (seen[j]) continue;
                seen[j] = true; f[j] = Math.Max(h[j], f[i]+.002f); next[j] = -1;
                int q = Math.Max(b, Math.Min(bins-1, (int)(f[j]/bin))); next[j] = head[q]; head[q] = j;
            }
        }
        return f;
    }

    static float[] Erode(float[] h, float[] up, int w, int d, double cell, int steps, double k, double rise, double talus) {
        int n = w*d;
        int[] rcv = new int[n], order = new int[n], first = new int[n+1], kids = new int[n];
        float[] len = new float[n], area = new float[n];
        int[] dx = {1,1,0,-1,-1,-1,0,1}, dy = {0,1,1,1,0,-1,-1,-1};
        for (int step = 0; step < steps; ++step) {
            float[] f = Fill(h, w, d);           // (every hollow full to its lowest rim: all water finds a way out)
            Parallel.For(0, d, y => {
                for (int x = 0; x < w; ++x) {
                    int i = y*w+x; rcv[i] = i; len[i] = 1;
                    if (x == 0 || y == 0 || x == w-1 || y == d-1) continue;
                    double best = 0;
                    for (int q = 0; q < 8; ++q) {
                        int j = i+dy[q]*w+dx[q];
                        double l = (q&1) != 0 ? 1.41421356 : 1;
                        // (a little of chance in who takes the water: channels do not run along the grid)
                        double g = (f[i]-f[j])/l*(.82+.36*Hash(i, q, 5));
                        if (g > best) { best = g; rcv[i] = j; len[i] = (float)(l*cell); }
                    }
                }
            });
            Array.Clear(first, 0, n+1);
            for (int i = 0; i < n; ++i) if (rcv[i] != i) first[rcv[i]+1]++;
            for (int i = 0; i < n; ++i) first[i+1] += first[i];
            int[] at = (int[])first.Clone();
            for (int i = 0; i < n; ++i) if (rcv[i] != i) kids[at[rcv[i]]++] = i;
            int head = 0, tail = 0;
            for (int i = 0; i < n; ++i) if (rcv[i] == i) order[tail++] = i;
            while (head < tail) { int i = order[head++]; for (int q = first[i]; q < first[i+1]; ++q) order[tail++] = kids[q]; }
            float a0 = (float)(cell*cell);
            for (int i = 0; i < n; ++i) area[i] = a0;
            for (int q = n-1; q >= 0; --q) { int i = order[q]; if (rcv[i] != i) area[rcv[i]] += area[i]; }
            for (int q = 0; q < n; ++q) {
                int i = order[q], x = i%w, y = i/w;
                bool rim = x == 0 || y == 0 || x == w-1 || y == d-1;
                double z = rim ? 0 : h[i]+rise*up[i];
                if (rcv[i] != i) { double e = k*Math.Pow(area[i], .54)/len[i]; double b = h[rcv[i]]; z = z > b ? (z+e*b)/(1+e) : z; }
                else if (!rim) {
                    float low = 1e9f; for (int o = 0; o < 8; ++o) low = Math.Min(low, h[i+dy[o]*w+dx[o]]);
                    z = Math.Max(z, low+.05);
                }
                h[i] = (float)z;
            }
            // slopes over the talus angle slide; soil creep rounds the finest edges
            float[] old = (float[])h.Clone();
            Parallel.For(1, d-1, y => {
                for (int x = 1; x < w-1; ++x) {
                    int i = y*w+x; double m = 0;
                    for (int q = 0; q < 8; ++q) {
                        double l = ((q&1) != 0 ? 1.41421356 : 1)*cell, g = old[i+dy[q]*w+dx[q]]-old[i];
                        double over = Math.Abs(g)-talus*l;
                        if (over > 0) m += Math.Sign(g)*over*.10;
                        m += g*.003;
                    }
                    h[i] = (float)(old[i]+m);
                }
            });
        }
        return h;
    }

    static float[] Lift(int w, int d, double cell) {
        float[] u = new float[w*d];
        Parallel.For(0, d, y => { for (int x = 0; x < w; ++x) u[y*w+x] = (float)Uplift((x+.5)*cell, (y+.5)*cell); });
        return u;
    }

    // THE FOOTHILLS (2026-12-30, the owner: "mountains should not start suddenly. Rolling hills"; and roads that go up to a hill's top and down
    // again). The rivers' map alone goes from the plain to slopes of forty in a hundred within half a kilometre. So on top of it lies a belt of
    // rolling land, two kilometres wide toward the sea and four behind: round hills of 30 to 110 m, a kilometre from top to top. It fills the
    // mountains' lowest valleys too and fades as they climb (`keep`: no summit, saddle or high slope is moved by it).
    // Not on the volcano's survey (src/engine/volcano.h), nor beside the rivers of home.streams: their valleys were laid out on the land as it is.
    static double Grad(double x, double y, int seed) {              // gradient noise, about -1 .. 1: round everywhere
        double i = Math.Floor(x), j = Math.Floor(y), u = x-i, v = y-j;
        Func<double,double> s = t => t*t*t*(t*(t*6-15)+10);
        Func<int,int,double> g = (a, b) => { double t = Hash((int)i+a, (int)j+b, seed)*2*Math.PI; return Math.Cos(t)*(u-a)+Math.Sin(t)*(v-b); };
        return 1.6*Mix(Mix(g(0,0), g(1,0), s(u)), Mix(g(0,1), g(1,1), s(u)), s(v));
    }
    // (the rule's villages that stood on this plain before it had hills keep their ground: they are found by the land, and would stand elsewhere -
    //  tests/test_settlements.cpp "they stay where they are". x, z, metres round it that stay as they were)
    static readonly double[][] Villages = { new double[]{-6330, 23273, 900} };      // Beaconstrand
    // (where the sea comes in over the range's east edge: z, how far west; the hills keep off it - they had filled two bays. From `vibe_sectors land`, every 250 m)
    static readonly double[] Sea = {
        22500,-5750, 22750,-5750, 23000,-6000, 23250,-6000, 23500,-5750, 33250,-6750, 33500,-7000, 33750,-7000, 34000,-7500, 34250,-7250, 34500,-7250,
        34750,-7500, 35000,-7500, 35250,-7250, 35500,-7250, 35750,-7000, 36000,-7000, 36250,-7000, 36500,-7250, 36750,-7500, 37000,-7250, 37250,-7500,
        37500,-7500, 37750,-6750, 38000,-7250, 38250,-7250, 38500,-7250, 38750,-7250, 39000,-7000, 39250,-6750, 39500,-6750, 41250,-6750, 47250,-6250,
        47500,-7500, 47750,-8250, 48000,-8750, 48250,-8750, 48500,-8500, 48750,-8250, 49000,-7500, 49250,-7000, 49500,-7000, 49750,-6750, 50000,-6750,
        50250,-6750, 50500,-6750, 50750,-6500, 51000,-6500, 51250,-6500, 51500,-6250, 51750,-6250, 52000,-6000
    };
    static void Foothills(float[] f, string streams) {
        const double East = -5600, North = -65536;                  // (src/engine/range.h)
        var river = new System.Collections.Generic.List<double[]>(); bool on = false;
        foreach (string l in File.ReadAllLines(streams)) {
            string[] w = l.Split(new char[]{' ','\t'}, StringSplitOptions.RemoveEmptyEntries); if (w.Length < 2) continue;
            if (w[0] == "river" || w[0] == "stream") on = w[0] == "river";
            else if (w[0] == "at" && on) { var C = System.Globalization.CultureInfo.InvariantCulture; double x = double.Parse(w[1], C), z = double.Parse(w[2], C); if (x < East+1400) river.Add(new double[]{x, z}); }
        }
        Parallel.For(0, H, y => { for (int x = 0; x < W; ++x) {
            double X = East-(y+.5)*Cell, Z = North+(x+.5)*Cell, s = (x+.5)*Cell, h0 = f[y*W+x];
            double e = Ease((-5720-X)/1700)*Ease((X+21900)/2900)*Ease(s/9000)*Ease((W*Cell-s)/9000)*(1-Ease((h0-70)/330));
            e *= Math.Max(Ease((-7650-X)/700), Math.Max(Ease((-250-Z)/700), Ease((Z-7300)/700)));
            if (e <= 0) continue;
            double near = 1e9; foreach (double[] p in river) near = Math.Min(near, (X-p[0])*(X-p[0])+(Z-p[1])*(Z-p[1]));
            e *= Ease((Math.Sqrt(near)-190)/800);
            for (int i = 0; i < Sea.Length; i += 2) { double u = Math.Max(0, Sea[i+1]-X), v = Z-Sea[i], d = u*u+v*v; if (d < 1300*1300) e *= Ease((Math.Sqrt(d)-300)/950); }
            foreach (double[] v in Villages) e *= Ease((Math.Sqrt((X-v[0])*(X-v[0])+(Z-v[1])*(Z-v[1]))-v[2])/900);
            double a = X/1000, b = Z/1000, wa = a+.35*Grad(a/2.3, b/2.3, 201), wb = b+.35*Grad(a/2.3, b/2.3, 202);
            double h = 58+34*Grad(a/4.6, b/4.6, 206)+86*Grad(wa/1.2, wb/1.2, 203)+50*Grad(wa/.70+3.1, wb/.70, 204)+5*Grad(wa/.34, wb/.34+7.7, 205);
            f[y*W+x] = (float)(h0+e*8*Math.Log(1+Math.Exp(h/8)));   // (never under the plain, and no edge where it would be)
        } });
    }

    public static void Bake(string dir, string preview) {
        // large valleys at 64 m, then the side valleys and spurs at 32 m
        int w = W/2, d = H/2;
        float[] h = new float[w*d];
        for (int i = 0; i < h.Length; ++i) h[i] = (float)(90*Fbm((i%w)/42.0, (i/w)/42.0, 91, 5));     // (an old hilly land: the first rivers branch and wind)
        h = Erode(h, Lift(w, d, Cell*2), w, d, Cell*2, 240, KK, UU, .95);
        float[] f = new float[W*H];
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            double a = Math.Max(0, Math.Min(w-1.001, (x+.5)/2-.5)), b = Math.Max(0, Math.Min(d-1.001, (y+.5)/2-.5));
            int i = (int)a, j = (int)b; double u = a-i, v = b-j;
            f[y*W+x] = (float)(Mix(Mix(h[j*w+i],h[j*w+i+1],u), Mix(h[(j+1)*w+i],h[(j+1)*w+i+1],u), v) + 5*(Fbm(x/5.0, y/5.0, 95, 3)-.5));
        }
        f = Erode(f, Lift(W, H, Cell), W, H, Cell, 60, KK, UU, 1.05);
        float top = 0; foreach (float z in f) top = Math.Max(top, z);
        for (int i = 0; i < f.Length; ++i) f[i] = (float)(Peak*(1-Math.Pow(1-Sat(f[i]/top), 1.22)));      // (the lower crests lifted a little: a barrier, not one summit)
        Foothills(f, Path.Combine(dir, "home.streams"));
        byte[] raw = new byte[W*H*2];
        double[] ridge = new double[W];
        for (int i = 0; i < f.Length; ++i) {
            int c = (int)Math.Round(f[i]*64); raw[2*i] = (byte)c; raw[2*i+1] = (byte)(c>>8);
            ridge[i%W] = Math.Max(ridge[i%W], f[i]);
        }
        using (var o = File.Create(Path.Combine(dir, "range.vgeo"))) using (var z = new DeflateStream(o, CompressionMode.Compress)) z.Write(raw, 0, raw.Length);
        double steep = 0, mean = 0; int many = 0;
        for (int y = 1; y < H-1; ++y) for (int x = 1; x < W-1; ++x) {
            int i = y*W+x; double gx = (f[i+1]-f[i-1])/(2*Cell), gy = (f[i+W]-f[i-W])/(2*Cell), g = Math.Sqrt(gx*gx+gy*gy);
            steep = Math.Max(steep, g); if (f[i] > 150) { mean += g; ++many; }
        }
        Array.Sort(ridge);
        Console.WriteLine("range: raw top {0:0} (scaled to {1}), crest median {2:0} m, over 600 m along {3:0} km, steepest {4:0.00}, mean slope over 150 m {5:0.00}",
            top, Peak, ridge[W/2], Array.FindAll(ridge, r => r > 600).Length*Cell/1000, steep, mean/Math.Max(1,many));
        if (string.IsNullOrEmpty(preview)) return;
        using (var bmp = new Bitmap(2048, 512+260)) {
            for (int y = 0; y < 512; ++y) for (int x = 0; x < 2048; ++x) {          // the middle half, lit from the upper left
                int i = Math.Max(1, Math.Min(H-2, y))*W+x+W/4;
                double gx = (f[i+1]-f[i-1])/64, gy = (f[i+W]-f[i-W])/64, l = Sat((.6*gx+.6*gy+.6)/Math.Sqrt(1+gx*gx+gy*gy)), q = f[i]/Peak;
                int g = (int)(255*l); bmp.SetPixel(x, y, Color.FromArgb((int)(g*(.55+.45*q)), (int)(g*(.75+.25*q)), (int)(g*(.5+.5*q))));
            }
            for (int x = 0; x < 2048; ++x) {                                        // the skyline from the sea side, heights x 3
                double m = 0; for (int y = 0; y < H; ++y) m = Math.Max(m, f[y*W+x*2]);
                for (int y = 0; y < 260; ++y) bmp.SetPixel(x, 512+y, 259-y < m/64*3*4*.25*1.2 ? Color.FromArgb(70,80,100) : Color.FromArgb(190,210,235));
            }
            bmp.Save(preview, ImageFormat.Png);
        }
    }
}
