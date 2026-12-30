"""python test/clothpic.py out.png a.bin b.bin ... : draws dumped cloths (clothtest DUMP=) with the ball, seen from above and to the side"""
import sys, struct, zlib, numpy as np
S=330; ims=[]
for f in sys.argv[2:]:
    b=open(f,'rb').read(); nv,ni,w,_=struct.unpack_from('<4I',b); g=np.frombuffer(b,'<f4',3,16); p=np.frombuffer(b,'<f4',nv*3,28).reshape(-1,3); ix=np.frombuffer(b,'<u4',ni,28+12*nv).reshape(-1,3)
    first=globals().setdefault('C',{}).setdefault(f.rsplit('_',1)[0],p[:].mean(0)); a,e=.8,.75
    R=np.array([[np.cos(a),0,-np.sin(a)],[-np.sin(e)*np.sin(a),np.cos(e),-np.sin(e)*np.cos(a)],[np.cos(e)*np.sin(a),np.sin(e),np.cos(e)*np.cos(a)]])
    T=lambda q:((q-first)@R.T)*[78,-78,1]+[S/2,S/3,0]; q=T(p); im=np.full((S,S,3),(120,150,200),np.uint8); z=np.full((S,S),-1e9)
    for n,t in enumerate(ix):
        A,B,C_=q[t]; x0,y0=np.floor(q[t,:2].min(0)).astype(int); x1,y1=np.ceil(q[t,:2].max(0)).astype(int)+1; x0,y0=max(x0,0),max(y0,0); x1,y1=min(x1,S),min(y1,S)
        if x0>=x1 or y0>=y1: continue
        Y,X=np.mgrid[y0:y1,x0:x1]; D=(B[1]-C_[1])*(A[0]-C_[0])+(C_[0]-B[0])*(A[1]-C_[1])
        if abs(D)<1e-6: continue
        l=((B[1]-C_[1])*(X-C_[0])+(C_[0]-B[0])*(Y-C_[1]))/D; m=((C_[1]-A[1])*(X-C_[0])+(A[0]-C_[0])*(Y-C_[1]))/D; k=1-l-m; Z=l*A[2]+m*B[2]+k*C_[2]; ok=(l>=-.01)&(m>=-.01)&(k>=-.01)&(Z>z[y0:y1,x0:x1])
        c=n//2; r,s=divmod(c,w-1); nn=np.cross(p[t[1]]-p[t[0]],p[t[2]]-p[t[0]]); sh=.55+.45*abs(nn[1])/(np.linalg.norm(nn)+1e-9); col=(np.array((235,235,215) if (r//3+s//3)%2 else (170,185,215))*sh).astype(np.uint8)
        im[y0:y1,x0:x1][ok]=col; z[y0:y1,x0:x1][ok]=Z[ok]
    c=T(g[None])[0]; Y,X=np.mgrid[0:S,0:S]; d=((X-c[0])**2+(Y-c[1])**2)/(78*.3)**2; ok=(d<1)&(c[2]+.3*np.sqrt(np.maximum(0,1-d))>z); im[ok]=(60,60,70); ims.append(im)
W=6; ims+= [ims[0]*0]*((-len(ims))%W); I=np.concatenate([np.concatenate(ims[i:i+W],1) for i in range(0,len(ims),W)],0); H,L=I.shape[:2]
c=lambda t,z:struct.pack('>I',len(z))+t+z+struct.pack('>I',zlib.crc32(t+z)); open(sys.argv[1],'wb').write(b'\x89PNG\r\n\x1a\n'+c(b'IHDR',struct.pack('>IIBBBBB',L,H,8,2,0,0,0))+c(b'IDAT',zlib.compress(b''.join(b'\0'+r.tobytes() for r in I)))+c(b'IEND',b''))
