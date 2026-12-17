import warnings; warnings.filterwarnings('ignore')
from prep import *
from scipy.signal import find_peaks
from scipy import ndimage as nd
PX=18.78; E0Y=127; E0X=161
# --- view 2: vertical column
e=edan(1); I,Q=artus(1); L=ec.level_db(I,Q)
# Edan column x
ce=e[150:870,161:889]; xcol=np.argmax(ce.max(axis=0)) ; 
pe,_=find_peaks(e[130:880,161+xcol-6:161+xcol+7].max(axis=1),prominence=40,distance=40)
ze=(pe+130-E0Y)/PX
xa=np.argmax(L[100:,:].max(axis=0))
pa,_=find_peaks(L[:, xa-3:xa+4].max(axis=1),prominence=12,distance=150)
za=pa*dz
print('Edan col x=%.2f mm'%(xcol/PX),'wires z',np.round(ze,2))
print('ArtUs col x=%.2f mm'%(xa*dx),'wires z',np.round(za,2))
# lateral/axial -6 dB widths around each wire
def w6(p, step):
    p=p-p.max(); i=np.argmax(p); 
    l=i; 
    while l>0 and p[l]>-6: l-=1
    r=i
    while r<len(p)-1 and p[r]>-6: r+=1
    return (r-l)*step
print('ArtUs wire widths lat/ax (mm, -6dB on L):')
for p in pa:
    lat=L[p-2:p+3, xa-30:xa+31].max(axis=0); ax=L[p-40:p+41, xa-2:xa+3].max(axis=1)
    print('  z=%.1f lat %.2f ax %.2f peak %.1f dB'%(p*dz,w6(lat,dx),w6(ax,dz),L[p,xa]))
print('Edan wire widths lat/ax (mm, -6dB, gray*60/256):')
for p in pe:
    y=p+130; x=161+xcol
    blk=e[y-3:y+4, x-30:x+31]*60/256
    lat=blk.max(axis=0); ax=(e[y-15:y+16, x-2:x+3]*60/256).max(axis=1)
    print('  z=%.1f lat %.2f ax %.2f'%((y-E0Y)/PX, w6(lat,1/PX), w6(ax,1/PX)))
