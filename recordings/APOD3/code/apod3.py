# APOD-3: U_F1p2 vs U_F1p2_x2 (beamformer transfer x2), 14.12.2026
import numpy as np,sys,glob
from scipy import ndimage as nd
sys.path.insert(0,r'../../ELEV1/analysis_20261210/code')
from rf5 import read_rf5
D='../'; dz,dx=0.01925,0.1
def load(tag):
    fn=glob.glob(D+'*-'+tag+'.bin')[0]; fr=read_rf5(fn)
    I=np.stack([a for _,a,_ in fr]); Q=np.stack([b for _,_,b in fr]); return I,Q
def noise(I,Q):
    Z=I+1j*Q; Dd=np.diff(Z,axis=0); return np.mean(np.abs(Dd)**2,axis=(0,2))/2   # complex noise power per depth
zs=[1,2,3,5,8,10,15,20,25,30,35,39]
aI,aQ=load('air_UF12_10'); bI,bQ=load('air_UF12x2_1')
na,nb=noise(aI,aQ),noise(bI,bQ); z=np.arange(len(na))*dz
def at(v,zc): m=(z>zc-0.5)&(z<zc+0.5); return v[m].mean()
print('AIR noise per component (counts):  z: '+' '.join('%5g'%q for q in zs))
print('  U_F1p2     '+' '.join('%5.2f'%np.sqrt(at(na,q)/2) for q in zs))
print('  U_F1p2_x2  '+' '.join('%5.2f'%np.sqrt(at(nb,q)/2) for q in zs))
print('  ratio dB   '+' '.join('%5.1f'%(10*np.log10(at(nb,q)/at(na,q))) for q in zs))
pI,pQ=load('M1X_UF12_10'); xI,xQ=load('M1X_UF12x2_10')
for nm,I,Q in [('U_F1p2',pI,pQ),('x2',xI,xQ)]:
    E=np.hypot(I,Q); print('%-7s max |I|,|Q| %d %d  max env %.0f  samples >=32000: %d'%(nm,np.abs(I).max(),np.abs(Q).max(),E.max(),int((np.abs(I)>=32000).sum()+(np.abs(Q)>=32000).sum())))
Pp=np.mean(pI**2+pQ**2,axis=(0,2)); Px=np.mean(xI**2+xQ**2,axis=(0,2))
print('PHANTOM level x2/U_F1p2 dB (mean power):  '+' '.join('%g:%.2f'%(q,10*np.log10(at(Px,q)/at(Pp,q))) for q in zs))
print('SNR U_F1p2 dB: '+' '.join('%g:%.1f'%(q,10*np.log10(at(Pp,q)/at(na,q))) for q in zs))
print('SNR x2     dB: '+' '.join('%g:%.1f'%(q,10*np.log10(at(Px,q)/at(nb,q))) for q in zs))
# position check and cyst
Lp=10*np.log10(np.mean(pI**2+pQ**2,0)+1); Lx=10*np.log10(np.mean(xI**2+xQ**2,0)+1)
c=np.corrcoef(Lp[200:1800].ravel(),Lx[200:1800].ravel())[0,1]; print('mean-image log corr (position): %.3f'%c)
S=nd.gaussian_filter(Lp,(3/dz/2.355*2,3/dx/2.355*2)); sub=S[int(8/dz):int(30/dz)]
iz,ix=np.unravel_index(np.argmin(sub),sub.shape); iz+=int(8/dz); print('cyst centre (from U_F1p2) z %.1f mm x %.1f mm'%(iz*dz,ix*dx))
for nm,I,Q in [('U_F1p2',pI,pQ),('x2',xI,xQ)]:
    P=np.mean(I**2+Q**2,0); r=int(1.2/dx); rz=int(1.2/dz)
    yy,xx=np.ogrid[:P.shape[0],:P.shape[1]]; inside=((yy-iz)/rz)**2+((xx-ix)/r)**2<=1
    band=(np.abs(yy-iz)<rz)&(np.abs(xx-ix)>int(6/dx))&(np.abs(xx-ix)<int(12/dx))
    print('%-7s cyst centre floor rel. tissue same depth: %.1f dB'%(nm,10*np.log10(P[inside].mean()/P[band].mean())))
