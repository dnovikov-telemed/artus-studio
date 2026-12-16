import numpy as np
from scipy import ndimage as nd, stats
E=np.load('env.npy'); F,L,R=E.shape
dz=1540e3*25e-9/2; dx=0.1
D=20*np.log10(E+1e-3)           # F x L x R  (depth x lateral)
Dm=D.mean(0)
s=nd.uniform_filter(Dm,(41,5))
# search cyst near z 15, x -7
z0=int(15.6/dz); x0=int((-7+19.2)/dx)
lc,zc=x0,z0
for it in range(5):
    bg=np.median(s[int(12/dz):int(19/dz), :][:, np.r_[0:max(0,lc-60), min(R,lc+60):R]])
    fl=s[zc-20:zc+20,lc-3:lc+4].mean(); thr=(bg+fl)/2
    lat=s[zc,:]; ax=s[:,lc]
    l1=lc
    while lat[l1]<thr: l1-=1
    l2=lc
    while lat[l2]<thr: l2+=1
    a1=zc
    while ax[a1]<thr: a1-=1
    a2=zc
    while ax[a2]<thr: a2+=1
    lc=(l1+l2)//2; zc=(a1+a2)//2
print(f'cyst center x={lc*dx-19.2:.2f} mm z={zc*dz:.2f} mm; width {(l2-l1)*dx:.2f} mm, height {(a2-a1)*dz:.2f} mm; bg {bg:.1f} floor {fl:.1f} dB')
Rl=(l2-l1)/2; Ra=(a2-a1)/2
Z,X=np.meshgrid(np.arange(L),np.arange(R),indexing='ij')
x=(X-lc)/Rl; z=(Z-zc)/Ra; r=np.hypot(x,z)
# background: same depth band, lateral away from cyst by >1.6R, avoid small target at ~ +9.5
xmm=X*dx-19.2
bgm=(Z>=int(12.3/dz))&(Z<=int(18.4/dz))&(np.abs(X-lc)>1.6*Rl)&(np.abs(xmm-9.5)>2.5)
res=[]
for f in range(F):
    d=D[f]; b=d[bgm]; mu=b.mean(); sd=b.std()
    zone=lambda m: d[m].mean()-mu
    inner=r<0.9
    cy=d[r<0.7]
    h1,_=np.histogram(cy,bins=200,range=(mu-80,mu+30)); h2,_=np.histogram(b,bins=200,range=(mu-80,mu+30))
    g=1-np.minimum(h1/h1.sum(),h2/h2.sum()).sum()
    res.append([zone(r<0.4),zone((r>=.4)&(r<.7)),zone((r>=.7)&(r<.9)),zone(inner&(z<-1/3)),zone(inner&(z>1/3)),zone(inner&(x<-1/3)),zone(inner&(x>1/3)),sd,cy.std(),stats.skew(b),g])
res=np.array(res); m=res.mean(0); s_=res.std(0)
names=['центр<0.4','0.4-0.7','край0.7-0.9','верх','низ','лево','право','σ фона дБ','σ кисты дБ','skew фона','gCNR']
for n,a,b in zip(names,m,s_): print(f'{n:12s} {a:7.2f} ± {b:.2f}')
np.save('geom.npy',np.array([lc,zc,Rl,Ra]))
