# VAR-1b: contrast resolution — anechoic cyst and low-contrast target: contrast, CNR, gCNR per variant
import numpy as np,sys
exec(open('variants.py',encoding='utf-8').read().split('# --- geometry')[0])
cz,cx=15.7,27.4
A=np.mean([10*np.log10(P+1e-3) for P in V['A без обработки']],0)
S=nd.gaussian_filter(A,(2.5/2.3548/dz*2.3548/2.3548*2.3548/1.0,2.5/2.3548/dx))
med=np.median(S,axis=1,keepdims=True); dev=S-med
zz,xx=np.meshgrid(z,x,indexing='ij'); mask=(zz>20)&(zz<37)&(np.hypot(zz-cz,xx-cx)>6)&(xx>3)&(xx<R*dx-3)
i=np.argmax(np.abs(dev)*mask); tz,tx=zz.flat[i],xx.flat[i]; c0=dev.flat[i]
rr=np.hypot(zz-tz,xx-tx); prof=[dev[(rr>=r)&(rr<r+0.25)].mean() for r in np.arange(0,8,0.25)]
rad=0.25*np.argmax(np.abs(np.array(prof))<abs(c0)/2); print('low-contrast target: z %.1f x %.1f mm, contrast (smoothed) %.1f dB, radius ~%.1f mm'%(tz,tx,c0,rad))
def metr(D,cz_,cx_,r_in):
    rr=np.hypot(zz-cz_,xx-cx_); ins=rr<0.7*r_in; ring=(rr>1.3*r_in)&(rr<1.3*r_in+2.5)
    a,b=D[ins],D[ring]; C=a.mean()-b.mean(); cnr=abs(C)/np.sqrt(a.var()+b.var())
    lo,hi=min(a.min(),b.min()),max(a.max(),b.max()); h1,_=np.histogram(a,200,(lo,hi)); h2,_=np.histogram(b,200,(lo,hi))
    g=1-np.minimum(h1/h1.sum(),h2/h2.sum()).sum(); return C,cnr,g
print('%-42s | киста: контраст CNR gCNR | мишень: контраст CNR gCNR'%'')
for name,Ps in V.items():
    rc=[];rt=[]
    for P in Ps:
        D=10*np.log10(P+1e-3); rc.append(metr(D,cz,cx,3.0)); rt.append(metr(D,tz,tx,rad))
    c=np.mean(rc,0); t=np.mean(rt,0)
    print('%-42s | %6.1f %5.2f %5.3f | %6.1f %5.2f %5.3f'%(name,c[0],c[1],c[2],t[0],t[1],t[2]))
