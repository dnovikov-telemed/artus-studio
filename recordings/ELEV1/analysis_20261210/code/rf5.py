import numpy as np,sys
def read_rf5(fn):
    d=open(fn,'rb').read(); off=0
    tag=d[:6].decode(); off=6; assert tag=='RF0005'
    frames=[]
    while off+52<=len(d):
        A=np.frombuffer(d,'<i4',13,off); off+=52
        h=dict(nfr=A[0],hsz=A[1],fsz=A[2],mode=A[3],src=A[4],ftx=A[5],fps=A[6]/100,L=A[7],R=A[8],Ts=A[9],bits=A[10],start_depth=A[11],P=max(1,A[12]))
        if h['bits'] not in (16,32): break
        R,L,P=h['R'],h['L'],h['P']
        pos=np.frombuffer(d,'<i4',3*R,off); off+=12*R
        h['beam_x_um']=pos[0::3]/10.0; h['angle']=pos[2::3]/1e6; h['pos_raw']=pos
        nts=R*P; h['ts']=np.frombuffer(d,'<u4',nts,off); off+=4*nts
        npl=L*P*R; iq=(h['src']==4); n=npl*(2 if iq else 1)
        if off+2*n>len(d): break
        x=np.frombuffer(d,'<i2',n,off).astype(np.float32); off+=2*n
        I=x[:npl].reshape(R,P,L)[:,0,:].T  # L x R  (MATLAB reshape L,P,R col-major)
        Q=x[npl:].reshape(R,P,L)[:,0,:].T if iq else None
        frames.append((h,I,Q))
    return frames
if __name__=='__main__':
    fr=read_rf5(sys.argv[1]); h=fr[0][0]
    print(len(fr),{k:v for k,v in h.items() if not isinstance(v,np.ndarray)})
    print('beam pos raw first',h['pos_raw'][:9],'last',h['pos_raw'][-3:])
    I,Q=fr[0][1],fr[0][2]; print(I.shape, np.abs(I).max(), None if Q is None else np.abs(Q).max())
