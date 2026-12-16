import numpy as np, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from scipy import ndimage as nd
E=np.load('env.npy'); dz=1540e3*25e-9/2
A=20*np.log10(E[0]+1e-3)[:, ::-1]   # ArtUs, mirrored to Edan orientation
ed=np.load('/home/claude/edan1.npy').T*0.364   # samples x lines, dB
# normalize: bg at 12-18 mm away from cysts
def bgref(img,dzz,dxx,x0):
    z=slice(int(12/dzz),int(18/dzz)); return np.median(img[z])
a0=np.median(A[int(12/dz):int(18/dz)]); e0=np.median(ed[int(12/0.0768):int(18/0.0768)])
fig,axs=plt.subplots(2,2,figsize=(12,11))
for row,DR in enumerate((60,70)):
    for col,(img,ref,ext,t) in enumerate(((ed,e0,[-19.2,19.2,40,0],'Edan raw (L12-5HQ)'),(A,a0,[-19.2,19.2,2075*dz,0],'ArtUs Hilbert I+Q (L15-7, зеркально)'))):
        ax=axs[row,col]; ax.imshow(img-ref,cmap='gray',vmin=-DR*0.55,vmax=DR*0.45,extent=ext,aspect='equal',interpolation='bilinear')
        ax.set_title(f'{t}, линейная карта {DR} дБ'); ax.set_ylim(40,0)
fig.tight_layout(); fig.savefig('side.png',dpi=90)
