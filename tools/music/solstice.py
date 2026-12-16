"""Original Solstice rehearsal scores. Output in build/solstice, never overwrite production masters."""
from pathlib import Path
import subprocess
import make_music as m

out=Path('build/solstice')
out.mkdir(parents=True,exist_ok=True)
m.OUT=str(out)
for live in (True,False):
    for i,bpm in enumerate((96,104,88,112,100) if live else (78,102,70,88,112)):
        name='solstice_'+('live' if live else 'lounge')+str(i+1)
        if (out/(name+'.ogg')).exists(): continue
        key=(38,41,39,33,36)[i]
        lead='egtr' if live else (m.piano,'agtr',m.vibes,m.epiano,m.vibes)[i]
        s=m.Song(name,name,bpm,41,swing=(.5,.53,.58,.5,.56)[i],seed=335+i+int(live)*20,lead_in=.02)
        motif=[[4,7,9,7,4,0],[12,11,7,4,2,4],[7,4,2,0,-1,2],[9,7,4,2,4,7],
               [2,4,7,11,9,7],[7,9,12,14,12,9],[7,4,0,2,4,7],[4,2,-1,0,2,0]]
        for bar in range(41):
            bridge=16<=bar<24
            root,third,seventh=([(5,4,11),(4,3,10),(2,3,10),(7,4,10)] if bridge else
                [(0,4,11),(9,3,10),(2,3,10),(7,4,10),(5,4,11),(4,3,10),(2,3,10),(7,4,10)])[bar%(4 if bridge else 8)]
            root+=key
            if root>44: root-=12
            chord=[root+12+third,root+19,root+12+seventh,root+26]
            while chord[0]<50: chord=[n+12 for n in chord]
            if bar==40:
                s.strum('keys',m.epiano,chord,bar,0,3.8)
                s.note('lead',lead,key+36,bar,0,3.25,.78,vib=1)
                s.note('bass','bass',root,bar,0,3)
                break
            for b,d in ([(0,1.3),(1.5,.48),(2.75,.65)] if live else [(0,1.22),(1.5,.54),(3,.83)]):
                s.strum('keys',m.epiano if (i%2 or live) else m.piano,chord,bar,b,d,.55 if b else .7)
            for b,x in [(0,0),(1.5,7),(2,12 if live else 0),(3.5,7)]:
                s.note('bass','ebass' if live else 'bass',root+x,bar,b,1.26 if b%1==0 else .44,.8)
            for j in range(8):
                if j in (0,4) or (live and j==3):
                    s.hit('kit',m.kick(int(not live)),bar,j/2,.84)
                if j in (2,6): s.hit('kit',m.snare(bar%3) if live else m.brush(bar%3),bar,j/2,.68)
                s.hit('kit',m.hat(j%3) if live else m.shaker(j%3),bar,j/2,.34 if j%2 else .48)
            if live and bar%8==0: s.hit('kit',m.crash(),bar,0,.42)
            if live and bar%8==7:
                for j,f in enumerate((162,122,98)): s.hit('kit',m.tom(f),bar,3+j*.25,.58)
            notes=motif[(bar+(0 if live else i*2))%8]
            if bridge: notes=notes[::-1]
            if bar%8==7: notes=notes[:4]
            for j,n in enumerate(notes):
                if j in (1,4) and (bar+i)%3==0: continue
                bt=[0,.75,1,1.5,2.5,3][j]
                if bar%2: bt+=.25
                voice=m.epiano if 24<=bar<32 and bar%2 else lead
                s.note('lead',voice,key+24+n+(5 if bridge else 0),bar,bt,
                       [.69,.21,.42,.89,.41,.69][j],.63+.09*(j%3),vib=j in (0,3,5),slide=int(j==0 and bar%2==0))
        m.master(s,dict(kit=-13 if live else -18,bass=-11,keys=-12,lead=-9),
                 dict(kit=.16,bass=.05,keys=.31,lead=.42),m.room_ir(1.05,190,6300),wet=.23,
                 fx={'lead':m.amp(2+i*.4,slap=.14,slap_g=.19)} if live else {})
        subprocess.run(['ffmpeg','-loglevel','error','-y','-i',str(out/(name+'.wav')),
                        '-c:a','libvorbis','-q:a','5',str(out/(name+'.ogg'))],check=True)

