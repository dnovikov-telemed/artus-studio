import numpy as np,glob,os,sys
from rf5 import read_rf5
D='../../ArtUs_20261210/'
fs=sorted(glob.glob(D+'17.0*_*-gn*.bin'),key=lambda f:int(f.split('gn')[1][:-4]))+sorted(glob.glob(D+'17.0*-dr*.bin'))
dz=0.01925
res={}
for f in fs:
    h,I,Q=read_rf5(f)[0]
    E=np.sqrt(I**2+Q**2)+0.5
    clip=np.mean((np.abs(I)>=32767)|(np.abs(Q)>=32767))*100
    L=E.shape[0]; z=np.arange(L)*dz
    Ldb=20*np.log10(E)
    prof=[]
    for zc in [1,2,3,4,6,8,10,12,15,20,25,30,35,39]:
        m=(z>zc-0.5)&(z<zc+0.5)
        prof.append(np.median(Ldb[m]))
    name=os.path.basename(f).split('A5-')[1][:-4]
    res[name]=np.array(prof)
    print(name,'src',h['src'],'ftx',h['ftx'],'fps',h['fps'],'L',h['L'],'R',h['R'],'max',int(np.abs(I).max()),'clip%%=%.3f'%clip, 'p99.9 dB %.1f'%np.percentile(Ldb,99.9))
zs=[1,2,3,4,6,8,10,12,15,20,25,30,35,39]
print('z mm      '+' '.join('%5d'%z for z in zs))
for k,v in res.items(): print('%-8s'%k,' '.join('%5.1f'%x for x in v))
r=res['gn26']
print('--- relative to gn26')
for k,v in res.items(): print('%-8s'%k,' '.join('%5.1f'%x for x in v-r))
