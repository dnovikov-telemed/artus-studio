import numpy as np
from scipy import signal
from rf5 import read_rf5
U='/mnt/user-data/uploads/rx/recordings/ELEV1/ArtUs_20261210/'
fs=40e6; dz=0.01925; dx=0.1; NT=64
X=np.array([I for _,I,_ in read_rf5(U+'13.13.03_10-12-2026_L15-7H40-A5-M1X_BF.bin')]).astype(float)
EH=np.load('env.npy')  # device Hilbert (TFC) 20 frames, other recording
F,L,R=X.shape
lc,zc,Rl,Ra=np.load('geom.npy')
Z,Xg=np.meshgrid(np.arange(L),np.arange(R),indexing='ij'); r=np.hypot((Xg-lc)/Rl,(Z-zc)/Ra); cm=r<0.7
bg=(Z>=int(12.3/dz))&(Z<=int(18.4/dz))&(np.abs(Xg-lc)>1.6*Rl)&(np.abs(Xg*0.1-19.2-9.5)>2.5)
cols=np.r_[0:int(lc-1.7*Rl), int(lc+1.7*Rl):R]
def fir(f1,f2):
    b=signal.firwin(NT,[f1,f2],pass_zero=False,fs=fs,window=('kaiser',5.0))
    q=np.round(b/np.abs(b).max()*(2**16-1))   # 17-bit signed
    return q/q.sum() if False else q/np.abs(np.fft.rfft(q,1024)).max()
def tfc(Xr,law):
    # law(z_mm)->(f1,f2); 256 rows over depth, nearest row per sample
    rows=np.linspace(0,L*dz,256); bands=[law(z) for z in rows]
    uniq={}; idx=np.zeros(L,int)
    for i,bd in enumerate(bands):
        key=(round(bd[0]/1e5),round(bd[1]/1e5)); uniq.setdefault(key,fir(*bd))
    keys=list(uniq); kmap={k:i for i,k in enumerate(keys)}
    rowkey=np.array([kmap[(round(b[0]/1e5),round(b[1]/1e5))] for b in bands])
    smp_row=np.minimum((np.arange(L)*dz/(L*dz)*255).round().astype(int),255)
    out=np.zeros_like(Xr)
    for k,i in kmap.items():
        y=signal.lfilter(uniq[k],[1],Xr,axis=1); y=np.roll(y,-(NT-1)//2,axis=1)  # linear-phase delay comp
        m=rowkey[smp_row]==i; out[:,m,:]=y[:,m,:]
    return np.abs(signal.hilbert(out,axis=1))
def hw(m,axis,step,maxk=40):
    m=m-m.mean(axis=axis,keepdims=True); n=m.shape[axis]; ac=[]
    for k in range(maxk):
        A=np.take(m,range(0,n-k),axis=axis); B=np.take(m,range(k,n),axis=axis); ac.append((A*B).mean())
    ac=np.array(ac)/ac[0]; k=np.argmax(ac<0.5); return (k-1+(ac[k-1]-0.5)/(ac[k-1]-ac[k]))*step
# wire at ~ (x=0? in unmirrored coordinates) find brightest point 24-29 mm
def wire(E):
    e=E.mean(0); s=e[int(24/dz):int(29/dz)]; i,j=np.unravel_index(np.argmax(s),s.shape); i+=int(24/dz)
    ax=20*np.log10(e[i-150:i+150,j]/e[i,j]+1e-9)
    above=np.where(ax>-6)[0]; a6=(above.max()-above.min())*dz
    above=np.where(ax>-20)[0]; a20=(above.max()-above.min())*dz
    lat=20*np.log10(e[i,max(0,j-40):j+40]/e[i,j]+1e-9); l6=np.ptp(np.where(lat>-6)[0])*dx
    return a6,a20,l6,i*dz,j*dx-19.2
def metrics(E,name):
    D=20*np.log10(np.maximum(E,1e-3)); mu=D[:,bg].mean()
    fl=D[:,r<0.4].mean()-mu; top=D[:,(r<0.9)&((Z-zc)/Ra<-1/3)].mean()-mu
    h1,_=np.histogram(D[:,cm],bins=200,range=(mu-80,mu+30)); h2,_=np.histogram(D[:,bg],bins=200,range=(mu-80,mu+30))
    g=1-np.minimum(h1/h1.sum(),h2/h2.sum()).sum()
    d0=D[0]; gs=[]
    for a,c in ((3,8),(12,19),(28,36)):
        blk=d0[int(a/dz):int(c/dz)]; blk=blk[:,cols] if 11<a<20 else blk
        gs.append((hw(blk,1,dx,20),hw(blk,0,dz)))
    # deep noise: temporal
    tm=E.mean(0); ts=E.std(0); dn=np.median((ts/tm)[int(33/dz):int(38/dz)])
    w=wire(E)
    print(f'{name:30s} пол {fl:6.1f} верх {top:6.1f} gCNR {g:.3f} σфон {D[:,bg].std():.2f} | зерно п/г 3-8 {gs[0][0]:.3f}/{gs[0][1]:.3f} 12-19 {gs[1][0]:.3f}/{gs[1][1]:.3f} 28-36 {gs[2][0]:.3f}/{gs[2][1]:.3f} | нить: ос −6/−20 дБ {w[0]:.3f}/{w[1]:.3f} поп −6 {w[2]:.2f} мм | шум 33-38мм std/mean {dn:.3f}')
    return D
metrics(EH,'прибор: штатный TFC (Hilbert)')
laws={
 'пост. 4-12':lambda z:(4e6,12e6),
 'пост. 4-10':lambda z:(4e6,10e6),
 'A: 4-12 → 4-10 c 8 мм':lambda z:(4e6, 12e6 if z<4 else (12e6-2e6*(z-4)/4 if z<8 else 10e6)),
 'B: A + глубже 25 мм → 4-9':lambda z:(4e6, 12e6 if z<4 else (12e6-2e6*(z-4)/4 if z<8 else (10e6 if z<25 else max(9e6,10e6-1e6*(z-25)/5)))),
 'C: 4-12 → 4-9.5 c 8 мм, глубже 25 → 3.5-8.5':lambda z:(4e6 if z<25 else 3.5e6, 12e6 if z<4 else (12e6-2.5e6*(z-4)/4 if z<8 else (9.5e6 if z<25 else max(8.5e6,9.5e6-1e6*(z-25)/5)))),
}
res={}
for k,law in laws.items():
    E=tfc(X,law); res[k]=E; metrics(E,k)
np.save('tfcB.npy',res['B: A + глубже 25 мм → 4-9'][0].astype(np.float32)); np.save('tfc412.npy',res['пост. 4-12'][0].astype(np.float32))
