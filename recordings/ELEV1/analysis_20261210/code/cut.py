import numpy as np
from scipy import signal
from rf5 import read_rf5
U='/mnt/user-data/uploads/rx/recordings/ELEV1/ArtUs_20261210/'
fs=40e6; dz=0.01925; dx=0.1
X=np.array([I for _,I,_ in read_rf5(U+'13.13.03_10-12-2026_L15-7H40-A5-M1X_BF.bin')]).astype(float)
lc,zc,Rl,Ra=np.load('geom.npy'); L,R=2075,384
Z,Xg=np.meshgrid(np.arange(L),np.arange(R),indexing='ij'); r=np.hypot((Xg-lc)/Rl,(Z-zc)/Ra); cm=r<0.7
bg=(Z>=int(12.3/dz))&(Z<=int(18.4/dz))&(np.abs(Xg-lc)>1.6*Rl)&(np.abs(Xg*0.1-19.2-9.5)>2.5)
cols=np.r_[0:int(lc-1.7*Rl), int(lc+1.7*Rl):R]
def hw(m,axis,step,maxk=40):
    m=m-m.mean(axis=axis,keepdims=True); n=m.shape[axis]; ac=[]
    for k in range(maxk):
        A=np.take(m,range(0,n-k),axis=axis); B=np.take(m,range(k,n),axis=axis); ac.append((A*B).mean())
    ac=np.array(ac)/ac[0]; k=np.argmax(ac<0.5); return (k-1+(ac[k-1]-0.5)/(ac[k-1]-ac[k]))*step
def run(f1,f2,nt=65):
    b=signal.firwin(nt,[f1,f2],pass_zero=False,fs=fs)
    y=signal.filtfilt(b,[1],X[:5],axis=1); E=np.abs(signal.hilbert(y,axis=1)); D=20*np.log10(np.maximum(E,1e-3))
    mu=D[:,bg].mean(); fl=D[:,r<0.4].mean()-mu; top=D[:,(r<0.9)&((Z-zc)/Ra<-1/3)].mean()-mu
    h1,_=np.histogram(D[:,cm],bins=200,range=(mu-80,mu+30)); h2,_=np.histogram(D[:,bg],bins=200,range=(mu-80,mu+30))
    g=1-np.minimum(h1/h1.sum(),h2/h2.sum()).sum()
    d0=D[0]; a=d0[int(12/dz):int(19/dz)][:,cols]; b2=d0[int(3/dz):int(8/dz)]
    print(f'BPF {f1/1e6:4.1f}-{f2/1e6:4.1f}: пол {fl:6.1f} верх {top:6.1f} gCNR {g:.3f} | зерно 3-8 мм {hw(b2,1,dx,20):.3f}/{hw(b2,0,dz):.3f}  12-19 мм {hw(a,1,dx,20):.3f}/{hw(a,0,dz):.3f}')
for f1,f2 in ((4e6,12e6),(4e6,11e6),(4e6,10e6),(4e6,9.5e6),(4e6,9e6),(4.5e6,8.5e6),(5e6,8e6)):
    run(f1,f2)
