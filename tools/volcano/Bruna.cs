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
    // The source relief spans the apron to the surveyed high point.
    // Scale it before grading so pavement drainage and kerbs stay full size.
    const double Apron=66, Peak=20.9+1000, Rise=(Peak-Apron)/(2020.9-Apron);
    const double Terrace=851.03125, BendRise=1.5;
    static double Elevation(double h) { return h == 0 ? 0 : Apron+(h-Apron)*Rise; }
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
        return Elevation(Profile(s))-5*Ease((S(0)-s)/.14)*Ease((s-S(LookoutTurn))/.11);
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
    // Bearings from east, positive towards the south. The lower traverses
    // face the sea. Widen them as the cone narrows to hold the grade, and
    // meet the fixed parking entrance on the outside of turn 15.
    static readonly double[] Turns = new double[Legs+1] {
        0.405, -0.215, 0.48, -0.357, 0.385, -0.44,
        0.515, -0.26, 0.68, -0.414, 0.57, -0.31,
        0.88, -0.46, 1.435, 0.374966895382407, 1.746, -0.58
    };
    // Follow the broad spurs used by Mountain, leaving the finer ribs
    // for the cut banks. Fade out at the surveyed ends of each bend.
    static double Traverse(double a,double s,double t) {
        double r=Mix(220,Radius(a),s);
        double x=r*Math.Cos(a), z=r*Math.Sin(a);
        double spur=Noise(x*.0029,z*.0029,84)-.5;
        double fold=Noise(x/215,z/215,147)-.5;
        double taper=Math.Sin(Math.PI*t);
        double shift=.031*spur+.009*Math.Sin(9*a+2*s)+.011*fold;
        return s-.021*Math.Tanh(shift/.021)*taper*taper*Ease(s/.32);
    }
    static readonly P Junction=new P(-1481,1476.609,67.676);
    static void Road() {
        // The middle of the outside lane is reached before the existing shelf takes over.
        P p=Junction;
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
        double aEnd=Turns[0], h0=RoadBed(0);
        for(int i=0;i<1400;i++){
            double t=i/1400.0;
            Polar(Mix(a0,aEnd,t),Mix(s0,S(0)+dr,t)+.012*Math.Sin(t*Math.PI*3),Mix(q.h,h0-BendRise,Ease(t)));
        }
        for(int i=0;i<=Legs;i++){
            double a=Turns[i], s=S(i), sign=i%2==0?1:-1;
            double da=dr*(Radius(a)-220)/Mix(220,Radius(a),s);
            double bed=RoadBed(i);
            if(i==Legs) { Polar(a,s,bed);break; }
            for(int j=0;j<52;j++){
                double w=j*Math.PI/52;
                Polar(a+sign*da*Math.Sin(w),s+dr*Math.Cos(w),bed-BendRise*Math.Cos(w));
            }
            double a1=Turns[i+1], s1=S(i+1), last=i+1==Legs?0:dr, nextBed=RoadBed(i+1);
            // Keep the rise per metre even on the changing radius.
            int start=route.Count;
            double len=0;
            for(int j=0;j<=640;j++){
                double t=j/640.0, bearing=Mix(a,a1,t);
                Polar(bearing,Traverse(bearing,Mix(s-dr,s1+last,t),t),0);
                if(j>0) len+=Dist(route[start+j],route[start+j-1]);
            }
            double d=0;
            for(int j=0;j<=640;j++){
                if(j>0) d+=Dist(route[start+j],route[start+j-1]);
                P b=route[start+j];
                double t=d/len;
                // Shallow entry and exit on the tight bends.
                b.h=Mix(bed+BendRise,nextBed-(last>0?BendRise:0),t-.048*Math.Sin(2*Math.PI*t));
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
    // Return the intact surface as well as the elevations used to grade
    // the pass, so catchments are independent of road construction.
    static double Mountain(double x,double z,double distance,out double height,out double weight,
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
        if(weight<=0){height=distance<Reach+Step*2?66:0;return 0;}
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
        // Differential collapse of the rim, strongest above the western
        // slide. The highest surviving rock remains at the surveyed summit.
        double flutes=Ease((.14-ridge-.25*stone)/1.2);
        double breach=Ease((Math.Cos(a-3.05)-.936)/.064);
        crown-=(16*flutes+31*breach)*Ease((2015-crown)/30);
        if(s<0){
            // The crater wall breaks into radial ribs and two dipping ledges.
            // Keep the new talus outside the vent and spillway.
            double baseH=1760+14*u+stone*.55+3*v;
            double wall=Sat((r-73)/(lip-73));
            double ledge=wall+.046*Math.Sin(4*a+wall)+.04*v;
            double scarp=.81*Ease(wall)+.10*Ease((ledge-.29)/.13)+.09*Ease((ledge-.69)/.11);
            double inner=Ease((1-wall)/.15);
            double rib=15*ridge+18*(Noise(x/54,z/54,170)-.5)+stone-5*flutes;
            height=Mix(baseH,crown,Mix(Ease(wall),scarp,inner))
                  +4*wall*(1-wall)*inner*rib;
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
                double uncut=height;
                double flank=Ease(rimDistance/60)*Ease((Reach-distance)/(Reach-65));
                double contour=Profile((r-220)/(Radius(a)-220));
                height=Mix(height,contour,.86*flank);
                double exposed=Ease((distance-16)/20);
                relief=flank*Ease((distance-8)/(23+16*fan))*
                       ((.43+.21*exposed)*stone+e*(Mix(13,5+6*fan,exposed)*ridge-channel*(1.6+3*fan)));
                return uncut;
            }
        }
        return height;
    }
    // A filled spatter cone spilling onto the crater floor. Positions are
    // metres from the vent in the same frame as shaders/lava_flow.glsl.
    // The survey extends under a cooled margin on each side so the liquid
    // cannot climb the banks between adjacent 3 m terrain samples.
    static double Vent(double x,double z,double h) {
        double radius=Math.Sqrt(x*x+z*z);
        if(radius>115) return h;
        double s=(2*x+z)/Math.Sqrt(5);
        double lateral=(2*z-x)/Math.Sqrt(5);
        double u=Math.Min(88,Math.Max(0,s));
        double centre=3.6*Math.Sin(.12*(u-8))+1.45*Math.Sin(.231*(u+4))+.04*u;
        double width=4.4+.9*Math.Sin(.17*u)+.6*Math.Sin(.39*u)+4.8*Ease((u-66)/18);
        double arc=s-u, side=lateral-centre;
        double spill=Math.Sqrt(arc*arc+side*side)-width;
        double pool=radius-19-1.6*Math.Sin(.27*x+.092*z)-1.2*Math.Sin(.325*z-.12*x);
        double edge=Math.Min(pool,spill);
        double scar=Noise(x/9,z/9,152)-.5;
        double rubble=9*scar+6*(Noise(x/4.7,z/4.7,154)-.5);
        double cone=Cone(x+7*scar,z+9*(Noise(x/13,z/13,153)-.5),52,13);
        h+=(cone+rubble*.68*Ease((56-radius)/33))*Ease((spill-1)/13);
        double run=Math.Max(0,u-17);
        double level=897.25-.046*run*run/(run+8)-.8*Ease((u-28)/14);
        double bank=Ease((edge-2)/4)*Ease((13-edge)/7);
        h+=bank*(1.4+.21*rubble);
        return Mix(level,h,Ease((edge-2.8)/5.5));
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
    static double Sample(float[] map,int n,double x,double z){
        int i=Math.Max(0,Math.Min(n-2,(int)x)), j=Math.Max(0,Math.Min(n-2,(int)z));
        int p=i+n*j;
        double u=Sat(x-i),v=Sat(z-j);
        return Mix(Mix(map[p],map[p+1],u),Mix(map[p+n],map[p+n+1],u),v);
    }

    // Diffuse on the material grid (6.75 m per cell). A zero border lies
    // outside the survey. Smooth before routing so small pits don't trap
    // all the runoff, and again after routing to widen the stream beds.
    static void Blur(float[] map,int passes){
        var tmp=new float[map.Length];
        for(int pass=0;pass<passes;pass++){
            for(int row=0;row<map.Length;row+=Tile)
            for(int i=row+1;i<row+Tile-1;i++)
                tmp[i]=.25f*(map[i-1]+2*map[i]+map[i+1]);
            for(int i=Tile;i<map.Length-Tile;i++)
                map[i]=.25f*(tmp[i-Tile]+2*tmp[i]+tmp[i+Tile]);
        }
    }

    static float[] Drainage(float[] surface){
        const double step=(N-1.0)/Tile;
        int n=Tile*Tile;
        var bed=new float[n];
        var flow=new float[n];
        var order=new int[n];
        for(int i=0;i<n;i++){
            bed[i]=(float)Sample(surface,N,(i%Tile+.5)*step,(i/Tile+.5)*step);
            order[i]=i;
            flow[i]=1;
        }
        Blur(bed,12);
        // Accumulate in descending elevation order on the pre-road terrain.
        // Split the catchment among downhill neighbours by the fourth power
        // of grade, correcting for the longer diagonal step.
        Array.Sort(order,(a,b)=>bed[a]==bed[b]?a.CompareTo(b):bed[b].CompareTo(bed[a]));
        int[] dir={-1,1,-Tile,Tile,-Tile-1,-Tile+1,Tile-1,Tile+1};
        var share=new float[8];
        foreach(int i in order){
            if(i<Tile || i>=n-Tile || i%Tile==0 || i%Tile==Tile-1 || bed[i]<80) continue;
            float sum=0;
            for(int k=0;k<8;k++){
                float drop=Math.Max(0,bed[i]-bed[i+dir[k]]);
                float slope2=drop*drop*(k<4?1:.5f);
                share[k]=slope2*slope2;
                sum+=share[k];
            }
            if(sum>0) for(int k=0;k<8;k++)flow[i+dir[k]]+=flow[i]*(share[k]/sum);
        }
        for(int i=0;i<n;i++){
            // Keep the sulphur deposits on the crater floor exposed.
            double dx=Left+Step*step*(i%Tile+.5)-X, dz=Top+Step*step*(i/Tile+.5)-Z;
            double mask=Ease((bed[i]-83)/64)*Ease((Math.Sqrt(dx*dx+dz*dz)-105)/65);
            // Old flows vary in hardness. Erosion exposes more basalt on
            // the friable stretches and leaves breaks on the welded parts.
            double exposure=.53+.34*Noise(dx/123,dz/123,166)+.21*Noise(dx/29,dz/29,167);
            flow[i]=(float)(Ease((Math.Log(flow[i])-2.4)/3.8)*mask*exposure);
        }
        Blur(flow,2);
        return flow;
    }

    // R,G: big-endian height in 1/32 m, B: distance to the centreline
    // in eighth metres, A: replacement weight over the existing landscape.
    static byte[] Field(string folder,out float[] runoff){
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
        var surface=new float[N*N];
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
                    deck=Mix(deck,Terrace,blend);
                    width=Math.Min(width,Math.Max(0,apron+4.625));
                }
                double relief,rimDistance;
                double original=Mountain(x-X,z-Z,width,out h,out w,out relief,out rimDistance);
                // Retain the ring junction and its surveyed approach. The ring
                // planner measures crossfall here before laying out the island.
                double join=Ease((Dist(Junction,new P(x,z,h))-260)/300);
                surface[idx]=(float)Mix(original,Elevation(original),join);
                h=Mix(h,Elevation(h),join);
                if(rimDistance<0) h=Vent(x-X+56,z-Z+28,h);
                detail[idx]=(float)(Mix(1,.68,join)*relief);
                if(width<Reach){
                    // Fix the pavement and rail footings. A fractional cell
                    // at the shoulder rounds the break into the cut bank.
                    double free=Sat((width-6.8)/Step);
                    // Broaden the spur supporting the lookout. Let the
                    // last switchback cut right up to the irregular rim.
                    double spur=Math.Sqrt((east-45)*(east-45)+1.4*south*south);
                    h+=64*Rise*Ease((170-spur)/108);
                    double scale=44*Ease((Reach-width)/(Reach-76))*Ease(rimDistance/24);
                    double a=4*scale*scale/(4*scale*scale+Step*Step);
                    influence[idx]=(float)(free*a);
                    h=Mix(deck,h,free*(1-a)/(1-free*a));
                    w=Mix(w,1,Ease((150-width)/126));
                }
                d[idx]=(float)width;
                ground[idx]=(float)h;
                field[4*idx+2]=(byte)Math.Min(255,Math.Round(8*width));
                field[4*idx+3]=Byte(w);
            }
        });
        runoff=Drainage(surface);
        Grade(ground,influence);
        const double texels=(double)Tile/(N-1);
        for(int i=0;i<ground.Length;i++){
            double h=ground[i]+detail[i];
            if(h>90 && h<Elevation(1970) && d[i]>33){
                double flow=Sample(runoff,Tile,(i%N)*texels-.5,(i/N)*texels-.5);
                // Channels deepen on the exposed flanks. Leave the graded
                // banks, parking terrace, crater and island transition alone.
                double dx=Left+Step*(i%N)-X, dz=Top+Step*(i/N)-Z;
                double clear=Ease((d[i]-33)/55)*Ease((h-90)/108)*Ease((Elevation(1970)-h)/88);
                clear*=Ease((Math.Sqrt(dx*dx+dz*dz)-250)/95)*field[4*i+3]/255;
                // Broken, dipping beds intersect the fall line. Thin ledges
                // remain where harder layers resist the cut.
                double tilt=.13*dx-.084*dz+53*Noise(dx/155,dz/155,168);
                double beds=Noise((h+tilt)/26,(dx+.62*dz)/94,169);
                h-=clear*((13+5*beds)*flow+5*(beds-.5));
            }
            int elev=(int)Math.Round(Math.Max(0,Math.Min(2047,h))*32);
            field[4*i]=(byte)(elev>>8); field[4*i+1]=(byte)elev;
        }
        return field;
    }
    // The blue channel covers the survey once. The other channels tile
    // independently to give fine joints, oxidation and broken clinker.
    static byte[] Crust(float[] runoff){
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
                tile[k+2]=Byte(runoff[j*Tile+i]);
                tile[k+3]=Byte(fissure);
            }
        });
        return tile;
    }
    public static void Bake(string folder){
        using(var file=File.Create(Path.Combine(folder,"bruna.vgeo")))
        using(var raw=new DeflateStream(file,CompressionLevel.Optimal)){
            float[] runoff;
            var field=Field(folder,out runoff); raw.Write(field,0,field.Length);
            var crust=Crust(runoff); raw.Write(crust,0,crust.Length);
        }
    }
}
