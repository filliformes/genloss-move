import numpy as np,sys
D=sys.argv[1]+'/';fs=44100
L=lambda n:np.fromfile(D+n+'.f32','f4').astype(float)
db=lambda x:20*np.log10(max(x,1e-12))
rms=lambda x:np.sqrt(np.mean(x**2))
print('HISS rms dBFS, silent input')
for nz in(1,2):print(' GenLoss noise',nz,[(h,round(db(rms(L(f'g_hiss_{nz}_{h}')[fs:])),1)) for h in(8,32,64,96,127)])
print('Mello degrade: robust noise rms with DC .1 input; ticks/s')
for st in(0,5):
    o=[]
    for k in(0,25,50,75,100):
        x=L(f'm_deg_{st}_{k}')[fs:];x=x-np.median(x);r=1.4826*np.median(abs(x));tk=np.sum(abs(x)>max(8*r,1e-4))/19
        o.append((k,round(db(r),1),round(tk,2)))
    print(' style',st,o)
print(' Mello degrade 100 silent in:',db(rms(L('m_deg_silence'))))
print('WOW/FLUTTER cents (1 kHz demod): rms, peak, top line share of power')
def cents(x):
    n=len(x);t=np.arange(n)/fs;z=x*np.exp(-2j*np.pi*1000*t)
    w=np.hanning(883);w/=w.sum();m=2**20
    z=np.fft.ifft(np.fft.fft(z,m)*np.fft.fft(w,m))[:n][::21]
    p=np.unwrap(np.angle(z))[200:-200];f=np.diff(p)*2100/(2*np.pi)
    return 1200*np.log2(1+f/1000)
for nm in('wow','flt'):
    for w in(16,32,64,96,127):
        c=cents(L(f'g_{nm}_{w}'));P=abs(np.fft.rfft((c-c.mean())*np.hanning(len(c))))**2;fr=np.fft.rfftfreq(len(c),1/2100)
        i=P.argmax();cs=np.cumsum(P)/P.sum()
        print(' G',nm,w,'rms %.1f pk %.1f line %.2f 10-90%% band %.2f-%.2f Hz'%(c.std(),abs(c).max(),P[max(0,i-2):i+3].sum()/P.sum(),fr[(cs>.1).argmax()],fr[(cs>.9).argmax()]))
print('SATURATION 1 kHz -12 dBFS: level dB re in, H2, H3 dBc')
def thd(x):
    x=x[fs:fs*11];X=abs(np.fft.rfft(x*np.hanning(len(x))));g=lambda f:X[int(f*10)-3:int(f*10)+4].max()
    return round(db(g(1000)/(len(x)*.25*.25)),1),round(db(g(2000)/g(1000))),round(db(g(3000)/g(1000)))
print(' G',[(w,)+thd(L(f'g_sat_{w}')) for w in(0,32,50,64,96,127)])
for st in range(1,6):print(' M style',st,[(k,)+thd(L(f'm_sat_{st}_{k*25}')) for k in range(5)])
def resp(n):
    x=L(n)[900:900+32768];X=20*np.log10(abs(np.fft.rfft(x))/.01+1e-9);f=np.fft.rfftfreq(32768,1/fs);return f,X
def edges(n,ref=None):
    f,X=resp(n);b=(f>30)&(f<20000);pk=X[b].max() if ref is None else X[abs(f-ref).argmin()]
    ok=np.where(b&(X>pk-3))[0];return 'ref %.1f dB, -3dB %d..%d Hz, 10k %.1f'%(pk,f[ok[0]],f[ok[-1]],X[abs(f-10000).argmin()]-pk)
print('RESPONSE');
for k in range(13):print(' G model',k,edges(f'g_model_{k}',1000))
for s in range(1,6):print(' M style',s,edges(f'm_style_{s}',1000))
for k in range(9):print(' M dj',k,edges(f'm_dj_{k}'))
print('CRINKLE events/s, rms')
for w in(16,32,64,96,127):
    x=L(f'g_crk_{w}');e=np.abs(x).reshape(-1,441).max(1);a=e>1e-3;print(' G fail',w,round(np.sum(a[1:]&~a[:-1])/20,1),'pk',round(db(abs(x).max()),1))
print('MIX with unity dry, wow 45');a=L('noise_in');b=L('g_mix');r=[]
for s in range(fs*2,fs*18,8192):
    A=abs(np.fft.rfft(a[s:s+4096]*np.hanning(4096)));B=abs(np.fft.rfft(b[s:s+4096]*np.hanning(4096)));A=A.reshape(-1)[:1000];B=B[:1000]
    q=np.sqrt(np.array([(B[i:i+6]**2).sum()/(A[i:i+6]**2).sum() for i in range(10,990,6)]));r.append(20*np.log10(q/np.median(q)))
r=np.array(r);print(' comb: median deepest notch %.1f dB, spread p5..p95 %.1f..%.1f'%(np.median(r.min(1)),*np.percentile(r,[5,95])))
print('LIMITER Mello on beat+pad')
b=L('beat')
for k in(0,50,100):
    y=L(f'm_lim_{k}');n=min(len(y),len(b));m=abs(b[:n])>.02;g=20*np.log10(abs(y[:n][m]/b[:n][m])+1e-9);print(' lim',k,'max GR %.1f dB'%g.min(),'peak in',round(db(abs(b).max()),1))
