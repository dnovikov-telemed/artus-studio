# NOISE-2: noise in air on Hilbert I+Q tap (14.12.2026). Usage: python noise_air.py file.bin
import numpy as np,sys
sys.path.insert(0,r'../../ELEV1/analysis_20261210/code')
from rf5 import read_rf5
f=sys.argv[1]; fr=read_rf5(f); h=fr[0][0]
print(f.split('/')[-1]); print('frames',len(fr),'src',h['src'],'L',h['L'],'R',h['R'],'fps',h['fps'])
I=np.stack([a for _,a,_ in fr]); Q=np.stack([b for _,_,b in fr])
Z=I+1j*Q; dz=0.01925; L=Z.shape[1]; z=np.arange(L)*dz
D=np.diff(Z,axis=0)
P=np.mean(np.abs(D)**2,axis=(0,2))/2          # complex noise power per sample, counts^2
comp=np.sqrt(P/2)                              # rms per component, counts
S=np.mean(np.abs(Z.mean(0))**2,axis=1)        # static part power (lens reverb)
print('mean I %.3f  mean Q %.3f  (truncation bias)'%(I.mean(),Q.mean()))
print('zeros |I+jQ|==0: %.2f %%'%(100*np.mean((I==0)&(Q==0))))
def agc(zz): return np.interp(zz,[0,2.3,37,49.3],[18.8,26.7,44.8,46.0])
print('  z  noise_dB  rms/comp  static_dB  AGC_dB')
for zc in [0.5,1,2,3,4,5,6,8,10,12,15,18,20,22,25,28,30,33,35,37,39]:
    m=(z>zc-0.5)&(z<zc+0.5)
    if not m.any(): continue
    print('%5.1f %7.1f %8.2f %9.1f %7.1f'%(zc,10*np.log10(P[m].mean()),comp[m].mean(),10*np.log10(S[m].mean()+1e-9),agc(zc)))
low=z[comp<1.0]; print('depths with noise < 1 count/comp: %s'%('none' if low.size==0 else '%.2f..%.2f mm (%d samples)'%(low.min(),low.max(),low.size)))
