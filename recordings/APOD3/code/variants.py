# VAR-1: processing variants on Hilbert I+Q (M1X_UF12_10, 14.12.2026), metrics vs Edan plank, blind-test images
import numpy as np,sys,glob,json,random
from scipy import ndimage as nd, stats
sys.path.insert(0,r'../../ELEV1/analysis_20261210/code'); sys.path.insert(0,r'../../../edan_chain')
from rf5 import read_rf5
import edan_chain as ec
from PIL import Image
dz,dx,fs=0.01925,0.1003,40.0
fr=read_rf5(glob.glob('../*M1X_UF12_10.bin')[0])[:3]
Zs=[(I+0.5)+1j*(Q+0.5) for _,I,Q in fr]; L,R=Zs[0].shape
z=np.arange(L)*dz; x=np.arange(R)*dx
calib=ec.load_profile(r'../../../edan_chain/calib_L15-7H40-A5_10MHz_P0_F18.csv'); target=ec.load_profile(r'../../../edan_chain/target_edan_L12-5HQ_F8-11.csv')
# --- variants -> intensity (power) image
fax=np.fft.fftfreq(4096,1/fs)
def subband(Z,fc,w6):
    s=w6/2.3548; W=np.exp(-0.5*((fax-fc)/s)**2)
    A=np.fft.ifft(np.fft.fft(Z,4096,axis=0)*W[:,None],axis=0)[:L]; return np.abs(A)**2
def g_int(P,fl,fa):  # gaussian smoothing of intensity, FWHM lateral/axial mm
    return nd.gaussian_filter(P,(fa/2.3548/dz,fl/2.3548/dx))
def lcc(P,k=0.68,K=12.0,fw=1.5):  # local contrast compression in dB with knee
    D=10*np.log10(P+1e-3); m=nd.gaussian_filter(D,(fw/2.3548/dz,fw/2.3548/dx)); d=D-m
    y=np.where(np.abs(d)<=K,k*d,np.sign(d)*(k*K+(np.abs(d)-K))); return 10**((m+y)/10)
V={}
V['A без обработки']=[np.abs(Z)**2 for Z in Zs]
V['B частотный компаунд 6,25+8,75 / 3,5']=[(subband(Z,6.25,3.5)+subband(Z,8.75,3.5))/2 for Z in Zs]
V['C сглаживание после Гильберта 0,10/0,05']=[g_int(np.abs(Z)**2,0.10,0.05) for Z in Zs]
V['D сжатие контраста k0,68 колено 12']=[lcc(np.abs(Z)**2) for Z in Zs]
# --- geometry: cyst (from APOD3), background columns, points
cz,cx=15.7,27.4
bgcols=(np.abs(x-cx)>7)
def hwfm(blk,axis,step):
    b=blk-blk.mean(axis=axis,keepdims=True); n=b.shape[axis]
    F=np.fft.rfft(b,2*n,axis=axis); ac=np.fft.irfft(np.abs(F)**2,axis=axis); ac=ac.mean(axis=1-axis); ac=ac[:n]/ac[0]
    i=np.argmax(ac<0.5); return 2*step*(i-1+(ac[i-1]-0.5)/(ac[i-1]-ac[i]))
D0=10*np.log10(V['A без обработки'][0]+1e-3)
mx=nd.maximum_filter(D0,size=(int(1/dz),int(1/dx))); loc=nd.gaussian_filter(D0,(2/dz,2/dx))
pk=np.argwhere((D0==mx)&(D0-loc>15)&(z[:,None]>4)&(z[:,None]<38)&(np.abs(x[None,:]-cx)>5))
pk=sorted(pk,key=lambda p:-D0[p[0],p[1]])[:4]
def w6(P,iz,ix):
    lat=P[iz-1:iz+2,max(ix-15,0):ix+16].mean(0); ax=P[max(iz-60,0):iz+61,ix-1:ix+2].mean(1)
    def wd(p,step):
        p=10*np.log10(p/p.max()+1e-9); f=np.interp(np.linspace(0,len(p)-1,len(p)*20),np.arange(len(p)),p); m=np.where(f>=-6)[0]; return (m.max()-m.min())/20*step
    return wd(lat,dx),wd(ax,dz)
