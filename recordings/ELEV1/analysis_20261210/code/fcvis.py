import numpy as np, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from scipy import ndimage as nd
exec(open('fcomp.py').read().split("print('ЦЕЛЬ")[0])
lawA=lambda z:(4e6, 12e6 if z<4 else (12e6-2e6*(z-4)/4 if z<8 else 10e6))
IA=tfc(X3[:1],lawA)[0]**2
I2=((band(Xf,6.25e6,3.5e6)+band(Xf,8.75e6,3.5e6))/2)[0]
I3=((band(Xdf,6.0e6,4.0e6)+band(Xdf,9.0e6,4.0e6))/2)[0]
ed=np.load('/home/claude/edan1.npy').T*0.364; edp=ed-nd.uniform_filter1d(np.median(ed,1),51)[:,None]
scr=np.load('artus_screen.npy')
def prep(I): D=10*np.log10(I+1e-6)[:, ::-1]; return D-nd.uniform_filter1d(np.median(D,1),201)[:,None]
pan=[('Edan raw',edp,[-19.2,19.2,40,0],3.3,15.2,None),('ArtUs экран (DR 72)',scr,[-19.2,19.2,40,0],7.0,15.9,(0,255)),
     ('ArtUs закон A',prep(IA),[-19.2,19.2,L*dz,0],7.0,15.9,None),
     ('частотный компаунд 6,25 + 8,75 МГц',prep(I2),[-19.2,19.2,L*dz,0],7.0,15.9,None),
     ('деконв. 32 + компаунд 6 + 9 МГц',prep(I3),[-19.2,19.2,L*dz,0],7.0,15.9,None)]
DR=66
fig,axs=plt.subplots(2,len(pan),figsize=(5.2*len(pan),10.5),gridspec_kw={'height_ratios':[2.2,1]})
for k,(t,D,ext,xc,zcen,vm) in enumerate(pan):
    vm=vm or (-DR*0.6,DR*0.4)
    for row in (0,1):
        ax=axs[row,k]; ax.imshow(D,cmap='gray',vmin=vm[0],vmax=vm[1],extent=ext,aspect='equal',interpolation='bilinear')
        if row==0: ax.set_ylim(40,0); ax.set_title(t,fontsize=10)
        else: ax.set_xlim(xc-7,xc+9); ax.set_ylim(zcen+6.5,zcen-5.5)
fig.suptitle('Частотный компаунд на BF ArtUs против Edan; карта 66 дБ, выравнивание по глубине (экран ArtUs — как есть). ArtUs зеркально.')
fig.tight_layout(); fig.savefig('fcomp.png',dpi=72)
