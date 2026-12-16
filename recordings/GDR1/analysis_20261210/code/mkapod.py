import sys,numpy as np
sys.dont_write_bytecode=True
sys.path.insert(0,sys.argv[1])
from apodization_workbench.core.bin_io import load_apod_bin, save_apod_bin, inspect_apod_bin
M=load_apod_bin(sys.argv[2]).astype(float); E=(M**2).sum(0).mean()
p=0.2; dz=0.154
for F,name in [(2.0,'apod125l40hi_U_F2.bin'),(1.2,'apod125l40hi_U_F1p2.bin')]:
    U=np.zeros((32,256))
    for zi in range(256):
        N=int(min(64,max(8,2*round(zi*dz/F/p/2)))); U[:N//2,zi]=np.sqrt(E/(N//2))
    U=np.round(U).astype(np.uint16)
    out=sys.argv[3]+'/'+name; save_apod_bin(out,U)
    R=load_apod_bin(out); info=inspect_apod_bin(out)
    full=next(i for i in range(256) if (R[:,i]>0).sum()==32)
    print(name,'ok',info['is_expected_format'],'size',info['file_size'],'max',R.max(),'full64 from %.1f mm'%(full*dz),'sumsq/orig %.3f'%((R.astype(float)**2).sum(0).mean()/E))
