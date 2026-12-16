import numpy as np, sys
sys.path.insert(0,'/home/claude/artus')
from rf5 import read_rf5
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as nd
U='/mnt/user-data/uploads/rx/recordings/ELEV1/ArtUs_20261210/'
c=0.385; dzA=0.01925; fs=40e6
ed=np.load('raw07.npy').T; dzE=40/624
pE=nd.uniform_filter1d(np.median(ed,1),int(1/dzE)); zE=np.arange(ed.shape[0])*dzE
def to_edan_raw(D):
    pA=nd.uniform_filter1d(np.median(D,1),int(1/dzA)); zA=np.arange(D.shape[0])*dzA
    return (D-pA[:,None])/c+np.interp(zA,zE,pE)[:,None]
R1=np.load('artus_as_raw.npy')
# frequency compound from BF (morning, 100 %)
X=np.array([fr[1] for fr in read_rf5(U+'13.13.03_10-12-2026_L15-7H40-A5-M1X_BF.bin')[:1]]).astype(float)[0]
NF=4096; fax=np.fft.fftfreq(NF,1/fs); Xf=np.fft.fft(X,NF,axis=0)
def band(fc,bw):
    s=bw/(2*np.sqrt(2*np.log(2))); W=np.where(fax>0,2*np.exp(-0.5*((fax-fc)/s)**2),0)
    return np.abs(np.fft.ifft(Xf*W[:,None],axis=0)[:X.shape[0]])**2
I2=(band(6.25e6,3.5e6)+band(8.75e6,3.5e6))/2
R2=to_edan_raw(10*np.log10(I2+1e-6)[:, ::-1])
def gray(raw,G,DR): return np.clip(68.5+(256/DR)*(c*(raw-113)+(G-46)),0,255)
def to_raster(R):
    # как у Edan: 254 луча x 624 отсчёта на 40 мм, с антиалиасингом
    fz=(40/624)/dzA; fx=384/254
    Rs=nd.gaussian_filter(R,(fz/2.355*1.0,fx/2.355*1.0))
    zi=np.arange(624)*(40/624)/dzA; xi=np.arange(254)*fx
    Z,Xg=np.meshgrid(zi,xi,indexing='ij'); return nd.map_coordinates(Rs,[Z,Xg],order=1)
def to_bmp(img):
    return np.asarray(Image.fromarray(img.astype(np.float32)).resize((728,763),Image.BILINEAR))
B='/mnt/user-data/uploads/rx/recordings/GDR1/Edan_20261210/-20261126191526-/Media/'
cases=[(1,46,60),(4,46,96),(5,40,66),(6,50,66),(7,60,66)]
sc=0.42; w=int(728*sc); h=int(763*sc); pad=8; top=22; left=150
canvas=Image.new('RGB',(left+len(cases)*(w+pad),3*(h+pad)+top+10),(25,25,25)); d=ImageDraw.Draw(canvas)
try: f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',13)
except: f=None
names=['Edan BMP','ArtUs по формуле Edan','ArtUs + частотн. компаунд']
for r,nm in enumerate(names): d.text((6,top+r*(h+pad)+h//2),nm,fill=(230,230,230),font=f)
for k,(i,G,DR) in enumerate(cases):
    eb=Image.open(B+f'{i:08d}.bmp').convert('L').crop((161,122,889,885))
    ims=[eb,Image.fromarray(to_bmp(gray(to_raster(R1),G,DR)).astype(np.uint8)),Image.fromarray(to_bmp(gray(to_raster(R2),G,DR)).astype(np.uint8))]
    x=left+k*(w+pad); d.text((x,4),f'G {G}  DR {DR}',fill=(230,230,230),font=f)
    for r,im in enumerate(ims): canvas.paste(im.resize((w,h)).convert('RGB'),(x,top+r*(h+pad)))
canvas.save('gdr_render2.png')

def stat(g,cols):
    t=g[int(12*19.1):int(20*19.1)][:,cols]; loc=nd.gaussian_filter(g,19)[int(12*19.1):int(20*19.1)][:,cols]
    return round(np.median(t)), round(t.std(),1), round(np.mean(t<0.5*loc)*100,1)
cE=np.r_[0:300,560:728]; cA=np.r_[0:380,620:728]
for i,G,DR in ((1,46,60),(4,46,96),(6,50,66)):
    eb=np.asarray(Image.open(B+f'{i:08d}.bmp').convert('L')).astype(float)[122:885,161:889]
    print(f'G{G} DR{DR}: Edan {stat(eb,cE)} | ArtUs A {stat(to_bmp(gray(to_raster(R1),G,DR)),cA)} | ArtUs A+fc {stat(to_bmp(gray(to_raster(R2),G,DR)),cA)}   (ткань, σ серого, провалы %)')
