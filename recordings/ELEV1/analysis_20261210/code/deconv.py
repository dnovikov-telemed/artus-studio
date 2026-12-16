import numpy as np
from scipy import signal
from scipy.linalg import solve_toeplitz
exec(open('tfc.py').read().split("metrics(EH,")[0])
fs=40e6
# ---- 1. pulse magnitude from speckle, 10-20 mm, background columns
seg=X[:, int(10/dz):int(20/dz)][:,:,cols]
f,P=signal.welch(seg,fs=fs,nperseg=128,axis=1); P=P.mean((0,2))
nfft=1024; ff=np.fft.rfftfreq(nfft,1/fs)
Pi=np.interp(ff,f,P); Pi=np.maximum(Pi,Pi.max()*1e-5)
# min-phase via cepstrum
logH=0.5*np.log(Pi); c=np.fft.irfft(logH,nfft)
fold=np.zeros(nfft); fold[0]=c[0]; fold[1:nfft//2]=2*c[1:nfft//2]; fold[nfft//2]=c[nfft//2]
Hmin=np.exp(np.fft.rfft(fold)); h=np.fft.irfft(Hmin,nfft)[:96]; h/=np.abs(h).max()
env=np.abs(signal.hilbert(np.r_[np.zeros(32),h,np.zeros(32)])); e_db=20*np.log10(env/env.max()+1e-9)
pk=np.argmax(env); 
def ext(e,lev):
    a=pk
    while a>0 and e[a-1]>lev: a-=1
    b=pk
    while b<len(e)-1 and e[b+1]>lev: b+=1
    return (pk-a)*dz,(b-pk)*dz
print('min-phase pulse estimate: −6 дБ выше/ниже',[round(v,3) for v in ext(e_db,-6)],' −20 дБ',[round(v,3) for v in ext(e_db,-20)])
np.save('h_min.npy',h)
# ---- 2. desired pulse: zero-phase gaussian band
def desired(fc,bw6,n=96):
    sig=bw6/(2*np.sqrt(2*np.log(2)))
    D=np.exp(-0.5*((ff-fc)/sig)**2); d=np.fft.irfft(D,nfft); d=np.roll(d,n//2)[:n]; return d/np.abs(d).max()
def shaping(h,d,N,eps):
    # least squares f (len N) s.t. conv(f,h) ~ d delayed by k; choose best k
    L2=len(h)+N-1
    H=np.zeros((L2,N))
    for i in range(N): H[i:i+len(h),i]=h
    best=None
    for k in range(0,L2-len(d)+1,2):
        dd=np.zeros(L2); dd[k:k+len(d)]=d
        A=H.T@H+eps*np.trace(H.T@H)/N*np.eye(N); fco=np.linalg.solve(A,H.T@dd)
        err=np.sum((H@fco-dd)**2)/np.sum(dd**2)
        if best is None or err<best[0]: best=(err,k,fco)
    return best
def apply(fco,Xr,delay):
    y=signal.lfilter(fco,[1],Xr,axis=1); y=np.roll(y,-delay,axis=1)
    return np.abs(signal.hilbert(y,axis=1))
def wire_prof(E):
    e=E.mean(0); s=e[int(24/dz):int(29/dz)]; i,j=np.unravel_index(np.argmax(s),s.shape); i+=int(24/dz)
    p=20*np.log10(e[i-80:i+80,j-1:j+2].mean(1)/e[i,j]); k=80
    def ex(lev):
        a=k
        while a>0 and p[a-1]>lev: a-=1
        b=k
        while b<len(p)-1 and p[b+1]>lev: b+=1
        return (k-a)*dz,(b-k)*dz
    return ex(-6),ex(-12)
def M(E,name):
    D=20*np.log10(np.maximum(E,1e-3)); mu=D[:,bg].mean()
    fl=D[:,r<0.4].mean()-mu; top=D[:,(r<0.9)&((Z-zc)/Ra<-1/3)].mean()-mu; bot=D[:,(r<0.9)&((Z-zc)/Ra>1/3)].mean()-mu
    # top rim band: inside cyst, 0.25-0.9 mm below upper edge, central third laterally
    h1,_=np.histogram(D[:,cm],bins=200,range=(mu-80,mu+30)); h2,_=np.histogram(D[:,bg],bins=200,range=(mu-80,mu+30))
    g=1-np.minimum(h1/h1.sum(),h2/h2.sum()).sum(); d0=D[0]; gs=[]
    for a,c2 in ((3,8),(12,19),(28,36)):
        blk=d0[int(a/dz):int(c2/dz)]; blk=blk[:,cols] if 11<a<20 else blk; gs.append((hw(blk,1,dx,20),hw(blk,0,dz)))
    tm=E.mean(0); ts=E.std(0); nz=10*np.log10(((ts**2)[cm]).mean()/((tm**2)[bg]).mean())
    w=wire_prof(E)
    print(f'{name:28s} пол {fl:6.1f} верх {top:6.1f} низ {bot:6.1f} (верх−низ {top-bot:4.1f}) gCNR {g:.3f} σфон {D[:,bg].std():.2f} | зерно 3-8 {gs[0][0]:.3f}/{gs[0][1]:.3f} 12-19 {gs[1][0]:.3f}/{gs[1][1]:.3f} 28-36 {gs[2][0]:.3f}/{gs[2][1]:.3f} | нить −6 {w[0][0]:.2f}/{w[0][1]:.2f} −12 {w[1][0]:.2f}/{w[1][1]:.2f} | шум в кисте {nz:.1f}')
lawA=lambda z:(4e6, 12e6 if z<4 else (12e6-2e6*(z-4)/4 if z<8 else 10e6))
M(tfc(X,lambda z:(4e6,12e6)),'BPF 4-12 (симм. 64)')
M(tfc(X,lawA),'закон A (симм. 64)')
for fc,bw in ((7.5e6,4.5e6),(7.5e6,5.5e6)):
    d=desired(fc,bw)
    for N in (32,64):
        for eps in (1e-3,1e-2):
            err,k,fco=shaping(h,d,N,eps)
            delay=k+len(d)//2 - int(np.argmax(np.abs(signal.hilbert(h)))) if False else None
            # delay: align output pulse peak with input pulse peak
            yh=np.convolve(fco,h); ein=np.argmax(np.abs(signal.hilbert(np.r_[h,np.zeros(len(yh)-len(h))]))); eout=np.argmax(np.abs(signal.hilbert(yh)))
            E=apply(fco,X,eout-ein)
            M(E,f'деконв. N={N} цель {fc/1e6:.1f}/{bw/1e6:.1f} ε={eps:g} (ош {err:.2f})')
