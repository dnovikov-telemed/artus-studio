import sys,numpy as np
sys.dont_write_bytecode=True
sys.path.insert(0,sys.argv[1])
from apodization_workbench.core.bin_io import load_apod_bin, save_apod_bin, inspect_apod_bin
src,dst,k=sys.argv[2],sys.argv[3],float(sys.argv[4])
M=load_apod_bin(src).astype(float); S=load_apod_bin(sys.argv[5]).astype(float)
U=np.clip(np.round(M*k),0,1023).astype(np.uint16); save_apod_bin(dst,U)
R=load_apod_bin(dst).astype(float); info=inspect_apod_bin(dst)
print('src max',M.max(),'-> new max',R.max(),'format ok',info['is_expected_format'],'size',info['file_size'])
print('energy (sum w^2, half aperture, mean over depth): standard %.0f  U_F1p2 %.0f  new %.0f  -> gain vs standard %.2f dB'%((S**2).sum(0).mean(),(M**2).sum(0).mean(),(R**2).sum(0).mean(),10*np.log10((R**2).sum(0).mean()/(S**2).sum(0).mean())))
print('max weight standard',S.max())
