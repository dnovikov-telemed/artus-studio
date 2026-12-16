import numpy as np
from rf5 import read_rf5
fr=read_rf5('/mnt/user-data/uploads/rx/recordings/ELEV1/ArtUs_20261210/13.05.06_10-12-2026_L15-7H40-A5.bin')
S=np.array([I+1j*Q for h,I,Q in fr]); F,L,R=S.shape; dz=1540e3*25e-9/2; dx=0.1
lc,zc,Rl,Ra=np.load('geom.npy')
Z,X=np.meshgrid(np.arange(L),np.arange(R),indexing='ij'); r=np.hypot((X-lc)/Rl,(Z-zc)/Ra)
xmm=X*dx-19.2
bgm=(Z>=int(12.3/dz))&(Z<=int(18.4/dz))&(np.abs(X-lc)>1.6*Rl)&(np.abs(xmm-9.5)>2.5)
cm=r<0.7
Sm=S.mean(0); N=S-Sm; Pn=(np.abs(N)**2).mean(0)*F/(F-1); Ps=np.abs(Sm)**2-Pn/F
Pt=(np.abs(S)**2).mean(0)
ref=Pt[bgm].mean()
for nm,m in (('bg',bgm),('cyst r<.7',cm),('cyst r<.4',r<0.4)):
    print(f'{nm:10s} total {10*np.log10(Pt[m].mean()/ref):6.1f} dB | static(acoustic) {10*np.log10(max(Ps[m].mean(),1e-9)/ref):6.1f} | noise {10*np.log10(Pn[m].mean()/ref):6.1f}')
# noise vs depth along lateral full width
for z0 in (2,5,10,15,20,30,38):
    s=slice(int(z0/dz),int((z0+1)/dz))
    print(z0,'mm noise rel bg@15:',round(10*np.log10(Pn[s].mean()/ref),1),' signal:',round(10*np.log10(Pt[s].mean()/ref),1))
# phase drift check: is "noise" maybe coherent shift? correlation of N between adjacent frames
c=np.abs((N[0][cm]*np.conj(N[1][cm])).mean())/np.sqrt((np.abs(N[0][cm])**2).mean()*(np.abs(N[1][cm])**2).mean())
print('adjacent-frame noise corr in cyst',round(c,3))
