import numpy as np,sys
from scipy import ndimage as nd
from rf5 import read_rf5
f,out=sys.argv[1],sys.argv[2]
fr=read_rf5(f); h=fr[0][0]
D=np.stack([20*np.log10(np.hypot(I,Q)+0.5) for _,I,Q in fr])   # K x L x R
dz=0.01925; p=np.median(np.median(D,2),0)                      # lateral median, then frame median
p=nd.uniform_filter1d(p,int(round(1/dz)))
z=np.arange(D.shape[1])*dz; zq=np.arange(0,z[-1],0.25)
np.savetxt(out,np.c_[zq,np.interp(zq,z,p)],fmt='%.2f',delimiter=',',
  header='z_mm,P_dB  ArtUs L15-7H40-A5 Hilbert |I+jQ| 20lg, lateral median, 20 frames, 1 mm smoothing; CIRS 040GSE M1X; 10 MHz, Power 0 dB, focus 13 mm, file '+f.split('/')[-1],comments='# ')
for a in [0.5,1,2,4,6,8,10,12,15,20,25,30,35,39.5]: print(a,round(float(np.interp(a,zq,np.interp(zq,z,p))),1))
