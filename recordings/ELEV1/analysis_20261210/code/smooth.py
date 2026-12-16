import numpy as np, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from scipy import ndimage as nd
E=np.load('env.npy'); dz=1540e3*25e-9/2; dx=0.1
A=20*np.log10(E[0]+1e-3)[:, ::-1]
# simple TGC: remove depth trend (smoothed lateral median per depth)
prof=nd.uniform_filter1d(np.median(A,1),201); A2=A-prof[:,None]+prof[int(15/dz)]
ed=np.load('/home/claude/edan1.npy').T*0.364
def sd(img,z0,z1,dzz,cols): return img[int(z0/dzz):int(z1/dzz)][:,cols].std()
colsA=np.r_[0:150]; colsE=np.r_[0:110]
for s in (0,0.5,1.0,1.5,2.0):
    As=nd.gaussian_filter(A2,(s*3.2/1.0*1, s*0.6)) if s>0 else A2   # axial sigma in samples, lateral in beams
    print(s, round(sd(As,8,12,dz,colsA),2))
s=1.15; As=nd.gaussian_filter(A2,(s*3.2,s*0.6))
e0=np.median(ed[int(12/0.0768):int(18/0.0768)]); a0=np.median(A2[int(12/dz):int(18/dz)]); s0=np.median(As[int(12/dz):int(18/dz)])
DR=66
fig,axs=plt.subplots(1,3,figsize=(16,6.2))
for ax,(img,ref,ext,t) in zip(axs,((ed,e0,[-19.2,19.2,40,0],'Edan raw'),(A2,a0,[-19.2,19.2,40,0],'ArtUs Hilbert + выравнивание по глубине'),(As,s0,[-19.2,19.2,40,0],'то же + сглаживание (σ спекла как у Edan)'))):
    ax.imshow(img-ref,cmap='gray',vmin=-DR*0.55,vmax=DR*0.45,extent=ext,aspect='equal',interpolation='bilinear'); ax.set_title(f'{t}, {DR} дБ',fontsize=10)
fig.tight_layout(); fig.savefig('smooth.png',dpi=90)
print('Edan sd',round(sd(ed,8,12,0.0768,colsE),2))
