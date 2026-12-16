import numpy as np, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from scipy import ndimage as nd
exec(open('tfc.py').read().split("metrics(EH,")[0])
X1=X[:1]
lawA=lambda z:(4e6, 12e6 if z<4 else (12e6-2e6*(z-4)/4 if z<8 else 10e6))
lawC=lambda z:(4e6 if z<25 else 3.5e6, 12e6 if z<4 else (12e6-2.5e6*(z-4)/4 if z<8 else (9.5e6 if z<25 else max(8.5e6,9.5e6-1e6*(z-25)/5))))
DR=66
def prep_artus(E):
    D=20*np.log10(np.maximum(E,0.5))[:, ::-1]; prof=nd.uniform_filter1d(np.median(D,1),201); return D-prof[:,None]
ed=np.load('/home/claude/edan1.npy').T*0.364     # 520 x 254, dB
edp=ed-nd.uniform_filter1d(np.median(ed,1),51)[:,None]
scr=np.load('artus_screen.npy')
panels=[('Edan AX8 raw (L12-5HQ, F 8~10), 09.12',edp,[-19.2,19.2,40,0],3.3,15.2),
        ('ArtUs, экран прибора (штатная обработка, DR 72)',scr,[-19.2,19.2,40,0],7.0,15.9),
        ('ArtUs: штатный TFC',prep_artus(EH[0]),[-19.2,19.2,L*dz,0],7.0,15.9),
        ('ArtUs BF → 4–12 МГц пост.',prep_artus(tfc(X1,lambda z:(4e6,12e6))[0]),[-19.2,19.2,L*dz,0],7.0,15.9),
        ('ArtUs BF → закон A: 4–12 → 4–10 с 8 мм',prep_artus(tfc(X1,lawA)[0]),[-19.2,19.2,L*dz,0],7.0,15.9),
        ('ArtUs BF → закон C',prep_artus(tfc(X1,lawC)[0]),[-19.2,19.2,L*dz,0],7.0,15.9)]
fig,axs=plt.subplots(2,6,figsize=(30,11),gridspec_kw={'height_ratios':[2,1]})
for k,(t,D,ext,xc,zcen) in enumerate(panels):
    for row in (0,1):
        ax=axs[row,k]; vm=(0,255) if D is scr else (-DR*0.6,DR*0.4); ax.imshow(D,cmap='gray',vmin=vm[0],vmax=vm[1],extent=ext,aspect='equal',interpolation='bilinear')
        if row==0: ax.set_title(t,fontsize=10); ax.set_ylim(40,0)
        else: ax.set_xlim(xc-6,xc+8); ax.set_ylim(zcen+5.1,zcen-5.9); ax.set_title('киста крупно',fontsize=9)
fig.suptitle(f'Edan raw и ArtUs L15-7 (M1X), одна линейная карта {DR} дБ, выравнивание по глубине; ArtUs зеркально, как Edan; экран ArtUs — как есть (свой DR 72 и карта серого)')
fig.tight_layout(); fig.savefig('tfc_vis_edan2.png',dpi=75)
