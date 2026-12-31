import numpy as np,sys
fs=44100;n=fs*8;t=np.arange(n)/fs
pad=sum(np.sin(2*np.pi*f*t+p) for f,p in((220,0),(277.2,1),(329.6,2),(440,.5),(1320,1.2)))*0.022
k=np.zeros(n)
for b in range(16):
    i=int(b*0.5*fs);m=int(.3*fs);tt=np.arange(m)/fs
    k[i:i+m]+=0.4*np.exp(-tt/.09)*np.sin(2*np.pi*(50*tt+ 60*.03*(1-np.exp(-tt/.03))))
np.array(pad+k,dtype='f4').tofile(sys.argv[1]+'/beat.f32');np.array(pad,dtype='f4').tofile(sys.argv[1]+'/pad.f32')
