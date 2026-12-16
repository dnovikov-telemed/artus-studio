import sys,numpy as np
from scipy import ndimage as nd
sys.path.insert(0,'../../../ELEV1/analysis_20261210/code')
from rf5 import read_rf5
D='../../ArtUs_20261211/'
files=sys.argv[1:]
dz,dx=0.01925,0.1
def load(f):
    h,I,Q=read_rf5(D+f)[0]; E=np.hypot(I,Q)+0.5; return 20*np.log10(E)
def halfw(prof,step):
    p=prof-prof.max(); m=np.where(p>=-6)[0]; return (m.max()-m.min()+1)*step
for f in files:
    L=load(f); z=np.arange(L.shape[0])*dz; x=np.arange(L.shape[1])*dx
    # cyst: lowest smoothed region 10-22 mm
    S=nd.uniform_filter(L,(int(3/dz),int(3/dx))); r=(z>10)&(z<22)
    iz,ix=np.unravel_index(np.argmin(np.where(r[:,None],S,1e9)),S.shape)
    Zc,Xc=z[iz],x[ix]
    Z,X=np.meshgrid(z,x,indexing='ij'); R=np.hypot(Z-Zc,X-Xc)
    lin=10**(L/10)
    inside=R<2.0; ring=(R>4.0)&(R<6.0)
    floor=10*np.log10(lin[inside].mean()/lin[ring].mean())
    # background stats 12-19mm excluding cyst
    bg=(Z>12)&(Z<19)&(R>4.5)
    sig=L[bg].std()
    # lateral grain by depth (autocorr half width) on log, excluding cyst rows near
    out=[]
    for a,b in [(5,9),(12,19),(20,25),(28,36)]:
        m=(z>a)&(z<b); blk=L[m]; blk=blk-blk.mean(1,keepdims=True)
        ac=np.mean([np.correlate(r_,r_,'full') for r_ in blk[::4]],0); ac/=ac.max(); c=len(ac)//2
        out.append(np.argmax(ac[c:]<0.5)*dx*2)
    # bright points 23-28 mm: top 2 local maxima
    m=(z>22)&(z<29); sub=L[m]; zs=z[m]
    pts=[]
    sm=sub.copy()
    for k in range(3):
        i,j=np.unravel_index(np.argmax(sm),sm.shape)
        bgl=np.median(sub[max(0,i-100):i+100])
        latp=sub[i,max(0,j-30):j+31]; axp=sub[max(0,i-60):i+61,j]
        pts.append('z%.1f x%.1f +%.1fdB w%.2f/%.2f'%(zs[i],x[j],sub[i,j]-bgl,halfw(latp,dx),halfw(axp,dz)))
        sm[max(0,i-80):i+80,max(0,j-15):j+16]=-1e9
    print(f[32:-4],'| cyst z%.1f x%.1f floor %.1f dB | sigma %.2f | lat grain 5-9/12-19/20-25/28-36: %s | pts: %s'%(Zc,Xc,floor,sig,' '.join('%.2f'%v for v in out),' ; '.join(pts)))
