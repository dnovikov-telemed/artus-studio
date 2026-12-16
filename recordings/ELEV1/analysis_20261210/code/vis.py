import numpy as np, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from scipy import ndimage as nd
exec(open('tfc.py').read().split("metrics(EH,")[0])
X1=X[:1]
lawA=lambda z:(4e6, 12e6 if z<4 else (12e6-2e6*(z-4)/4 if z<8 else 10e6))
lawC=lambda z:(4e6 if z<25 else 3.5e6, 12e6 if z<4 else (12e6-2.5e6*(z-4)/4 if z<8 else (9.5e6 if z<25 else max(8.5e6,9.5e6-1e6*(z-25)/5))))
imgs=[('прибор: штатный TFC',EH[0]),('BF → 4–12 МГц пост.',tfc(X1,lambda z:(4e6,12e6))[0]),('BF → закон A: 4–12 → 4–10 с 8 мм',tfc(X1,lawA)[0]),('BF → закон C: → 4–9,5, глубже 25 → 3,5–8,5',tfc(X1,lawC)[0])]
DR=66
fig,axs=plt.subplots(2,4,figsize=(20,11),gridspec_kw={'height_ratios':[2,1]})
for k,(t,E) in enumerate(imgs):
    D=20*np.log10(np.maximum(E,0.5)); D=D[:, ::-1]
    prof=nd.uniform_filter1d(np.median(D,1),201); D=D-prof[:,None]
    ax=axs[0,k]; ax.imshow(D,cmap='gray',vmin=-DR*0.6,vmax=DR*0.4,extent=[-19.2,19.2,L*dz,0],aspect='equal',interpolation='bilinear'); ax.set_title(t,fontsize=10)
    ax=axs[1,k]; ax.imshow(D,cmap='gray',vmin=-DR*0.6,vmax=DR*0.4,extent=[-19.2,19.2,L*dz,0],aspect='equal',interpolation='bilinear'); ax.set_xlim(1,15); ax.set_ylim(21,10); ax.set_title('киста крупно',fontsize=9)
fig.suptitle(f'ArtUs L15-7, M1X, одна карта {DR} дБ, выравнивание по глубине (зеркально, как Edan)')
fig.tight_layout(); fig.savefig('tfc_vis.png',dpi=80)
