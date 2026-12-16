import sys,numpy as np
from scipy import ndimage as nd
from scipy.interpolate import CubicSpline
sys.path.insert(0,'../../../ELEV1/analysis_20261210/code')
from rf5 import read_rf5
D='../../ArtUs_20261211/'
dz,dx=0.01925,0.1
def w6(p,step):
    xs=np.arange(len(p)); f=CubicSpline(xs,p); xf=np.linspace(0,len(p)-1,len(p)*20); pf=f(xf); pf-=pf.max()
    m=np.where(pf>=-6)[0]; return (xf[m.max()]-xf[m.min()])*step
def hw(ac,step):
    c=len(ac)//2; a=ac[c:]; i=np.argmax(a<0.5); return step*(i-1+(a[i-1]-0.5)/(a[i-1]-a[i]))
for f in sys.argv[1:]:
    h,I,Q=read_rf5(D+f)[0]; L=20*np.log10(np.hypot(I,Q)+0.5); z=np.arange(L.shape[0])*dz; x=np.arange(L.shape[1])*dx
    cols=np.r_[0:200,330:384]   # exclude cyst x~20-33 mm
    g=[]
    for a,b in [(5,9),(12,19),(20,25),(28,36)]:
        m=(z>a)&(z<b); blk=L[m][:,cols]; blk=blk-blk.mean(1,keepdims=True)
        ac=np.mean([np.correlate(r,r,'full') for r in blk[::3]],0); ac/=ac.max(); g.append(2*hw(ac,dx))
    res=[]
    for zc,xc in [(25.1,32.5),(25.4,20.7)]:
        iz=int(zc/dz); ix=int(xc/dx); win=L[iz-30:iz+30,ix-8:ix+9]; i,j=np.unravel_index(np.argmax(win),win.shape); iz+=i-30; ix+=j-8
        lat=np.mean(10**(L[iz-1:iz+2,ix-12:ix+13]/10),0); lat=10*np.log10(lat)
        res.append('%.2f mm'%w6(lat,dx))
    print(f[32:-4],'| lat grain FWHM 5-9/12-19/20-25/28-36 mm:',' '.join('%.3f'%v for v in g),'| point w(-6dB) 25.1/25.4 mm:',', '.join(res))
