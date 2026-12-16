import numpy as np
from scipy import signal, stats, ndimage as nd
exec(open('deconv.py').read().split("lawA=lambda")[0])
X3=X[:3]; nF=X3.shape[0]
NF=4096; fax=np.fft.fftfreq(NF,1/fs)
Xf=np.fft.fft(X3,NF,axis=1)
fco=np.load('fco_N32_n32.npy'); yh=np.convolve(fco,h); ein=np.argmax(np.abs(signal.hilbert(np.r_[h,np.zeros(len(yh)-len(h))]))); eout=np.argmax(np.abs(signal.hilbert(yh)))
Xd=np.roll(signal.lfilter(fco,[1],X3,axis=1),-(eout-ein),axis=1); Xdf=np.fft.fft(Xd,NF,axis=1)
def band(Xf_,fc,bw6):
    s=bw6/(2*np.sqrt(2*np.log(2))); W=np.where(fax>0,2*np.exp(-0.5*((fax-fc)/s)**2),0)
    a=np.fft.ifft(Xf_*W[None,:,None],axis=1)[:, :L]; return np.abs(a)**2
z0,z1=int(12/dz),int(19/dz)
colsE=None
def evalI(I,name):
    D=10*np.log10(I+1e-6); mu=D[:,bg].mean()
    fl=D[:,r<0.4].mean()-mu; top=D[:,(r<0.9)&((Z-zc)/Ra<-1/3)].mean()-mu
    h1,_=np.histogram(D[:,cm],bins=200,range=(mu-80,mu+30)); h2,_=np.histogram(D[:,bg],bins=200,range=(mu-80,mu+30)); g=1-np.minimum(h1/h1.sum(),h2/h2.sum()).sum()
    d0=D[0]; b=d0[z0:z1][:,cols]; loc=nd.gaussian_filter(d0,(1/dz,1/dx))[z0:z1][:,cols]
    nul=((b-loc)<-10).mean()*100
    # Edan grid
    De=nd.zoom(d0[::4],(1,0.1/0.151),order=1); ce=np.r_[0:int((lc-1.7*Rl)*0.1/0.151), int((lc+1.7*Rl)*0.1/0.151):De.shape[1]]
    be=De[int(12/0.077):int(19/0.077)][:,ce]; loce=nd.gaussian_filter(De,(1/0.077,1/0.151))[int(12/0.077):int(19/0.077)][:,ce]
    nule=((be-loce)<-10).mean()*100
    g1=(hw(b,1,dx,20),hw(b,0,dz)); g2=(hw(be,1,0.151,12),hw(be,0,0.077,12))
    bn=d0[int(3/dz):int(8/dz)]; gn=(hw(bn,1,dx,20),hw(bn,0,dz))
    print(f'{name:38s} σ {b.std():.2f} асим {stats.skew(b.ravel()):5.2f} провалы {nul:4.1f}% (сетка Edan {nule:4.1f}%) | зерно {g1[0]:.3f}/{g1[1]:.3f} (Edan-сетка {g2[0]:.3f}/{g2[1]:.3f}) 3-8мм {gn[0]:.3f}/{gn[1]:.3f} | пол {fl:5.1f} верх {top:5.1f} gCNR {g:.3f}')
print('ЦЕЛЬ Edan: σ 4.24 асим −0.99 провалы 1.8% (сетка Edan) зерно 0.237/0.093 (Edan-сетка); пол −29.8')
evalI(band(Xf,7.5e6,4.0e6),'1 полоса 7,5/4,0 (≈4-10)')
for fc,d,w in ((7.5e6,1.0e6,3.5e6),(7.5e6,1.25e6,3.5e6),(7.5e6,1.5e6,3.5e6),(7.5e6,1.0e6,3.0e6),(7.5e6,1.5e6,3.0e6)):
    I=(band(Xf,fc-d,w)+band(Xf,fc+d,w))/2
    evalI(I,f'2 полосы {(fc-d)/1e6:.2f}&{(fc+d)/1e6:.2f}, ширина {w/1e6:.1f}')
for d,w in ((1.0e6,3.0e6),(1.25e6,3.0e6)):
    I=(band(Xf,7.5e6-d,w)+band(Xf,7.5e6,w)+band(Xf,7.5e6+d,w))/3
    evalI(I,f'3 полосы шаг {d/1e6:.2f}, ширина {w/1e6:.1f}')
print('--- после деконволюции 32 отв.')
evalI(band(Xdf,7.5e6,4.5e6),'деконв, 1 полоса 7,5/4,5')
for d,w in ((1.25e6,3.5e6),(1.5e6,3.5e6),(1.5e6,4.0e6)):
    I=(band(Xdf,7.5e6-d,w)+band(Xdf,7.5e6+d,w))/2
    evalI(I,f'деконв, 2 полосы ±{d/1e6:.2f}, ширина {w/1e6:.1f}')
