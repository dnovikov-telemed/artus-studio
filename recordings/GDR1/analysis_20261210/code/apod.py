import sys,numpy as np
sys.dont_write_bytecode=True
sys.path.insert(0,'/'.join(__file__.split('/')[:0])+sys.argv[1])
from apodization_workbench.core.bin_io import inspect_apod_bin, load_apod_bin
f=sys.argv[2]
info=inspect_apod_bin(f); print({k:v for k,v in info.items() if not hasattr(v,'shape')})
M=load_apod_bin(f).astype(float)   # 32 x 256, center->edge
print('shape',M.shape,'max',M.max(),'min',M.min())
p=0.2; c=1.54; dz=c*0.2/2   # mm per depth index (200 ns two-way)
xh=(np.arange(32)+0.5)*p
x=np.r_[-xh[::-1],xh]
def pattern_w6(w,z,f):
    lam=c/f; xs=np.linspace(-3,3,1201)
    P=np.abs(np.exp(1j*2*np.pi/lam*np.outer(xs,x)/z)@w); P/=P.max()
    m=P>=0.5; return xs[m].max()-xs[m].min()
print(' z mm  act  F#    wmax  wedge  sum    eff%  effN   alphaGauss  w6RX10  w6U10  w6RX13  w6U13')
for zi in [6,13,19,32,52,65,78,97,117,143,169,195,230,255]:
    z=zi*dz; wh=M[:,zi]; w=np.r_[wh[::-1],wh]
    act=(wh>0).sum()*2; F=z/(act*p) if act else np.inf
    effN=w.sum()**2/(w**2).sum() if w.sum()>0 else 0
    eff=effN/act*100 if act else 0
    u=np.r_[np.ones(act//2)[::-1],np.zeros(32-act//2)]; u=np.r_[u[::-1],u] if False else np.r_[np.r_[np.ones(act//2),np.zeros(32-act//2)][::-1],np.r_[np.ones(act//2),np.zeros(32-act//2)]]
    # gaussian sigma estimate in elements: w ~ exp(-(n/s)^2/2)
    a=wh[:act//2]; sig=np.nan
    if len(a)>3 and a[-1]>0: sig=np.sqrt(np.sum(a/a.max()*((np.arange(len(a))+0.5)**2))/np.sum(a/a.max()))
    print('%5.1f %4d %5.2f %6.0f %6.0f %6.0f %5.0f %5.1f %8.2f %7.3f %6.3f %7.3f %6.3f'%(z,act,F,wh.max(),a[-1] if len(a) else 0,w.sum(),eff,effN,sig/(act/2) if act else 0,
          pattern_w6(w,z,10),pattern_w6(u,z,10),pattern_w6(w,z,13.3),pattern_w6(u,z,13.3)))
np.save('/tmp/apod_M.npy',M)
