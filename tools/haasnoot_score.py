"""Build the 24 fps studio card and score after rendering tools/haasnoot_intro.py in Blender."""
import io, math, struct, wave, subprocess
from pathlib import Path
import numpy as np

work=Path('build/haasnoot')
sr=48000
N=sr*11//2
score=np.zeros((N,2))
rand=np.random.default_rng(413)
def place(start,x,pan):
    i=round(start*sr)
    x=x[:N-i]
    score[i:i+len(x)] += x[:,None]*np.sqrt([1-pan,1+pan])
def note(at,f,g,decay,pan,attack=.012):
    t=np.arange(N-round(at*sr))/sr
    x=np.zeros_like(t)
    for ratio,level in ((1,1),(2.003,.32),(3.015,.12),(4.13,.061),(6.1,.022)):
        x+=level*np.sin(2*np.pi*f*ratio*t)*np.exp(-t*(ratio**.45)/decay)
    place(at,x*g*(1-np.exp(-t/attack)),pan)
# Air through the brass orbits. Filter noise in frequency space, moving from left to right.
for at,dur,pan,base in ((0,2.4,-.54,710),(.71,2.82,.5,1580),(1.83,1.87,-.25,2870)):
    t=np.arange(int(dur*sr))/sr
    f=np.fft.rfftfreq(len(t),1/sr)
    n=np.fft.irfft(np.fft.rfft(rand.normal(size=len(t)))*np.exp(-f/base)*(1-np.exp(-f/120)),len(t))
    place(at,.158*n*np.sin(np.pi*t/dur)**2,pan)
    place(at,.063*np.sin(2*np.pi*(37*t+12*t*t))*np.sin(np.pi*t/dur)**3,pan)
for i,f in enumerate((293.665,440,587.33,659.255,880)):
    note(.37+i*.555,f,.094,.72,(-1)**i*.46)
for at,p in ((1.09,-.6),(2.19,.6),(3.28,0)):
    note(at,1760,.044,.21,p,.001)
    note(at,98,.12,.27,p,.003)
for i,f in enumerate((73.416,146.83,220,293.665,369.994,440,659.255)):
    note(3.30+i*.022,f,.17/(1+i*.36),1.37,math.sin(i)*.45,.026)
t=np.arange(N)/sr
score*=np.clip((5.48-t)/.86,0,1)[:,None]**2
buf=io.BytesIO()
with wave.open(buf,'wb') as w:
    w.setparams((2,2,sr,0,'NONE','NONE'))
    w.writeframes((score*(24000/np.max(np.abs(score)))).astype('<i2').tobytes())
wav=buf.getvalue()
(work/'score.wav').write_bytes(wav)
# Fade both ends and add a restrained optical bloom.
target=work/'finish'
target.mkdir(exist_ok=True)
subprocess.run(['ffmpeg','-loglevel','error','-y','-framerate','24','-i',str(work/'%03d.jpg'),
    '-filter_complex','[0:v]split[original][glow];[glow]gblur=sigma=12[g];[original][g]blend=all_mode=screen:all_opacity=0.16,fade=in:0:10,fade=out:119:12',
    '-frames:v','132','-q:v','2','-start_number','0',str(target/'%03d.jpg')],check=True)
with Path('assets/loader/haasnoot.bin').open('wb') as out:
    out.write(struct.pack('<4sIII',b'GHS1',24,132,len(wav)))
    out.write(wav)
    for i in range(132):
        data=(target/('%03d.jpg'%i)).read_bytes()
        out.write(struct.pack('<I',len(data)))
        out.write(data)
subprocess.run(['ffmpeg','-loglevel','error','-y','-framerate','24','-i',str(target/'%03d.jpg'),
    '-i',str(work/'score.wav'),'-c:v','libx264','-preset','fast','-crf','16','-pix_fmt','yuv420p',
    '-c:a','aac','-b:a','192k','-movflags','+faststart',str(work/'Gillis-Haasnoot.mp4')],check=True)

