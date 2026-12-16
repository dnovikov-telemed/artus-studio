import numpy as np
from scipy import signal
from rf5 import read_rf5
U='/mnt/user-data/uploads/rx/recordings/ELEV1/ArtUs_20261210/'
fs=40e6
for nm,fn in (('100%','13.13.03_10-12-2026_L15-7H40-A5-M1X_BF.bin'),('-10dB','13.23.05_10-12-2026_L15-7H40-A5-MX1-BF-minus10dB.bin')):
    X=np.array([I for _,I,_ in read_rf5(U+fn)]).astype(float); Xm=X.mean(0); N=X-Xm
    lc,zc,Rl,Ra=np.load('geom.npy')
    zs=slice(int(zc-0.6*Ra),int(zc+0.6*Ra)); cc=slice(int(lc-0.6*Rl),int(lc+0.6*Rl)); cb=np.r_[0:int(lc-1.7*Rl), int(lc+1.7*Rl):300]
    def sp(a,n=128): f,P=signal.welch(a,fs=fs,nperseg=n,noverlap=n//2,axis=0,window='hann'); return f,P.mean(1)
    f,Pc=sp(Xm[zs,cc],64); f,Pb=sp(Xm[zs][:,cb],64); f,Pn=sp(N[:,zs,cc].transpose(1,0,2).reshape(zs.stop-zs.start,-1)/np.sqrt(20),64)
    print(nm,' f, МГц : киста/фон статич. (дБ) | шум усредн./фон')
    for i in range(len(f)):
        if 4e6<=f[i]<=14e6: print(f'   {f[i]/1e6:5.2f}: {10*np.log10(Pc[i]/Pb[i]):6.1f} | {10*np.log10(Pn[i]/Pb[i]):6.1f}')
print('c/p =',1540/0.2e-3/1e6,'МГц')
