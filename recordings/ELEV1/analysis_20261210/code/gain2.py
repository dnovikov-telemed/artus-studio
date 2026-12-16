import numpy as np,glob
from rf5 import read_rf5
D='../../ArtUs_20261210/'
names=['gn10','gn100','dr54','dr90']
A={}
for n in names:
    f=glob.glob(D+'17.0*-%s.bin'%n)[0]; h,I,Q=read_rf5(f)[0]; A[n]=(h,I,Q)
    print(n,'ts first/last',h['ts'][0],h['ts'][-1],'start_depth',h['start_depth'])
def c(a,b): return np.corrcoef(a.ravel(),b.ravel())[0,1]
print('identical gn10/gn100:',np.array_equal(A['gn10'][1],A['gn100'][1]),'corr I',c(A['gn10'][1],A['gn100'][1]))
print('corr gn100/dr54',c(A['gn100'][1],A['dr54'][1]),'dr54/dr90',c(A['dr54'][1],A['dr90'][1]))
# deep noise region: last 1 mm, also envelope corr
for n in names:
    h,I,Q=A[n]; E=np.hypot(I,Q)
    print(n,'deep 38-40mm rms %.1f'%np.sqrt(np.mean(E[-100:]**2)),'mean E 10-20mm %.1f'%E[520:1040].mean())
# other files
for f,lab in [(D+'16.30.17_10-12-2026_focus13_L15-7H40-A5-P0_G12_Hilbert.bin','f13 G12 P0'),(D+'16.30.17_10-12-2026_focus13_L15-7H40-A5-focus25_P0_G12_Hilbertt.bin','f25 G12 P0')]:
    import mmap
    fr=read_rf5(f)[:1]; h,I,Q=fr[0]; E=np.hypot(I,Q)+0.5; L=20*np.log10(E); z=np.arange(E.shape[0])*0.01925
    print(lab,' '.join('%5.1f'%np.median(L[(z>a-0.5)&(z<a+0.5)]) for a in [1,2,3,4,6,8,10,12,15,20,25,30,35,39]))
