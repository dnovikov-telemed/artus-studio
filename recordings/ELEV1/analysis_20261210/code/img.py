import numpy as np, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from rf5 import read_rf5
fr=read_rf5('/mnt/user-data/uploads/rx/recordings/ELEV1/ArtUs_20261210/13.05.06_10-12-2026_L15-7H40-A5.bin')
E=np.array([np.hypot(I,Q) for h,I,Q in fr])  # F x L x R
np.save('env.npy',E.astype(np.float32))
dz=1540e3*25e-9/2; dx=0.1
db=20*np.log10(E[0]+1); m=np.median(db[500:1500])
fig,ax=plt.subplots(figsize=(8,8))
ax.imshow(db-m,cmap='gray',vmin=-40,vmax=20,extent=[-19.2,19.2,2075*dz,0],aspect='equal')
ax.set_xlabel('x, мм'); ax.set_ylabel('z, мм'); fig.savefig('a0.png',dpi=80,bbox_inches='tight')
print(E.shape, dz*2075)
# frame-to-frame correlation (probe still?)
print([round(np.corrcoef(E[0].ravel(),E[k].ravel())[0,1],3) for k in (1,5,10,19)])
