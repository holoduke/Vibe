// Bake the southwest stratovolcano in home coordinates. No game state, random seed
// or machine-specific inputs. Run make_volcano.ps1 from any directory.
using System;
using System.IO;
using System.IO.Compression;
using System.Collections.Generic;
using System.Threading.Tasks;
using System.Globalization;

public static class Bruna
{
    const int N = 2305, Step = 3, Tile = 1024;
    const double X = -3064.635, Z = 2984.268, Left = -7140, Top = 108;
    const int Legs = 17, LookoutTurn = 15;
    static double Sat(double t) { return Math.Max(0, Math.Min(1,t)); }
    static double Ease(double t) { t = Sat(t); return t*t*(3-2*t); }
    static double Mix(double x,double y,double t) { return x+(y-x)*t; }
    static byte Byte(double t) { return (byte)Math.Round(255*Sat(t)); }
    static double Hash(int x,int y,int seed) {
        unchecked {
            uint a = (uint)(x*17431 + y*47057 + seed*110831);
            a ^= a>>16; a *= 0x7feb352d; a ^= a>>15; a *= 0x846ca68b; a ^= a>>16;
            return a/4294967296.0;
        }
    }
    static double Noise(double x,double z,int seed,int mask = -1) {
        int i = (int)Math.Floor(x), j = (int)Math.Floor(z);
        double tx=Ease(x-i), tz=Ease(z-j);
        return Mix(Mix(Hash(i&mask,j&mask,seed),Hash((i+1)&mask,j&mask,seed),tx),
                   Mix(Hash(i&mask,(j+1)&mask,seed),Hash((i+1)&mask,(j+1)&mask,seed),tx),tz);
    }
    static double Radius(double a) {
        return 2770-830*Math.Cos(a+.765)+105*Math.Sin(3*a+.6)+58*Math.Sin(5*a-1.6);
    }
    static double Profile(double s) {
        // Steeper young summit above a long concave apron of older flows.
        // Pull the middle contours inward, keeping the crater, lookout
        // and toe at their surveyed elevations.
        double waist=Math.Sin(Math.PI*Sat((s-S(LookoutTurn))/(S(0)-S(LookoutTurn))));
        return 66+1926*Math.Pow(Math.Max(0,1-s),1.22)-85*waist*waist;
    }
    static double RoadBed(int turn) {
        double s=S(turn);
        // Recess the carriageway into the flank. Ease to the fixed tie-ins.
        return Profile(s)-8*Ease((S(0)-s)/.14)*Ease((s-S(LookoutTurn))/.11);
    }
    struct P {
        public double x,z,h;
        public P(double x,double z,double h) { this.x=x;this.z=z;this.h=h; }
    }
    static List<P> route = new List<P>();
    static void Polar(double a, double s, double h) {
        double r=Mix(220,Radius(a),s);
        route.Add(new P(X+r*Math.Cos(a), Z+r*Math.Sin(a), h));
    }
    static double S(int i) { return .934 - .904*i/Legs; }
    static double Turn(int i) {
        double s=S(i);
        double half=Math.Min(1.47, (650+70*Math.Sin(1.77*i))/(215+2760*s));
        return 1.24+.48*(1-s)+.07*Math.Sin(i*1.6) + (i%2==0?half:-half);
    }
    static void Road() {
        // The middle of the outside lane is reached before the existing shelf takes over.
        P p=new P(-1481,1476.609,67.676);
        double a0=-.48, s0=.984, r=Mix(220,Radius(a0),s0);
        P q=new P(X+r*Math.Cos(a0),Z+r*Math.Sin(a0),74);
        for(int i=0;i<200;i++){
            double t=i/200.0,u=1-t;
            route.Add(new P(u*u*u*p.x+3*u*u*t*(p.x-135)+3*u*t*t*(q.x-146)+t*t*t*q.x,
                u*u*u*p.z+3*u*u*t*(p.z+127)+3*u*t*t*(q.z-169)+t*t*t*q.z, Mix(p.h,q.h,Ease(t))));
        }
        // Each bend spans 2 * dr in the radial direction. Stagger the
        // bends so that the retaining cuts do not sit one over another.
        const double dr=.010;
        double aEnd=Turn(0), h0=Profile(S(0));
        for(int i=0;i<1400;i++){
            double t=i/1400.0;
            Polar(Mix(a0,aEnd,t),Mix(s0,S(0)+dr,t)+.012*Math.Sin(t*Math.PI*3),Mix(q.h,h0-3,Ease(t)));
        }
        for(int i=0;i<=Legs;i++){
            double a=Turn(i), s=S(i), sign=i%2==0?1:-1;
            double da=dr*(Radius(a)-220)/Mix(220,Radius(a),s);
            double bed=RoadBed(i);
            if(i==Legs) { Polar(a,s,bed);break; }
            for(int j=0;j<52;j++){
                double w=j*Math.PI/52;
                Polar(a+sign*da*Math.Sin(w),s+dr*Math.Cos(w),bed-3*Math.Cos(w));
            }
            double a1=Turn(i+1), s1=S(i+1), last=i+1==Legs?0:dr, nextBed=RoadBed(i+1);
            // Keep the rise per metre even on the changing radius.
            int start=route.Count;
            double len=0;
            for(int j=0;j<=640;j++){
                double t=j/640.0;
                Polar(Mix(a,a1,t),Mix(s-dr,s1+last,t)+.003*Math.Sin(2*Math.PI*t)*Math.Sin(Math.PI*t),0);
                if(j>0) len+=Dist(route[start+j],route[start+j-1]);
            }
            double d=0;
            for(int j=0;j<=640;j++){
                if(j>0) d+=Dist(route[start+j],route[start+j-1]);
                P b=route[start+j];
                double t=d/len;
                // Shallow entry and exit on the tight bends.
                b.h=Mix(bed+3,nextBed-(last>0?3:0),t-.048*Math.Sin(2*Math.PI*t));
                if(i==Legs-1) b.h=Mix(b.h,nextBed,Ease((96-(len-d))/80));
                route[start+j]=b;
            }
        }
        route.RemoveAt(route.Count-1);
    }
    static double Dist(P a,P b) { return Math.Sqrt((a.x-b.x)*(a.x-b.x)+(a.z-b.z)*(a.z-b.z)); }
    static double Cone(double x,double z,double r,double h){
        double u=Math.Sqrt(x*x+z*z)/r;
        return h*Ease((1-u)/.86)*(1-.32*Ease((.23-u)/.13));
    }
    static void Mountain(double x,double z,double distance,out double height,out double weight,
                         out double relief,out double rimDistance){
        relief=0;
        double r=Math.Sqrt(x*x+z*z), a=Math.Atan2(z,x);
        double u=Noise(x*.0029,z*.0029,84)-.5, v=Noise(x*.009,z*.009,34)-.5;
        double lip=216+14*Math.Sin(3*a+.45)+12*Math.Sin(5*a)+5*Math.Sin(11*a)+v*15;
        rimDistance=r-lip;
        double s=rimDistance/(Radius(a)-lip);
        double k=s+Ease(s*4)*(.085*u+.025*v+.019*Math.Sin(9*a+2*s));
        weight = Ease((1-k)/.19);
        // Continue the toe under the approach where the road extends
        // past the original survey. Zero outside the grading stencil.
        if(weight<=0){height=distance<Reach+Step*2?66:0;return;}
        double stone=0, amp=6.0;
        for(int j=0;j<5;j++){
            double f=(1<<j)/56.0;
            stone+=amp*(2*Noise(x*f,z*f,12+j)-1); amp*=.51;
        }
        double ridge=0;
        // Broad spurs diverge from the upper cone. Break the fine radial
        // ribs into shorter branches and scree fans on the older apron.
        double b=a+.085*Math.Sin(s*6+3*a)+u*.074+v*.028;
        double fan=Noise((x+180*u)/185,(z+153*v)/185,147);
        double bend=b+.085*(fan-.5)*Ease(s/.55);
        for(int j=0;j<4;j++){
            double w=(12<<j);
            double az=Mix(b,bend,j/3.0);
            double c=Noise(Math.Cos(az)*w+s*(2+3*j),Math.Sin(az)*w+s*(6+4*j),j+56);
            ridge+=(.39-Math.Abs(c*2-1))/(1<<j);
        }
        double ravine=Noise((x+102*u+40*v)/95,(z+86*fan)/95,148);
        double channel=Ease((.21-Math.Abs(ravine-.47))/.18);
        double crown=1990+13*Math.Sin(3*a-1.8)+10*Math.Sin(7*a+.3)+6*Math.Cos(13*a)+stone;
        if(s<0){
            // A broken crater rim, a talus bench and a younger vent on the northwestern floor.
            double baseH=1760+14*u+stone*.55+3*v;
            height=Mix(baseH,crown,Ease((r-73)/(lip-73)));
            // The young rim is broken open to the southeast. The eroded
            // notch and the incandescent spill share a direction and width.
            double ex=x+56, ez=z+28, radius=Math.Sqrt(ex*ex+ez*ez);
            if(radius<64){
                double along=.8944*ex+.4472*ez;
                double lateral=-.4472*ex+.8944*ez+3.7*Math.Sin(.36*along);
                double notch=Ease((14-Math.Abs(lateral))/9)*Ease((along-1)/8);
                double scar=Noise(ex/9,ez/9,152)-.5;
                double rx=ex+7*scar, rz=ez+9*(Noise(ex/13,ez/13,153)-.5);
                double ejecta=Cone(rx,rz,51,30)-Cone(rx*.88,rz,23,48);
                double rubble=9*scar+6*(Noise(ex/4.7,ez/4.7,154)-.5);
                height+=ejecta*(1-.83*notch)+rubble*Ease((56-radius)/33)*(1-.70*notch);
            }
        } else {
            double e=Ease(s/.14)*(1-Ease((s-.58)/.44));
            height=Profile(k)+(crown-1992)*(1-Ease(s/.11))+stone*Ease(s/.11)
                +e*(ridge*(23+17*fan)+27*Math.Sin(6*b+2*s)+13*v+18*(fan-.5)-channel*(5+12*fan));
            // Collapse scar cuts the western flank. Two remnant cones lie outside it.
            height-=e*198*Ease((Math.Cos(a-3.05)-.947)/.053)*Ease(s/.26);
            height+=Cone(x+2010,z+703,505,197)+Cone(x+1163,z-1990,439,145)+Cone(x-960,z+1128,236,64);
            // The pass follows the older cone. Keep the big post-eruption
            // spurs off it and restore the small ribs and gullies after grading.
            if(distance<Reach){
                double flank=Ease(rimDistance/60)*Ease((Reach-distance)/(Reach-65));
                double contour=Profile((r-220)/(Radius(a)-220));
                height=Mix(height,contour,.86*flank);
                relief=flank*Ease((distance-8)/(23+16*fan))*
                       (.43*stone+e*(13*ridge-channel*(1.6+3*fan)));
            }
        }
    }
    // Solve the whole road corridor together. Each free sample follows the
    // mean of its neighbours with a weak pull toward the eroded mountain.
    // Two nearby switchbacks thus share a slope, even at their bisector.
    const int Reach=213;
    static void Grade(float[] h,float[] influence){
        var source=new float[h.Length];
        for(int i=0;i<h.Length;i++) source[i]=h[i]*(1-influence[i]);
        // Successive over-relaxation, in a fixed order for reproducible bakes.
        for(int pass=0;pass<240;pass++){
            float change=0;
            for(int i=N+1;i<h.Length-N-1;i++){
                if(influence[i]==0) continue;
                float mean=.25f*(h[i-N]+h[i+N]+h[i-1]+h[i+1]);
                float delta=source[i]+mean*influence[i]-h[i];
                h[i]+=1.86f*delta;
                change=Math.Max(change,Math.Abs(delta));
            }
            if(change<.001f) break;
        }
    }
    // R,G: big-endian height in 1/32 m, B: distance to the centreline
    // in eighth metres, A: replacement weight over the existing landscape.
    static byte[] Field(string folder){
        Road();
        double len=0,grade=0,next=0;
        var d=new float[N*N]; var road=new float[N*N];
        // Allow for the wider turnaround at the end of the survey.
        const int radius=(Reach+12)/Step+1;
        for(int i=0;i<d.Length;i++) d[i]=Reach+12;
        using(var path=new StreamWriter(Path.Combine(folder,"bruna.route"))){
            for(int i=0;i<route.Count;i++){
                P p=route[i], q=route[Math.Min(i+1,route.Count-1)];
                double l=Dist(p,q);
                if(len>=next || i+1==route.Count){
                    path.WriteLine(String.Format(CultureInfo.InvariantCulture,"{0:F3} {1:F3} {2:F3}",p.x,p.h,p.z));
                    next+=8;
                }
                if(l>.001) grade=Math.Max(grade,Math.Abs(q.h-p.h)/l);
                len+=l;
                int cx=(int)((p.x-Left)/Step),cz=(int)((p.z-Top)/Step);
                for(int iz=Math.Max(0,cz-radius);iz<=Math.Min(N-1,cz+radius);iz++)
                for(int ix=Math.Max(0,cx-radius);ix<=Math.Min(N-1,cx+radius);ix++){
                    int idx=iz*N+ix;
                    double dx=Left+ix*Step-p.x,dz=Top+iz*Step-p.z;
                    double t=l<.001?0:Sat((dx*(q.x-p.x)+dz*(q.z-p.z))/(l*l));
                    dx-=t*(q.x-p.x); dz-=t*(q.z-p.z);
                    float m=(float)Math.Sqrt(dx*dx+dz*dz);
                    if(m>=d[idx])continue;
                    d[idx]=m;
                    road[idx]=(float)Mix(p.h,q.h,t);
                }
            }
        }
        P last=route[route.Count-1];
        Console.WriteLine("Road {0:F0} m. Max grade {1:F3}. Ends {2:F1} {3:F1} {4:F1}",len,grade,last.x,last.h,last.z);
        byte[] field=new byte[N*N*4];
        var ground=new float[N*N];
        var detail=new float[N*N];
        var influence=new float[N*N];
        Parallel.For(0,N,iz=>{
            for(int ix=0;ix<N;ix++){
                int idx=iz*N+ix;
                double x=Left+ix*Step,z=Top+iz*Step,h,w;
                double m=d[idx];
                // A level turnaround below the rim. Take a crown off the road to drain rain.
                double turn=Math.Sqrt((x-last.x)*(x-last.x)+(z-last.z)*(z-last.z));
                double width=Math.Min(m,Math.Max(0,turn-10));
                double deck=road[idx]-.018*Math.Min(width,6);
                // The parking terrace and turning area are constraints on
                // the same hillside, including the downhill side of the lot.
                double east=x+2520, south=Math.Abs(z-3195);
                if(Math.Abs(east)<Reach+36 && south<Reach+36){
                    double dx=Math.Abs(east-2)-9, dz=south-19;
                    double edge=Math.Sqrt(Math.Pow(Math.Max(0,dx),2)+Math.Pow(Math.Max(0,dz),2))
                               +Math.Min(Math.Max(dx,dz),0)-3;
                    // Flare the throat at the bend. Preserve the surveyed
                    // crown, then transition onto the level shelf.
                    double mouth=Math.Max(Math.Max(-24-east,east+6),south-5-3*Ease((-east-12)/8));
                    double apron=Math.Min(edge,mouth);
                    double blend=Ease((34-edge)/31)*Ease((m-5.3)/5.5)*Ease((east+26)/12);
                    deck=Mix(deck,1673.125,blend);
                    width=Math.Min(width,Math.Max(0,apron+4.625));
                }
                double relief,rimDistance;
                Mountain(x-X,z-Z,width,out h,out w,out relief,out rimDistance);
                detail[idx]=(float)relief;
                if(width<Reach){
                    // Fix the pavement and rail footings. A fractional cell
                    // at the shoulder rounds the break into the cut bank.
                    double free=Sat((width-6.8)/Step);
                    // Broaden the spur supporting the lookout. Let the
                    // last switchback cut right up to the irregular rim.
                    double spur=Math.Sqrt((east-45)*(east-45)+1.4*south*south);
                    h+=64*Ease((170-spur)/108);
                    double scale=44*Ease((Reach-width)/(Reach-76))*Ease(rimDistance/24);
                    double a=4*scale*scale/(4*scale*scale+Step*Step);
                    influence[idx]=(float)(free*a);
                    h=Mix(deck,h,free*(1-a)/(1-free*a));
                    w=Mix(w,1,Ease((150-width)/126));
                }
                ground[idx]=(float)h;
                field[4*idx+2]=(byte)Math.Min(255,Math.Round(8*width));
                field[4*idx+3]=Byte(w);
            }
        });
        Grade(ground,influence);
        for(int i=0;i<ground.Length;i++){
            int elev=(int)Math.Round(Math.Max(0,Math.Min(2047,ground[i]+detail[i]))*32);
            field[4*i]=(byte)(elev>>8); field[4*i+1]=(byte)elev;
        }
        return field;
    }
    // Tileable lava clinker. Warped Voronoi joint distance,
    // a vesicular crust, red oxidised clasts and ash fines are independent layers.
    static byte[] Crust(){
        byte[] tile=new byte[Tile*Tile*4];
        Parallel.For(0,Tile,j=>{
            for(int i=0;i<Tile;i++){
                double x=(double)i/Tile,z=(double)j/Tile;
                double warp=Noise(16*x,16*z,11,15)-.5, grain=Noise(128*x,128*z,42,127);
                double fines=Noise(512*x,512*z,54,511), oxide=Noise(8*x,8*z,71,7);
                double u=x*32+.85*warp+.18*grain, v=z*32+.81*Noise(32*x,32*z,43,31)+.17*grain;
                int cellX=(int)Math.Floor(u),cellZ=(int)Math.Floor(v);
                double a=5,b=5,shade=0;
                for(int dz=-1;dz<=1;dz++) for(int dx=-1;dx<=1;dx++){
                    int px=cellX+dx,pz=cellZ+dz;
                    double rx=px+Hash(px&31,pz&31,39)-u,rz=pz+Hash(px&31,pz&31,40)-v;
                    double q=rx*rx+rz*rz;
                    if(q<a){b=a;a=q;shade=Hash(px&31,pz&31,51);}
                    else if(q<b)b=q;
                }
                double fissure=1-Ease((Math.Sqrt(b)-Math.Sqrt(a))/.16);
                double clinker=.28+.38*shade+.22*grain+.22*fines-.26*a-.36*fissure;
                int k=4*(j*Tile+i);
                tile[k]=Byte(clinker);
                tile[k+1]=Byte(.53*oxide+.28*shade+.19*grain);
                tile[k+2]=Byte(.42*grain+.38*fines+.2*Hash(i,j,73));
                tile[k+3]=Byte(fissure);
            }
        });
        return tile;
    }
    public static void Bake(string folder){
        using(var file=File.Create(Path.Combine(folder,"bruna.vgeo")))
        using(var raw=new DeflateStream(file,CompressionLevel.Optimal)){
            var field=Field(folder); raw.Write(field,0,field.Length);
            var crust=Crust(); raw.Write(crust,0,crust.Length);
        }
    }
}
