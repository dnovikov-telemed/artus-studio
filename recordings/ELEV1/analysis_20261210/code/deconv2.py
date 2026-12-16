import numpy as np
exec(open('deconv.py').read().split("lawA=lambda")[0])
for n in (32,48):
    d=desired(7.5e6,4.5e6,n)
    for N in (32,64):
        err,k,fco=shaping(h,d,N,1e-2)
        yh=np.convolve(fco,h); ein=np.argmax(np.abs(signal.hilbert(np.r_[h,np.zeros(len(yh)-len(h))]))); eout=np.argmax(np.abs(signal.hilbert(yh)))
        np.save(f'fco_N{N}_n{n}.npy',fco)
        M(apply(fco,X,eout-ein),f'деконв. N={N}, цель {n} отсч. (ош {err:.2f})')
