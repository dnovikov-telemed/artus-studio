import warnings; warnings.filterwarnings('ignore')
from prep import *
from scipy import ndimage as nd
PX=19.2; Y0=120; X0=161
def edan_db(i): return edan(i)[Y0:Y0+768, X0:889]*60/256      # dB on DR 60 scale (GDR-1 model)
def artus_db(i, lccon=False):
    I,Q=artus(i); return aci(I,Q,45,60,lccon).astype(float)*60/256
# 1) background level vs depth, view 1 (least targets): lateral median per 2 mm band
print('depth  Edan  ArtUs  diff (dB, display scale DR60, G45)')
E=edan_db(0); A=artus_db(0)
for z in range(2,40,4):
    eb=E[int(z*PX):int((z+2)*PX)]; ab=A[int(z/dz):int((z+2)/dz)]
    print('%2d-%2d  %5.1f %5.1f %5.1f'%(z,z+2,np.median(eb),np.median(ab),np.median(eb)-np.median(ab)))
# 2) cylinders, view 2: locate by smoothing
for name,D,step in (('Edan',edan_db(1),(1/PX,1/PX)),('ArtUs',artus_db(1),(dz,dx))):
    sz=int(2.0/step[0]); sx=int(2.0/step[1])
    S=nd.uniform_filter(D,(sz,sx)); z0,z1=int(15/step[0]),int(32/step[0])
    band=S[z0:z1]; 
    imin=np.unravel_index(np.argmin(band),band.shape); imax=np.unravel_index(np.argmax(band[:, :]),band.shape)
    out=[]
    for (iz,ix) in (imin,imax):
        zc=(iz+z0)*step[0]; xc=ix*step[1]
        Z,X=np.mgrid[0:D.shape[0],0:D.shape[1]]; rr=np.hypot(Z*step[0]-zc,X*step[1]-xc)
        inn=D[rr<3.0].mean(); ring=D[(rr>6.5)&(rr<8.5)].mean(); sd=D[(rr>6.5)&(rr<8.5)].std()
        out.append('(z %.1f x %.1f) in %.1f ring %.1f contrast %+.1f dB'%(zc,xc,inn,ring,inn-ring))
    print(name,' | '.join(out))
