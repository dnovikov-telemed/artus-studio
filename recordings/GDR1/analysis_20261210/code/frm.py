import numpy as np, sys
def read_frm(fn):
    d=np.fromfile(fn,dtype=np.uint8)
    # trailer: last nonzero
    nz=np.nonzero(d)[0]; last=nz[-1]
    # walk back over doubled-pair region
    i=last-200
    # find region where pairs equal over long stretch: scan backwards in 1024-byte blocks
    end=len(d)
    pos=last-6000
    while pos>0:
        blk=d[pos:pos+4096]; e=(blk[0::2]==blk[1::2]).mean(); nzf=(blk!=0).mean()
        if not (e>0.98 and nzf>0.5): break
        pos-=4096
    # refine start: first index after pos where long run of doubled nonzero starts
    seg=d[pos:pos+8192]
    st=None
    for k in range(0,len(seg)-64):
        s=seg[k:k+64]
        if (s[0::2]==s[1::2]).all() and (s!=0).all(): st=pos+k; break
    hdr=d[st-160:st]
    u16=np.frombuffer(hdr.tobytes()[ (st-160)%2: ],dtype='<u2') if False else None
    best=None
    for off in range(st-200,st-2):
        S=int(d[off])|(int(d[off+1])<<8)
        if 200<=S<=1500:
            for off2 in range(off+2,min(st-2,off+12),2):
                L=int(d[off2])|(int(d[off2+1])<<8)
                if 100<=L<=600:
                    n=S*L*2
                    if st+n<=len(d) and (best is None or abs((last-st)-n)<best[0]): best=(abs((last-st)-n),S,L)
    _,S,L=best
    v=d[st:st+S*L*2].reshape(L,S*2)[:,0::2].astype(float)
    return v,st,S,L
if __name__=='__main__':
    B='/mnt/user-data/uploads/rx/recordings/GDR1/Edan_20261210/-20261126191526-/RawData/'
    for i in range(1,13):
        v,st,S,L=read_frm(B+f'{i:08d}.frm'); np.save(f'raw{i:02d}.npy',v)
        print(i,'start',st,'S',S,'L',L,'mean',v.mean().round(1),'first',v[1,:6])
