import numpy as np
from PIL import Image
from scipy import ndimage as nd
B='/mnt/user-data/uploads/rx/recordings/GDR1/Edan_20261210/-20261126191526-/Media/'
meta={1:(46,60,'8~11'),2:(46,72,'8~11'),3:(46,84,'8~11'),4:(46,96,'8~11'),5:(40,66,'8~11'),6:(50,66,'8~11'),7:(60,66,'8~11'),
      8:(60,66,'TGC+'),9:(60,66,'TGC−'),10:(60,66,'TGC−?'),11:(60,66,'7~11'),12:(60,66,'5~8')}
x0,x1,y0,y1=161,889,122,885
out={}
for i in range(1,13):
    r=np.load(f'raw{i:02d}.npy')            # L x S
    L,S=r.shape
    g=np.asarray(Image.open(B+f'{i:08d}.bmp').convert('L')).astype(float)
    rs=nd.gaussian_filter(r,(3,6)); gs=nd.gaussian_filter(g,(6,6))
    ll,ss=np.meshgrid(np.arange(5,L-5,2),np.arange(int(S*0.08),int(S*0.97),3),indexing='ij')
    X=x0+(ll+0.5)/L*(x1-x0); Y=y0+(ss+0.5)/S*(y1-y0)
    gv=nd.map_coordinates(gs,[Y.ravel(),X.ravel()],order=1); rv=rs[ll,ss].ravel(); zz=(ss.ravel()/S*40)
    out[i]=(rv,gv,zz)
np.save('pairs.npy',out,allow_pickle=True)
def fit(rv,gv,mask):
    m=mask&(gv>12)&(gv<240)
    A=np.c_[rv[m],np.ones(m.sum())]; k,b=np.linalg.lstsq(A,gv[m],rcond=None)[0]; return k,b,m.sum()
print('кадр G DR F | наклон серый/ур.raw | сдвиг | => серый при raw=100, 130, 160')
for i in range(1,13):
    rv,gv,zz=out[i]; k,b,n=fit(rv,gv,(zz>3))
    G,DR,F=meta[i]
    print(f'{i:2d} G{G} DR{DR} {F:6s} | k={k:.3f} b={b:7.1f} n={n} | {100*k+b:6.1f} {130*k+b:6.1f} {160*k+b:6.1f}')
