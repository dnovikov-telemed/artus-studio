import numpy as np
from scipy import signal
from rf5 import read_rf5
U='/mnt/user-data/uploads/rx/recordings/ELEV1/ArtUs_20261210/'
fs=40e6; dz=0.01925; dx=0.1
X100=np.array([I for _,I,_ in read_rf5(U+'13.13.03_10-12-2026_L15-7H40-A5-M1X_BF.bin')]).astype(float)
X10=np.array([I for _,I,_ in read_rf5(U+'13.23.05_10-12-2026_L15-7H40-A5-MX1-BF-minus10dB.bin')]).astype(float)
lc,zc,Rl,Ra=np.load('geom.npy'); L,R=2075,384
Z,Xg=np.meshgrid(np.arange(L),np.arange(R),indexing='ij'); r=np.hypot((Xg-lc)/Rl,(Z-zc)/Ra); cm=r<0.7
bg=(Z>=int(12.3/dz))&(Z<=int(18.4/dz))&(np.abs(Xg-lc)>1.6*Rl)&(np.abs(Xg*0.1-19.2-9.5)>2.5)
cols=np.r_[0:int(lc-1.7*Rl), int(lc+1.7*Rl):R]
# spectra over 3-25 mm, background columns
nf=256
def spec(x):
    f,P=signal.welch(x[:,int(3/dz):int(25/dz)][:,:,cols],fs=fs,nperseg=nf,axis=1); return f,P.mean((0,2))
f,P1=spec(X100); f,P2=spec(X10)
P1/=P1.max(); P2/=P2.max()
H=np.sqrt(P2/P1); H=np.where((f>3e6)&(f<13e6),H,0)
# limit gain, smooth
Hdb=20*np.log10(np.maximum(H,1e-3)); 
for i,(ff,h) in enumerate(zip(f,Hdb)):
    pass
print('equalizer gain dB at', [(round(ff/1e6,1),round(h,1)) for ff,h in zip(f[::8],Hdb[::8]) if 3e6<ff<13e6])
def design(Hmag,maxgain_db,nt=65):
    g=np.minimum(Hmag,10**(maxgain_db/20))
    # bandpass taper 4-12 MHz
    w=np.clip((f-3e6)/1.5e6,0,1)*np.clip((13e6-f)/1.5e6,0,1)
    g=g*w; g=g/np.max(g[(f>6e6)&(f<8e6)])
    return signal.firwin2(nt,f/(fs/2)*0+np.linspace(0,1,len(f)),g,window='hamming')
def hw(m,axis,step,maxk=40):
    m=m-m.mean(axis=axis,keepdims=True); n=m.shape[axis]; ac=[]
    for k in range(maxk):
        A=np.take(m,range(0,n-k),axis=axis); B=np.take(m,range(k,n),axis=axis); ac.append((A*B).mean())
    ac=np.array(ac)/ac[0]; k=np.argmax(ac<0.5); return (k-1+(ac[k-1]-0.5)/(ac[k-1]-ac[k]))*step
def run(Xr,b,name):
    y=signal.filtfilt(b,[1],Xr,axis=1); S=signal.hilbert(y,axis=1)
    E=np.abs(S); Dl=20*np.log10(np.maximum(E,1e-3)); F=len(S)
    Sm=S.mean(0); Pn=(np.abs(S-Sm)**2).mean(0)*F/(F-1); Pt=(np.abs(S)**2).mean(0); Pb=Pt[bg].mean()
    mu=Dl[:,bg].mean(); fl=Dl[:,r<0.4].mean()-mu
    top=Dl[:,(r<0.9)&((Z-zc)/Ra<-1/3)].mean()-mu
    d0=Dl[0]
    g=[(hw(d0[int(a/dz):int(c/dz)][:,cols] if 11<a<20 else d0[int(a/dz):int(c/dz)],1,dx,20),hw(d0[int(a/dz):int(c/dz)][:,cols] if 11<a<20 else d0[int(a/dz):int(c/dz)],0,dz)) for a,c in ((3,8),(12,19),(28,36))]
    ff,PP=signal.welch(y[0][int(10/dz):int(17/dz)][:,cols],fs=fs,nperseg=128,axis=0); PP=PP.mean(1); fc=(ff*PP).sum()/PP.sum()
    print(f'{name:34s} пол {fl:6.1f} верх {top:6.1f} | шум в кисте {10*np.log10(Pn[cm].mean()/Pb):6.1f} | центроид 10-17 {fc/1e6:4.2f} | зерно п/г 3-8 {g[0][0]:.3f}/{g[0][1]:.3f} 12-19 {g[1][0]:.3f}/{g[1][1]:.3f} 28-36 {g[2][0]:.3f}/{g[2][1]:.3f}')
bp=signal.firwin(65,[4e6,12e6],pass_zero=False,fs=fs)
run(X100,bp,'100 %, BPF 4-12 (база)')
run(X10,bp,'-10 дБ, BPF 4-12')
for mg in (6,10,14):
    run(X100,design(H,mg),f'100 %, эквалайзер (до +{mg} дБ)')
np.save('eqH.npy',np.c_[f,H])
