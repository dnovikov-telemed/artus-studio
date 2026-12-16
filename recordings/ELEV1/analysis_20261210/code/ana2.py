import numpy as np
from scipy import ndimage as nd
E=np.load('env.npy'); F,L,R=E.shape; dz=1540e3*25e-9/2; dx=0.1
D=20*np.log10(E+1e-3); lc,zc,Rl,Ra=np.load('geom.npy')
Z,X=np.meshgrid(np.arange(L),np.arange(R),indexing='ij'); r=np.hypot((X-lc)/Rl,(Z-zc)/Ra)
xmm=X*dx-19.2
bgm=(Z>=int(12.3/dz))&(Z<=int(18.4/dz))&(np.abs(X-lc)>1.6*Rl)&(np.abs(xmm-9.5)>2.5)
cm=r<0.7
# temporal: correlation of log-env inside cyst between frames 0 and k, and noise estimate
a=D[0][cm]; 
print('corr cyst f0-f1,f10:', [round(np.corrcoef(a,D[k][cm])[0,1],3) for k in (1,10,19)])
tm=E.mean(0); tsd=E.std(0)
print('temporal SNR (mean/std of env) cyst median', np.median(tm[cm]/tsd[cm]).round(1),' bg', np.median(tm[bgm]/tsd[bgm]).round(1))
Dm=20*np.log10(tm)
# percentiles relative to bg mean (single frame vs mean)
for name,d in (('frame0',D[0]),('mean20',Dm)):
    mu=d[bgm].mean(); c=d[cm]-mu
    print(name,'cyst pct 50/90/99:',np.percentile(c,[50,90,99]).round(1),' frac > -20dB:',round((c>-20).mean()*100,2),'% > -15:',round((c>-15).mean()*100,2),'%')
# speckle autocorr half-width on log image in bg band
def hw(m,axis,step,maxk=60):
    m=m-m.mean(axis=axis,keepdims=True); n=m.shape[axis]; ac=[]
    for k in range(maxk):
        A=np.take(m,range(0,n-k),axis=axis); B=np.take(m,range(k,n),axis=axis); ac.append((A*B).mean())
    ac=np.array(ac)/ac[0]; k=np.argmax(ac<0.5); return (k-1+(ac[k-1]-0.5)/(ac[k-1]-ac[k]))*step
for z0 in (3,6,9,12,15,18,21,24,27,30,33,36):
    s0,s1=int(z0/dz),int((z0+3)/dz)
    cols=np.r_[0:int(lc-1.7*Rl), int(lc+1.7*Rl):R] if 11<z0<20 else np.arange(R)
    blk=D[0][s0:s1][:,cols]
    blk2=D[0][s0:s1:4][:, cols][:, ::1]  # Edan-like axial 0.077
    print(f'{z0:2d}-{z0+3:2d} mm: lat {hw(blk,1,dx,20):.3f} ax {hw(blk,0,dz):.3f} | ax on 0.077 grid {hw(blk2,0,dz*4,12):.3f}  mean dB {blk.mean():.1f} sd {blk.std():.2f}')
