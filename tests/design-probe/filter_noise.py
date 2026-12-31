# Design check: (1) hiss through a 16-bit output, (2) LP > BP > HP sweep against a type switch.
import numpy as np
fs=44100;rng=np.random.default_rng(1);db=lambda x:20*np.log10(np.maximum(x,1e-12))
print('1. hiss asked (dBFS rms) -> after rounding to 16 bits, share of non-zero samples')
for d in(-105,-100,-96,-93,-90,-84,-78):
    y=np.round(rng.standard_normal(fs*4)*10**(d/20)*32767)/32768
    print('  %4d -> %6.1f  %3.0f%%'%(d,db(np.sqrt(np.mean(y**2))),100*np.mean(y!=0)))
print('   knob law, 1..100%% = -90..-28 dB: %s'%[(k,round(-90+62*(k-1)/99,1)) for k in(1,5,10,15,25,50,75,100)])
f=np.geomspace(20,20000,6000);P=np.ones_like(f)/len(f)          # pink: equal power per octave
lp=lambda c:1/np.sqrt(1+(f/c)**12);hp=lambda c:1/np.sqrt(1+(c/f)**12)   # 6-pole Butterworth, -3 dB at c
def shape(s,fc,w=1.5):
    lo=fc/2**w;top=22000.
    if s<=.5:t=s*2;h=10*(lo/10)**t;l=fc
    else:t=s*2-1;h=lo*(fc/lo)**t;l=fc*(top/fc)**t
    return lp(l)*hp(h)
lev=lambda H:10*np.log10((P*H**2).sum())
def edge(H):
    ok=np.where(H>H.max()/2**.5)[0];return '%5.0f-%5.0f Hz'%(f[ok[0]],f[ok[-1]])
for fc in(300,800,2500):
    print('2. cutoff',fc)
    for s in(0,.1,.2,.3,.4,.5,.6,.7,.8,.9,1):
        H=shape(s,fc);print('  shape %3.0f%%  %s  centre loss %4.1f dB  pink level %5.1f dB'%(s*100,edge(H),-db(H.max()),lev(H)))
    S=np.array([lev(shape(k/100,fc)) for k in range(101)]);print('  largest change per 1%% step %.2f dB; switch LP to BP jumps %.1f dB, BP to HP %.1f dB'%(abs(np.diff(S)).max(),S[50]-S[0],S[100]-S[50]))
H=shape(0,18000);print('neutral (shape 0, cutoff 18k): %.2f dB at 10k, %.2f dB at 15k, %.2f at 40 Hz'%tuple(db(H[abs(f-q).argmin()]) for q in(10000,15000,40)))
