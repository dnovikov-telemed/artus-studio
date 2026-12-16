import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as nd
pxmm=18
def to_size(g,wmm=38.4,hmm=40):
    return np.asarray(Image.fromarray(np.clip(g,0,255).astype(np.uint8)).resize((int(wmm*pxmm),int(hmm*pxmm)),Image.BILINEAR)).astype(float)
# Edan BMP (export, neutral)
eb=np.asarray(Image.open('/mnt/user-data/uploads/rx/recordings/ELEV1/Edan_20261209/-20261126191526-/Media/00000001.bmp').convert('L')).astype(float)[122:885,161:889]
E=to_size(eb)
# ArtUs screen (device), back to device orientation
A=to_size(np.load('artus_screen.npy')[:, ::-1])
# ArtUs freq compound (from saved computation): recompute quickly from fcvis outputs? use npy if exists
tis=lambda g: np.median(g[int(5*pxmm):int(12*pxmm)])
print('медиана ткани 5–12 мм: Edan BMP',tis(E),' ArtUs экран',tis(A))
def darken(g,target=88):
    m=tis(g)/255; gam=np.log(target/255)/np.log(m); return 255*(g/255)**gam
def cool(g,b=1.08,r=0.92):
    return np.stack([np.clip(g*r,0,255),np.clip(g,0,255),np.clip(g*b,0,255)],-1)
def gray3(g): return np.stack([g]*3,-1)
Ad=darken(A)
prof=nd.uniform_filter1d(np.median(A[:, :],1),int(3*pxmm)); Af=A-prof[:,None]+tis(A)   # выровнять по глубине (сдвиг серого)
Al=Af*88/tis(Af)                                           # линейно темнее, без гаммы
panels=[('Edan, экспорт BMP (нейтральный)',gray3(E)),('Edan BMP + холодный оттенок экрана',cool(E)),
        ('ArtUs, экран как есть',gray3(A)),('ArtUs, ровно по глубине + темнее (линейно)',gray3(Al)),('ArtUs, ровно + темнее + холодный',cool(Al))]
W=int(38.4*pxmm); H=int(40*pxmm); pad=16; top=34
canvas=np.full((H+top+pad,len(panels)*(W+pad)+pad,3),30,np.uint8)
img=Image.fromarray(canvas); d=ImageDraw.Draw(img)
try: f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',16)
except: f=None
for i,(t,p) in enumerate(panels):
    x=pad+i*(W+pad); img.paste(Image.fromarray(p.astype(np.uint8)),(x,top)); d.text((x,8),t,fill=(230,230,230),font=f)
img.save('display_variants2.png')
print(img.size)
