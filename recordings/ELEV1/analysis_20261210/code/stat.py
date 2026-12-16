import numpy as np
from scipy import signal
from rf5 import read_rf5
U='/mnt/user-data/uploads/rx/recordings/ELEV1/ArtUs_20261210/'
fs=40e6; dz=0.01925
X=np.array([I for _,I,_ in read_rf5(U+'13.13.03_10-12-2026_L15-7H40-A5-M1X_BF.bin')]).astype(float)
lc,zc,Rl,Ra=np.load('geom.npy')
Xm=X.mean(0); N=X-Xm
zs=slice(int(zc-0.6*Ra),int(zc+0.6*Ra)); cc=slice(int(lc-0.6*Rl),int(lc+0.6*Rl))
zb=zs; cb=slice(0,int(lc-1.7*Rl))
def sp(a): f,P=signal.welch(a,fs=fs,nperseg=64,axis=0); return f,P.mean(1)
f,Pc=sp(Xm[zs,cc]); f,Pb=sp(Xm[zb,cb]); f,Pn=sp(N[:,zs,cc].transpose(1,0,2).reshape(zs.stop-zs.start,-1))
ref=Pb.max()
print(' f MHz | static cyst | static bg | noise(cyst)  (dB rel bg peak)')
for i in range(0,len(f),2): print(f'{f[i]/1e6:5.1f} | {10*np.log10(Pc[i]/ref):7.1f} | {10*np.log10(Pb[i]/ref):7.1f} | {10*np.log10(Pn[i]/ref):7.1f}')
# lateral structure of static cyst content: correlation along lateral (fixed pattern would be same on all lines?)
c=Xm[zs,cc]; print('corr adjacent lines static cyst',np.mean([np.corrcoef(c[:,i],c[:,i+1])[0,1] for i in range(c.shape[1]-1)]).round(3),
 ' lines 10 apart',np.mean([np.corrcoef(c[:,i],c[:,i+10])[0,1] for i in range(c.shape[1]-10)]).round(3))
b_=Xm[zb,cb]; print('corr adjacent lines static bg',np.mean([np.corrcoef(b_[:,i],b_[:,i+1])[0,1] for i in range(b_.shape[1]-1)]).round(3))