res={}
print('ЦЕЛЬ Edan: σ 4,24 дБ; асим −0,99; провалы 1,8 % (сетка Edan); зерно 0,237/0,093 мм (сетка Edan); пол кисты −29,8 дБ')
print('точки (z,x мм):',[(round(z[p[0]],1),round(x[p[1]],1)) for p in pk])
for name,Ps in V.items():
    s=[];sk=[];nu=[];nue=[];gl=[];ga=[];gle=[];gae=[];fl=[]
    for P in Ps:
        D=10*np.log10(P+1e-3); m=(z>12)&(z<19); blk=D[m][:,bgcols]
        s.append(blk.std()); sk.append(stats.skew(blk.ravel()))
        locD=nd.gaussian_filter(D,(1/dz,1/dx)); nu.append(((D-locD)[m][:,bgcols]<-10).mean()*100)
        De=nd.zoom(10*np.log10(nd.uniform_filter1d(P,4,axis=0)[::4]+1e-3),(1,dx/0.151),order=1); ze=np.arange(De.shape[0])*dz*4; xe=np.arange(De.shape[1])*0.151
        me=(ze>12)&(ze<19); ce=np.abs(xe-cx)>7; locE=nd.gaussian_filter(De,(1/(4*dz),1/0.151)); nue.append(((De-locE)[me][:,ce]<-10).mean()*100)
        gl.append(hwfm(blk,1,dx)); ga.append(hwfm(blk,0,dz)); be=De[me][:,ce]; gle.append(hwfm(be,1,0.151)); gae.append(hwfm(be,0,4*dz))
        yy,xx=np.ogrid[:L,:R]; ins=((yy*dz-cz)/1.2)**2+((xx*dx-cx)/1.2)**2<=1; band=(np.abs(yy*dz-cz)<1.2)&(np.abs(xx*dx-cx)>6)&(np.abs(xx*dx-cx)<12)
        fl.append(10*np.log10(P[ins].mean()/P[band].mean()))
    pw=[w6(Ps[0],p[0],p[1]) for p in pk]
    r=dict(sigma=np.mean(s),skew=np.mean(sk),drop=np.mean(nu),drop_edan=np.mean(nue),grain=(np.mean(gl),np.mean(ga)),grain_edan=(np.mean(gle),np.mean(gae)),floor=np.mean(fl),points=pw); res[name]=r
    print(f"{name:42s} σ {r['sigma']:.2f} асим {r['skew']:5.2f} провалы {r['drop']:4.1f}% (Edan-сетка {r['drop_edan']:4.1f}%) | зерно {r['grain'][0]:.3f}/{r['grain'][1]:.3f} (Edan-сетка {r['grain_edan'][0]:.3f}/{r['grain_edan'][1]:.3f}) | пол {r['floor']:5.1f} | точки поперёк/глубина: "+', '.join('%.2f/%.2f'%w for w in pw))
# --- blind images (same chain for all: x = L - P_cal + T, G46 DR60, decimate depth x3 in intensity, lateral cubic to isotropic 0.0578 mm)
names=list(V.keys()); random.seed(20261214); order=names[:]; random.shuffle(order); key={}
for i,name in enumerate(order,1):
    P=nd.uniform_filter1d(V[name][0],3,axis=0)[1::3]; zz=np.arange(P.shape[0])*dz*3
    Lv=10*np.log10(P+1e-3); X=ec.to_x(Lv,dz*3,calib,target); X=nd.zoom(X,(1,dx/(dz*3)),order=3)
    G=ec.gray(X,zz,46.0,60.0); Image.fromarray(np.clip(G,0,255).astype(np.uint8)[:,::-1]).save('../variants/blind_%d.png'%i); key[i]=name
json.dump({'key':key,'metrics':{k:{kk:(list(vv) if isinstance(vv,tuple) else vv) for kk,vv in v.items()} for k,v in res.items()}},open('../variants/key_and_metrics.json','w'),ensure_ascii=False,indent=1,default=float)
print('blind images: ../variants/blind_1..4.png (key in key_and_metrics.json)')
