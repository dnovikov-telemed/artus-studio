import numpy as np
out=np.load('pairs.npy',allow_pickle=True).item()
def fit(rv,gv,m):
    m=m&(gv>12)&(gv<240); A=np.c_[rv[m],np.ones(m.sum())]; k,b=np.linalg.lstsq(A,gv[m],rcond=None)[0]; return k,b,np.corrcoef(rv[m],gv[m])[0,1]
rv7,gv7,zz7=out[7]; k7,b7,_=fit(rv7,gv7,zz7>3)
print('кадр 7 (G60 DR66): k',round(k7,3),'b',round(b7,1))
print('\nTGC: сдвиг серого относительно кадра 7 по глубине (в дБ при 3.88 серого/дБ)')
for i in (8,9,10):
    rv,gv,zz=out[i]; d=gv-(k7*rv+b7)
    prof=[(z, np.median(d[(zz>=z-1)&(zz<z+1)])/3.88) for z in range(2,40,2)]
    print(i,' '.join(f'{z}:{v:+.1f}' for z,v in prof))
print('\nЧастота: подгонка по полосам глубины, корреляция raw-серый')
for i in (7,11,12):
    rv,gv,zz=out[i]
    for a,c in ((5,12),(12,20),(20,30)):
        k,b,cc=fit(rv,gv,(zz>=a)&(zz<c)); print(f'  кадр {i} {a}-{c} мм: k={k:.3f} b={b:6.1f} corr={cc:.2f}  серый ткани (медиана) {np.median(gv[(zz>=a)&(zz<c)]):.0f}  raw медиана {np.median(rv[(zz>=a)&(zz<c)]):.0f}')
