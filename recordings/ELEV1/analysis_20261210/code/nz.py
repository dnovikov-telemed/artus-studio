import numpy as np,sys
from rf5 import read_rf5
f=sys.argv[1]; fr=read_rf5(f); print(len(fr),'frames src',fr[0][0]['src'])
Z=np.stack([I+1j*Q for h,I,Q in fr])          # K x L x R
dz=0.01925; L=Z.shape[1]; z=np.arange(L)*dz
D=np.diff(Z,axis=0)                            # frame differences
noise=np.mean(np.abs(D)**2,axis=(0,2))/2       # per depth, temporal noise power
tot=np.mean(np.abs(Z)**2,axis=(0,2))
# correlation between consecutive frames (speckle stability)
cc=[np.abs(np.vdot(Z[k],Z[k+1]))/np.sqrt(np.vdot(Z[k],Z[k]).real*np.vdot(Z[k+1],Z[k+1]).real) for k in range(len(Z)-1)]
print('frame-to-frame complex corr: min %.4f median %.4f'%(min(cc),np.median(cc)))
def agc(zz): return np.interp(zz,[0,2.3,37,49.3],[18.8,26.7,44.8,46.0])
print(' z   noise_dB  sig_dB  SNR  AGC_dB  noise-AGC')
for zc in [1,2,3,4,5,6,8,10,12,15,18,20,22,25,28,30,33,35,37,39]:
    m=(z>zc-0.5)&(z<zc+0.5); n=10*np.log10(noise[m].mean()); s=10*np.log10(tot[m].mean())
    print('%4.0f %7.1f %7.1f %5.1f %6.1f %7.1f'%(zc,n,s,s-n,agc(zc),n-agc(zc)))
