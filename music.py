"""Silent Night (F. X. Gruber, 1818, public domain) for a synthesised music box."""
import numpy as np, wave
R=44100; D=17.5; N=int(R*D); L=np.zeros((N+R*5,2)); rng=np.random.default_rng(4)
hz=lambda m:440*2**((m-69)/12)
def note(t,m,g,dec,pan,bell=.05):
    n=int(R*min(dec*4,6)); x=np.arange(n)/R; f=hz(m)
    y=sum(a*np.sin(2*np.pi*f*k*x)*np.exp(-x*k**.7/dec) for k,a in ((1,1),(2,.30),(3,.10),(5.4,bell)))*np.minimum(x/.004,1)*g
    i=int(t*R); e=min(len(L),i+n); y=y[:e-i]; L[i:e,0]+=y*(1-pan); L[i:e,1]+=y*pan
def pad(t,ms,d,g):
    x=np.arange(int(R*d))/R; env=np.sin(np.pi*np.clip(x/d,0,1))**.6*g; i=int(t*R); e=min(len(L),i+len(x))
    for m in ms:
        for c,q in ((0,.9985),(1,1.0015)):
            y=(np.sin(2*np.pi*hz(m)*q*x)+.22*np.sin(4*np.pi*hz(m)*q*x))*env; L[i:e,c]+=y[:e-i]
S=.6; b=2/3                                   # first beat; eight bars of 2 s, so bar 6 falls on the star
mel=[(0,1.5,79),(1.5,.5,81),(2,1,79),(3,3,76),(6,1.5,79),(7.5,.5,81),(8,1,79),(9,3,76),(12,2,86),(14,1,86),(15,3,83),(18,2,84),(20,1,84),(21,3,79)]
C=[48,[60,64,67]]; G=[43,[59,62,67]]
for i,(r,c) in enumerate([C,C,C,C,G,G,C,C]):
    t=S+2*i; g=.65+.35*min(1,i/4)+(.25 if i>=5 else 0)
    pad(t-.25,[r,r+12]+c,2.9,.021*g); note(t,r,.15*g,1.6,.5)
    for k in range(6): note(t+k*b/2+rng.normal(0,.005),([c[0],c[2],c[1]+12,c[2],c[0]+12,c[2]] if i<5 else [c[0]+12,c[2],c[1]+12,c[2]+12,c[0]+24,c[2]])[k],.045*g,.6,.3+.4*(k%2))
    if i>=3:                                  # soft sleigh bells
        for k in range(6):
            n=int(R*.16); x=np.arange(n)/R; y=sum(np.sin(2*np.pi*f*x+rng.random()*6) for f in (5230,6110,7340,8420))*np.exp(-x/.035)*(.010 if k%2 else .017)*g
            q=int((t+k*b/2)*R); L[q:q+n]+=np.stack([y*.8,y],1)
for q,d,m in mel:
    t=S+q*b+rng.normal(0,.004); note(t,m,.15,1.1,.5,.07)
    if q>=12: note(t,m-12,.05,1.0,.4)
for k in range(16): note(.2+k*.17,84+[0,2,4,7,9][k%5]+12*(k//10),.010,.5,rng.random())    # letters gathering
for k,m in enumerate((79,83,86,91,95,98,103)): note(10.42+k*.035,m,.055,1.5,.3+.06*k,.12)    # the star
n=int(R*2.8); ir=rng.normal(size=(n,2))*np.exp(-np.arange(n)/R/.62)[:,None]; ir[:int(.012*R)]=0
ir=np.apply_along_axis(lambda v:np.convolve(v,np.ones(9)/9,'same'),0,ir); ir/=np.sqrt((ir**2).sum(0))
M=2**21; wet=np.fft.irfft(np.fft.rfft(L,M,axis=0)*np.fft.rfft(ir,M,axis=0),M,axis=0)[:N]
o=L[:N]+wet*.45; o*=np.minimum(1,(D-np.arange(N)/R)/1.3)[:,None]**1.2; o=np.tanh(o/np.abs(o).max()*1.15)*.80
w=wave.open('music.wav','wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(R); w.writeframes((o*32767).astype('<i2').tobytes())
