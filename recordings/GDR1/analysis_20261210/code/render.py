import numpy as np, sys
sys.path.insert(0,'/home/claude/artus')
from rf5 import read_rf5
from PIL import Image
from scipy import ndimage as nd
U='/mnt/user-data/uploads/rx/recordings/ELEV1/ArtUs_20261210/'
fr=read_rf5(U+'16.30.17_10-12-2026_focus13_L15-7H40-A5-P0_G12_Hilbert.bin')
E=np.hypot(fr[0][1],fr[0][2])[:, ::-1]            # samples x lines, mirrored to Edan orientation
D=20*np.log10(np.maximum(E,0.5)); dzA=0.01925
ed=np.load('raw07.npy').T                          # 624 x 254 levels (F 8~11)
dzE=40/624
c=0.385
# depth profiles (lateral median, smoothed 1 mm), avoid cyst by median over lines
pA=nd.uniform_filter1d(np.median(D,1),int(1/dzA)); pE=nd.uniform_filter1d(np.median(ed,1),int(1/dzE))
zA=np.arange(D.shape[0])*dzA; zE=np.arange(ed.shape[0])*dzE
pE_on_A=np.interp(zA,zE,pE)
R=(D-pA[:,None])/c+pE_on_A[:,None]                 # ArtUs in Edan raw units, Edan depth profile
np.save('artus_as_raw.npy',R)
def gray(raw,G,DR): return np.clip(68.5+(256/DR)*(c*(raw-113)+(G-46)),0,255)
# geometry to BMP crop (728 x 763 px for 38.4 x 40 mm)
def to_bmp(img,dz):
    H=int(round(img.shape[0]*dz/40*763)); return np.asarray(Image.fromarray(img.astype(np.float32)).resize((728,H),Image.BILINEAR))[:763]
B='/mnt/user-data/uploads/rx/recordings/GDR1/Edan_20261210/-20261126191526-/Media/'
cases=[(1,46,60),(4,46,96),(5,40,66),(6,50,66),(7,60,66)]
rows_e=[];rows_a=[]
print('кадр G DR | ткань 12–20 мм: Edan / ArtUs-модель | киста: Edan / ArtUs | σ ткани | провалы <0,5·локал.ср')
for i,G,DR in cases:
    eb=np.asarray(Image.open(B+f'{i:08d}.bmp').convert('L')).astype(float)[122:885,161:889]
    ag=to_bmp(gray(R,G,DR),dzA)
    rows_e.append(eb); rows_a.append(ag)
    def st(g,cyst):
        t=g[int(12*19.1):int(20*19.1)]; cols=np.r_[0:300,480:728] if True else None
        t=t[:,cols]; loc=nd.gaussian_filter(g,19)[int(12*19.1):int(20*19.1)][:,cols]
        return np.median(t), np.median(cyst), t.std(), np.mean(t<0.5*loc)*100
    ce=eb[int(15.2*19.1)-25:int(15.2*19.1)+25, 400-25:400+25]   # Edan cyst approx x≈+3? find below
    ca=ag[int(15.9*19.1)-25:int(15.9*19.1)+25, 0:1]
    se=st(eb,ce); sa=st(ag,ca)
    print(f'{i} G{G} DR{DR} | {se[0]:.0f} / {sa[0]:.0f} | — | {se[2]:.1f} / {sa[2]:.1f} | {se[3]:.1f}% / {sa[3]:.1f}%')
np.save('rows.npy',np.array([rows_e,rows_a],dtype=object),allow_pickle=True)
