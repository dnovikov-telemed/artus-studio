import numpy as np, glob
from PIL import Image
from rf5 import read_rf5
import edan_chain as ec, lcc as lc
U='/mnt/user-data/uploads/rx/'
cal=ec.load_profile(U+'calib/active/calib_L15-7H40-A5_10MHz_P0_F18.csv')
tgt=ec.load_profile(U+'edan_chain/target_edan_L12-5HQ_F8-11.csv')
dz,dx=0.01925,0.1003
def artus(i):
    f=sorted(glob.glob(U+'recordings/PH2/ArtUs_20261216/*.bin'))[i]
    h,I,Q=read_rf5(f)[0]; return I,Q
def aci(I,Q,G=45,DR=60,lccon=True,detail=86):
    L=ec.level_db(I,Q)
    if lccon: L=lc.lcc(L,dz,dx,k=DR/detail,knee_db=14,window_mm=2.5,knee_mode='return_bright')
    x=ec.to_x(L,dz,cal,tgt); z=np.arange(x.shape[0])*dz
    return ec.gray(x,z,G,DR)
def edan(i):
    a=np.asarray(Image.open('/mnt/user-data/outputs/PH2/export_Media/%08d.bmp'%(i+1)).convert('L')).astype(float)
    return a
