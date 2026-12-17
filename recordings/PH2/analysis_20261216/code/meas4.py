import warnings; warnings.filterwarnings('ignore')
from meas3 import *
for name,D,step,guess in (('Edan',edan_db(1),(1/PX,1/PX),[(24.1,10.9),(24.5,30.2)]),('ArtUs',artus_db(1),(dz,dx),[(24.3,10.6),(24.3,31.9)])):
    S=nd.uniform_filter(D,(int(4/step[0]),int(4/step[1])))
    out=[]
    for k,(zg,xg) in enumerate(guess):
        z0,z1=int((zg-3)/step[0]),int((zg+3)/step[0]); x0,x1=int((xg-3)/step[1]),int((xg+3)/step[1])
        w=S[z0:z1,x0:x1]; iz,ix=np.unravel_index(np.argmin(w) if k==0 else np.argmax(w),w.shape)
        zc=(iz+z0)*step[0]; xc=(ix+x0)*step[1]
        Z,X=np.mgrid[0:D.shape[0],0:D.shape[1]]; rr=np.hypot(Z*step[0]-zc,X*step[1]-xc)
        inn=D[rr<3.5]; ring=D[(rr>7)&(rr<9)]
        out.append('%s (z %.1f, x %.1f): %+.1f dB'%('dark' if k==0 else 'bright',zc,xc,inn.mean()-ring.mean()))
    print(name,' | '.join(out))
