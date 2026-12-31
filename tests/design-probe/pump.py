# Prototype of the pump: Platform law (-35 dB threshold, Sustain = ratio), linked detector.
import numpy as np,sys,math
D=sys.argv[1]+'/';fs=44100;n=fs*4
mix=np.fromfile(D+'beat.f32','f4')[:n].astype(float);pad=np.fromfile(D+'pad.f32','f4')[:n].astype(float)
def hp(x,f,times=1):
    a=math.exp(-2*math.pi*f/fs)
    for _ in range(times):
        o=np.empty_like(x);p=y=0.
        for i,v in enumerate(x.tolist()):
            y=a*(y+v-p);p=v;o[i]=y
        x=o
    return x
def comp(det,sus,att,rel,thr=-35.):
    slope=sus;e=0.;ca=1-math.exp(-1/(att*fs));cr=1-math.exp(-1/(rel*fs));g=np.empty(n);G=0.
    dl=20*np.log10(abs(det)+1e-6)
    pk=-120.;d=math.exp(-1/(.010*fs));dd=20*math.log10(d)
    for i,v in enumerate(dl.tolist()):
        pk=v if v>pk else pk+dd
        t=-max(0.,pk-thr)*slope
        G+=(ca if t<G else cr)*(t-G);g[i]=G
    return g
def rep(name,g):
    w=g[fs*2:fs*4].reshape(4,-1);c=w.mean(0);print('%-46s gain dip %.1f dB, lowest at %3d ms, recovers half by %3d ms, mean GR %.1f'%(name,c.max()-c.min(),c.argmin()*1000//fs,(c.argmin()+(c[c.argmin():]>(c.max()+c.min())/2).argmax())*1000//fs,c.mean()))
print('peak kick+pad %.1f dBFS, pad rms %.1f'%(20*math.log10(abs(mix).max()),20*math.log10(np.sqrt(np.mean(pad**2)))))
for s in(.25,.5,.75,1.):rep('sustain %.2f att 5 rel 200, full-band detector'%s,comp(mix,s,.005,.2))
for r in(.05,.1,.2,.4,.8):rep('sustain .75 att 5 rel %d'%(r*1000),comp(mix,.75,.005,r))
for a in(.0005,.005,.03):rep('sustain .75 att %.1f rel 200'%(a*1000),comp(mix,.75,a,.2))
rep('detector 90 Hz high-passed (usual bus glue)',comp(hp(mix,90,2),.75,.005,.2))
h=hp(mix,600,4)
rep('song HP-filtered 600 Hz, detector AFTER filter',comp(h,.75,.005,.2))
rep('song HP-filtered 600 Hz, detector BEFORE filter',comp(mix,.75,.005,.2))
