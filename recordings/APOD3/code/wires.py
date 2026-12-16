# VAR-1c: LCC effect on point targets (wires_UF12_10, 14.12.2026)
import numpy as np,sys,glob
from scipy import ndimage as nd
sys.path.insert(0,r'../../ELEV1/analysis_20261210/code'); sys.path.insert(0,r'../../../edan_chain')
from rf5 import read_rf5
import lcc as LC
dz,dx=0.01925,0.1003
fr=read_rf5(glob.glob('../*wires_UF12_10.bin')[0])[:5]
Ls=[20*np.log10(np.hypot(I,Q)+0.5) for _,I,Q in fr]; L,R=Ls[0].shape; z=np.arange(L)*dz; x=np.arange(R)*dx
A=np.mean(Ls,0)
mx=nd.maximum_filter(A,size=(int(1.5/dz),int(1.5/dx))); loc=nd.median_filter(A[::4,:],size=(int(3/dz/4),int(3/dx)))
loc=np.repeat(loc,4,axis=0)[:L]
pk=np.argwhere((A==mx)&(A-loc>18)&(z[:,None]>3)&(z[:,None]<38)&(x[None,:]>1.5)&(x[None,:]<R*dx-1.5))
pk=sorted(pk,key=lambda p:p[0])
print('wires found:',len(pk))
def w6(D,iz,ix):
    P=10**(D/10)
    lat=P[iz-1:iz+2,max(ix-20,0):ix+21].mean(0); ax=P[max(iz-50,0):iz+51,max(ix-1,0):ix+2].mean(1)
    def wd(p,step):
        p=10*np.log10(p/p.max()); c=np.argmax(p); i=c
        while i>0 and p[i]>-6: i-=1
        j=c
        while j<len(p)-1 and p[j]>-6: j+=1
        fi=i+(p[i+1]+6)/(p[i+1]-p[i]) if i<c else i; fj=j-(p[j-1]+6)/(p[j-1]-p[j]) if j>c else j
        return (fj-fi)*step
    return wd(lat,dx),wd(ax,dz)
sets=[('A без LCC',None),('D k0,68/колено 12/окно 1,5',(0.68,12,1.5)),('D k0,62/колено 10/окно 1,6 (на приборе)',(0.62,10,1.6))]
print('%-40s'%'вариант'+' | '.join('z%.0f x%.0f'%(z[p[0]],x[p[1]]) for p in pk))
for name,par in sets:
    row=[]
    for p in pk:
        vals=[]
        for Lf in Ls:
            D=Lf if par is None else LC.lcc(Lf,dz,dx,*par)
            iz,ix=p; iz2,ix2=np.unravel_index(np.argmax(D[iz-5:iz+6,ix-3:ix+4]),(11,7)); iz+=iz2-5; ix+=ix2-3
            bg=np.median(D[max(iz-80,0):iz+81,max(ix-40,0):ix+41]); lw,aw=w6(D,iz,ix); vals.append((lw,aw,D[iz,ix]-bg))
        v=np.mean(vals,0); row.append('%.2f/%.2f %4.1fdB'%tuple(v))
    print('%-40s'%name+' | '.join(row))
print('формат: ширина −6 дБ поперёк/по глубине (мм), пик над медианой фона (дБ); среднее по 5 кадрам')
