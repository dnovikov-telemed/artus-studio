import numpy as np
from scipy import signal
from rf5 import read_rf5
U='/mnt/user-data/uploads/rx/recordings/ELEV1/ArtUs_20261210/'
files={'H100':'13.05.06_10-12-2026_L15-7H40-A5.bin','H-10':'13.05.06_10-12-2026_L15-7H40-A5-minus10db.bin',
       'BF100':'13.13.03_10-12-2026_L15-7H40-A5-M1X_BF.bin','BF-10':'13.23.05_10-12-2026_L15-7H40-A5-MX1-BF-minus10dB.bin'}
fs=40e6; dz=0.01925; dx=0.1
lc,zc,Rl,Ra=np.load('geom.npy'); L,R=2075,384
Z,X=np.meshgrid(np.arange(L),np.arange(R),indexing='ij'); r=np.hypot((X-lc)/Rl,(Z-zc)/Ra); cm=r<0.7
bg=(Z>=int(12.3/dz))&(Z<=int(18.4/dz))&(np.abs(X-lc)>1.6*Rl)&(np.abs(X*0.1-19.2-9.5)>2.5)
cols=np.r_[0:int(lc-1.7*Rl), int(lc+1.7*Rl):R]
def hw(m,axis,step,maxk=40):
    m=m-m.mean(axis=axis,keepdims=True); n=m.shape[axis]; ac=[]
    for k in range(maxk):
        A=np.take(m,range(0,n-k),axis=axis); B=np.take(m,range(k,n),axis=axis); ac.append((A*B).mean())
    ac=np.array(ac)/ac[0]; k=np.argmax(ac<0.5); return (k-1+(ac[k-1]-0.5)/(ac[k-1]-ac[k]))*step
b=signal.firwin(65,[4e6,12e6],pass_zero=False,fs=fs)
D={}
for k,f in files.items():
    fr=read_rf5(U+f); h=fr[0][0]
    if h['src']==4: S=np.array([I+1j*Q for _,I,Q in fr])
    else: S=signal.hilbert(signal.filtfilt(b,[1],np.array([I for _,I,_ in fr]).astype(float),axis=1),axis=1)
    D[k]=(h,S)
    print(k,'src',h['src'],'fps',h['fps'],'ftx',h['ftx'],'frames',len(fr))
ref={}
print()
for k,(h,S) in D.items():
    E=np.abs(S); Dl=20*np.log10(np.maximum(E,0.5)); F=len(S)
    Sm=S.mean(0); Pn=(np.abs(S-Sm)**2).mean(0)*F/(F-1); Pt=(np.abs(S)**2).mean(0); Pbg=Pt[bg].mean()
    Ps=np.abs(Sm)**2-Pn/F
    mu=Dl[:,bg].mean(); fl=Dl[:,r<0.4].mean()-mu
    top=Dl[:,(r<0.9)&((Z-zc)/Ra<-1/3)].mean()-mu; bot=Dl[:,(r<0.9)&((Z-zc)/Ra>1/3)].mean()-mu
    sbg=np.mean([d[bg].std() for d in Dl]); scy=np.mean([d[cm].std() for d in Dl])
    blk=Dl[0][int(12/dz):int(19/dz)][:,cols]; blk2=Dl[0][int(3/dz):int(8/dz)]; blk3=Dl[0][int(28/dz):int(36/dz)]
    print(f'{k:6s} уровень фона {10*np.log10(Pbg):5.1f} дБ | пол {fl:6.1f} верх {top:6.1f} низ {bot:6.1f} | акуст.в кисте {10*np.log10(max(Ps[cm].mean(),1e-9)/Pbg):6.1f} шум в кисте {10*np.log10(Pn[cm].mean()/Pbg):6.1f} шум в фоне {10*np.log10(Pn[bg].mean()/Pbg):6.1f} | σ фон {sbg:4.2f} киста {scy:4.2f}')
    print(f'       зерно поп/глуб: 3-8мм {hw(blk2,1,dx,20):.3f}/{hw(blk2,0,dz):.3f}  12-19мм {hw(blk,1,dx,20):.3f}/{hw(blk,0,dz):.3f}  28-36мм {hw(blk3,1,dx,20):.3f}/{hw(blk3,0,dz):.3f}')
# position check
for a,bk in (('H100','H-10'),('BF100','BF-10'),('H100','BF-10')):
    da=20*np.log10(np.maximum(np.abs(D[a][1][0]),0.5)); db=20*np.log10(np.maximum(np.abs(D[bk][1][0]),0.5))
    print('корр',a,bk, round(np.corrcoef(da[200:1900].ravel(),db[200:1900].ravel())[0,1],3))
# spectra of BF
print()
for k in ('BF100','BF-10'):
    fr=read_rf5(U+files[k]); x=np.array([I for _,I,_ in fr]).astype(float)
    print(k,'RF max',np.abs(x).max())
    for z0,z1 in ((1,8),(10,17),(17,25),(29,38)):
        f,P=signal.welch(x[:,int(z0/dz):int(z1/dz)],fs=fs,nperseg=128,axis=1); P=P.mean((0,2))
        fc=(f*P).sum()/P.sum(); bw=np.sqrt(((f-fc)**2*P).sum()/P.sum()); Pd=10*np.log10(P/P.max())
        band=f[Pd>-6]; hi=10*np.log10(P[f>12.5e6].sum()/P.sum()); lo=10*np.log10(P[(f>0.5e6)&(f<4e6)].sum()/P.sum())
        print(f'  {z0}-{z1} мм: центроид {fc/1e6:5.2f} МГц, rms {bw/1e6:4.2f}, −6 дБ {band.min()/1e6:4.1f}–{band.max()/1e6:4.1f}, пик {f[P.argmax()]/1e6:4.2f}, доля >12.5 МГц {hi:5.1f} дБ, 0.5–4 МГц {lo:5.1f} дБ')
