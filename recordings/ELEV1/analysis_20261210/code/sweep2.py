import numpy as np
exec(open('tfc.py').read().split("metrics(EH,")[0])
X5=X[:5]
print('f1  f2 | пол  верх gCNR | зерно 3-8 п/г | 12-19 п/г | 28-36 п/г')
for f1 in (4e6,5e6,5.5e6,6e6):
    for f2 in (9e6,10e6,11e6):
        E=tfc(X5,lambda z:(f1,f2)); D=20*np.log10(np.maximum(E,1e-3)); mu=D[:,bg].mean()
        fl=D[:,r<0.4].mean()-mu; top=D[:,(r<0.9)&((Z-zc)/Ra<-1/3)].mean()-mu
        h1,_=np.histogram(D[:,cm],bins=200,range=(mu-80,mu+30)); h2,_=np.histogram(D[:,bg],bins=200,range=(mu-80,mu+30))
        g=1-np.minimum(h1/h1.sum(),h2/h2.sum()).sum(); d0=D[0]; gs=[]
        for a,c in ((3,8),(12,19),(28,36)):
            blk=d0[int(a/dz):int(c/dz)]; blk=blk[:,cols] if 11<a<20 else blk; gs.append((hw(blk,1,dx,20),hw(blk,0,dz)))
        print(f'{f1/1e6:3.1f} {f2/1e6:4.1f} | {fl:5.1f} {top:5.1f} {g:.3f} | {gs[0][0]:.3f}/{gs[0][1]:.3f} | {gs[1][0]:.3f}/{gs[1][1]:.3f} | {gs[2][0]:.3f}/{gs[2][1]:.3f}')
