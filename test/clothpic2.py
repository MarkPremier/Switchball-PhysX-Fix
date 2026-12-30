"""python test/clothpic2.py out.png zoom a_18 b_36 ... : top row HD's own picture (.bin), bottom row the mod's (.msg), with a checked cloth texture"""
import sys, struct, zlib, numpy as np
S=480; K=float(sys.argv[2]); rows=[[],[]]
def draw(p,uv,ix,g,first):
    a,e=.8,.95; R=np.array([[np.cos(a),0,-np.sin(a)],[-np.sin(e)*np.sin(a),np.cos(e),-np.sin(e)*np.cos(a)],[np.cos(e)*np.sin(a),np.sin(e),np.cos(e)*np.cos(a)]])
    T=lambda q:((q-first)@R.T)*[K,-K,K]+[S/2,S/2,0]; q=T(p); im=np.full((S,S,3),(20,35,130),np.uint8); z=np.full((S,S),-1e9)
    for t in ix:
        if t[0]==t[1]: continue
        A,B,C=q[t]; x0,y0=np.maximum(np.floor(q[t,:2].min(0)).astype(int),0); x1,y1=np.minimum(np.ceil(q[t,:2].max(0)).astype(int)+1,S)
        if x0>=x1 or y0>=y1: continue
        Y,X=np.mgrid[y0:y1,x0:x1]; D=(B[1]-C[1])*(A[0]-C[0])+(C[0]-B[0])*(A[1]-C[1])
        if abs(D)<1e-6: continue
        l=((B[1]-C[1])*(X-C[0])+(C[0]-B[0])*(Y-C[1]))/D; m=((C[1]-A[1])*(X-C[0])+(A[0]-C[0])*(Y-C[1]))/D; k=1-l-m; Z=l*A[2]+m*B[2]+k*C[2]; ok=(l>=-1e-6)&(m>=-1e-6)&(k>=-1e-6)&(Z>z[y0:y1,x0:x1])
        w=l[...,None]*uv[t[0]]+m[...,None]*uv[t[1]]+k[...,None]*uv[t[2]]; n=np.cross(p[t[1]]-p[t[0]],p[t[2]]-p[t[0]]); sh=.6+.4*abs(n[1])/(np.linalg.norm(n)+1e-12)
        c=np.where(((np.floor(w[...,0]*2)+np.floor(w[...,1]*2))%2)[...,None]>0,(225,205,165),(140,150,185))*sh*(.93+.07*(np.floor(w[...,0:1]*40)%2)); im[y0:y1,x0:x1][ok]=c[ok].astype(np.uint8); z[y0:y1,x0:x1][ok]=Z[ok]
    c=T(g[None])[0]; Y,X=np.mgrid[0:S,0:S]; d=((X-c[0])**2+(Y-c[1])**2)/(K*.3)**2; ok=(d<1)&(c[2]+K*.3*np.sqrt(np.maximum(0,1-d))>z); im[ok]=(60,60,70); return im
for f in sys.argv[3:]:
    b=open(f+'.bin','rb').read(); nv,ni=struct.unpack_from('<2I',b); g=np.frombuffer(b,'<f4',3,16); p=np.frombuffer(b,'<f4',nv*3,28).reshape(-1,3).astype(float); ix=np.frombuffer(b,'<u4',ni,28+12*nv).reshape(-1,3)
    h=open(f+'.msg','rb').read(); n,m=struct.unpack_from('<2I',h); q=np.frombuffer(h,'<f4',n*3,20).reshape(-1,3).astype(float); uv=np.frombuffer(h,'<f4',n*2,20+12*n).reshape(-1,2).astype(float); jx=np.frombuffer(h,'<u2',m,20+20*n).reshape(-1,3)
    c=p[nv-min(30,nv//20):].mean(0); rows[0].append(draw(p,p[:,[0,2]]*2,ix,g,c)); rows[1].append(draw(q,uv,jx,g,c))
I=np.concatenate([np.concatenate(r,1) for r in rows],0); H,L=I.shape[:2]; c=lambda t,z:struct.pack('>I',len(z))+t+z+struct.pack('>I',zlib.crc32(t+z)); open(sys.argv[1],'wb').write(b'\x89PNG\r\n\x1a\n'+c(b'IHDR',struct.pack('>IIBBBBB',L,H,8,2,0,0,0))+c(b'IDAT',zlib.compress(b''.join(b'\0'+r.tobytes() for r in I)))+c(b'IEND',b''))
