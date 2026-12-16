import numpy as np, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from scipy import ndimage as nd
exec(open('deconv.py').read().split("lawA=lambda")[0])
lawA=lambda z:(4e6, 12e6 if z<4 else (12e6-2e6*(z-4)/4 if z<8 else 10e6))
X1=X[:3]
EA=tfc(X1,lawA)
fco=np.load('fco_N32_n32.npy'); yh=np.convolve(fco,h); ein=np.argmax(np.abs(signal.hilbert(np.r_[h,np.zeros(len(yh)-len(h))]))); eout=np.argmax(np.abs(signal.hilbert(yh)))
ED=apply(fco,X1,eout-ein)
def lg(E): return 20*np.log10(np.maximum(E,0.5))
def sm(D,sl_mm,sa_mm): return nd.gaussian_filter(D,(sa_mm/dz,sl_mm/dx))
A=lg(EA[0]); Dd=lg(ED[0])
variants=[('ArtUs закон A (без сглаживания)',A),('ArtUs деконв. 32 отв.',Dd),
          ('закон A + гаусс 0,07/0,07 мм',sm(A,0.07,0.07)),('закон A + гаусс 0,10 поп / 0,05 глуб',sm(A,0.10,0.05)),
          ('деконв. 32 + гаусс 0,10 / 0,05',sm(Dd,0.10,0.05))]
ed=np.load('/home/claude/edan1.npy').T*0.364
def stats(D,dzz,dxx,cyst_x_cols,zc_mm):
    z0,z1=int(12/dzz),int(19/dzz); blk=D[z0:z1][:,cyst_x_cols]
    loc=nd.gaussian_filter(D,(1.0/dzz,1.0/dxx))[z0:z1][:,cyst_x_cols]
    nulls=((blk-loc)<-10).mean()*100
    return blk.std(), nulls, hw(blk,1,dxx,20), hw(blk,0,dzz)
colsE=np.r_[0:110,190:254]
print(f'{"":40s} σ дБ | провалы <−10 дБ, % | зерно поп/глуб мм (12–19 мм, фон)')
s=stats(ed,0.0768,0.151,colsE,15.2); print(f'{"Edan raw":40s} {s[0]:.2f} | {s[1]:5.2f} | {s[2]:.3f}/{s[3]:.3f}')
# ArtUs on own grid and on Edan grid (decimated)
for t,D in variants:
    s=stats(D,dz,dx,cols,15.9)
    De=D[::4][:, ::1]  # axial 0.077
    De=nd.zoom(De,(1,0.1/0.151),order=1)
    ce=np.r_[0:int((lc-1.7*Rl)*0.1/0.151), int((lc+1.7*Rl)*0.1/0.151):De.shape[1]]
    s2=stats(De,0.077,0.151,ce,15.9)
    print(f'{t:40s} {s[0]:.2f} | {s[1]:5.2f} | {s[2]:.3f}/{s[3]:.3f}   || на сетке Edan: σ {s2[0]:.2f}, провалы {s2[1]:.2f} %, зерно {s2[2]:.3f}/{s2[3]:.3f}')
# picture
DR=66
edp=ed-nd.uniform_filter1d(np.median(ed,1),51)[:,None]
scr=np.load('artus_screen.npy')
pan=[('Edan raw',edp,[-19.2,19.2,40,0],3.3,15.2,None),('ArtUs экран (DR 72)',scr,[-19.2,19.2,40,0],7.0,15.9,(0,255))]
for t,D in variants:
    D=D[:, ::-1]; D=D-nd.uniform_filter1d(np.median(D,1),201)[:,None]; pan.append((t,D,[-19.2,19.2,L*dz,0],7.0,15.9,None))
fig,axs=plt.subplots(1,len(pan),figsize=(5*len(pan),5.2))
for ax,(t,D,ext,xc,zcen,vm) in zip(axs,pan):
    vm=vm or (-DR*0.6,DR*0.4)
    ax.imshow(D,cmap='gray',vmin=vm[0],vmax=vm[1],extent=ext,aspect='equal',interpolation='bilinear')
    ax.set_xlim(xc-7,xc+9); ax.set_ylim(zcen+6.5,zcen-5.5); ax.set_title(t,fontsize=10)
fig.suptitle('Глубина ~10–22 мм, карта 66 дБ (экран ArtUs — как есть). ArtUs зеркально.')
fig.tight_layout(); fig.savefig('look.png',dpi=80)
