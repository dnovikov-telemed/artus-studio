# TFC-M: measured device TFC response = spectrum(src4 I, after TFC) / spectrum(src1, before TFC); same probe position 10.12 (corr 0.90)
import numpy as np,sys,glob
sys.path.insert(0,r'../../ELEV1/analysis_20261210/code')
from rf5 import read_rf5
base='../../ELEV1/ArtUs_20261210/'
bf=read_rf5(glob.glob(base+'13.13.03_*M1X_BF.bin')[0]); iq=read_rf5(glob.glob(base+'13.05.06_*L15-7H40-A5.bin')[0])
print('BF src',bf[0][0]['src'],len(bf),'IQ src',iq[0][0]['src'],len(iq))
B=np.stack([a for _,a,_ in bf]); I=np.stack([a for _,a,_ in iq])   # K x L x R
dz=0.01925; fs=40.0
def spec(X,z0,z1):
    i0,i1=int(z0/dz),int(z1/dz); seg=X[:,i0:i1,:]; seg=seg-seg.mean(axis=1,keepdims=True)
    w=np.hanning(i1-i0)[None,:,None]; F=np.fft.rfft(seg*w,n=1024,axis=1)
    return np.fft.rfftfreq(1024,1/fs),np.mean(np.abs(F)**2,axis=(0,2))
fq=[4,5,6,7,8,9,10,11,12,12.5,13,14,15,16,17,18]
print('zone  '+' '.join('%5g'%f for f in fq))
for z0,z1 in [(2,8),(8,14),(26,34)]:
    f,Pb=spec(B,z0,z1); f,Pi=spec(I,z0,z1)
    H=10*np.log10(Pi/Pb); H-=H[(f>8)&(f<11)].max()
    print('%2d-%2d '%(z0,z1)+' '.join('%5.1f'%np.interp(x,f,H) for x in fq))
    if z0==8:
        Pbn=10*np.log10(Pb/Pb.max()); print('  BF spectrum 8-14 mm (rel dB): '+' '.join('%5.1f'%np.interp(x,f,Pbn) for x in fq))
