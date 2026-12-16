import sys,numpy as np
sys.path.insert(0,'../../../ELEV1/analysis_20261210/code'); from rf5 import read_rf5
D='../../ArtUs_20261211/'
for f in sys.argv[1:]:
    h,I,Q=read_rf5(D+f)[0]; L=20*np.log10(np.hypot(I,Q)+0.5); z=np.arange(L.shape[0])*0.01925
    print(f.split('-A5')[1][:30],' '.join('%d:%.1f'%(a,np.median(L[(z>a-0.5)&(z<a+0.5)])) for a in (1,2,3,5,8,12,16,20,25,30,35)))
