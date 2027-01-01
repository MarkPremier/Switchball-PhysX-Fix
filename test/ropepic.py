"""test/ropepic.py out.png : the ropes of rope_test.sh (test/out/t_rope/*.bin), drawn with HD's rod model, textures and lighting formula: HD as it is above, the round rope below"""
import sys,struct,numpy as np,cv2; sys.path.insert(0,'test')
from dds import dds
R='P:/SteamLibrary/steamapps/common/Switchball/data/bod/common/render/'; tex=[cv2.resize(dds(open(R+'texture/%s_rope.dds'%k,'rb').read()).astype(np.float32),(512,512),interpolation=cv2.INTER_AREA) for k in 'dn']
b=open(R+'model/rm_rope_medium_medium.aem','rb').read()[4:]      # 28 points of 64 bytes at 0x58, 24 triangles
nv=28; V=np.array([struct.unpack_from('<5f4x9f',b,0x50+4+64*i) for i in range(nv)]); MI=np.frombuffer(b,np.uint16,72,0x754)
def load(f):
    d=open(f,'rb').read(); N=struct.unpack_from('<i',d)[0]; M=np.frombuffer(d,np.float32,N*16,4).reshape(N,4,4); o=4+64*N; n,ni=struct.unpack_from('<2I',d,o); o+=8; p=np.frombuffer(d,np.float32,n*3,o).reshape(-1,3); o+=12*n; q=-np.frombuffer(d,np.float32,n*3,o).reshape(-1,3); o+=12*n; u=np.frombuffer(d,np.float32,n*2,o).reshape(-1,2); o+=8*n; return M,p,q,u,np.frombuffer(d,np.uint16,ni,o).reshape(-1,3)
def draw(P,Nn,T,B,uv,I,eye,at,W,H,fov):
    f=at-eye; f/=np.linalg.norm(f); r=np.cross(f,[0,1,0]); r/=np.linalg.norm(r); up=np.cross(r,f); rel=P-eye; z=rel@f; s=H/2/np.tan(fov/2); X=W/2+rel@r/z*s; Y=H/2-rel@up/z*s
    col=np.zeros((H,W,3),np.float32)+np.array([.30,.33,.36])**2.2; zb=np.full((H,W),1e9,np.float32); key=np.array([.35,.85,.45]); key/=np.linalg.norm(key); fill=np.array([-.6,.1,.6]); fill/=np.linalg.norm(fill)
    for t in I:
        x,y,w=X[t],Y[t],1/z[t]; a=(x[1]-x[0])*(y[2]-y[0])-(x[2]-x[0])*(y[1]-y[0])
        if abs(a)<1e-9: continue
        x0,x1,y0,y1=int(max(0,x.min())),int(min(W-1,x.max()+1)),int(max(0,y.min())),int(min(H-1,y.max()+1))
        if x1<x0 or y1<y0: continue
        gx,gy=np.meshgrid(np.arange(x0,x1+1)+.5,np.arange(y0,y1+1)+.5); l1=((gx-x[0])*(y[2]-y[0])-(x[2]-x[0])*(gy-y[0]))/a; l2=((x[1]-x[0])*(gy-y[0])-(gx-x[0])*(y[1]-y[0]))/a; l0=1-l1-l2; L=np.stack([l0*w[0],l1*w[1],l2*w[2]],-1); iz=L.sum(-1); ok=(l0>=0)&(l1>=0)&(l2>=0)&(1/np.maximum(iz,1e-9)<zb[y0:y1+1,x0:x1+1])
        if not ok.any(): continue
        L=L[ok]/iz[ok][:,None]; tc=L@uv[t]; px=(tc[:,0]*512).astype(int)%512; py=(tc[:,1]*512).astype(int)%512; al=(tex[0][py,px,:3]/255*.95+.05)**2; ns=(tex[1][py,px][:,[3,1]]/255*2-1)*8; nz=np.sqrt(1-np.clip((ns**2).sum(1),0,1)); n=ns[:,:1]*(L@T[t])+ns[:,1:]*(L@B[t])+nz[:,None]*(L@Nn[t]); n/=np.linalg.norm(n,axis=1)[:,None]+1e-9
        c=al*(.3*.8+1.4*np.maximum(n@key,0)[:,None]*np.array([1,.95,.85])+.35*np.maximum(n@fill,0)[:,None]*np.array([.7,.8,1]))*1.2; sub=col[y0:y1+1,x0:x1+1]; sub[ok]=c; zs=zb[y0:y1+1,x0:x1+1]; zs[ok]=1/iz[ok]
    return col
def rods(M):
    P,N,T,B,U,I=[],[],[],[],[],[]
    for k,m in enumerate(M):
        P.append(V[:,:3]@m[:3,:3]+m[3,:3]); N.append(V[:,5:8]@m[:3,:3]); T.append(V[:,8:11]@m[:3,:3]); B.append(V[:,11:14]@m[:3,:3]); U.append(V[:,3:5]); I.append(MI.reshape(-1,3).astype(int)+k*nv)
    u=lambda a:(lambda v:v/(np.linalg.norm(v,axis=1)[:,None]+1e-9))(np.concatenate(a)); return np.concatenate(P),u(N),u(T),u(B),np.concatenate(U),np.concatenate(I)
def pair(f,dist,shift=(0,0,0),W=760,H=420,S=2):
    M,p,q,u,I=load(f); c=(p.min(0)+p.max(0))/2+np.array(shift); eye=c+np.array([.25,.3,1.])*dist; k=np.ones(len(p)); out=[]
    for g in (rods(M),(p,q,np.tile([1.,0,0],(len(p),1)),np.tile([0,0,1.],(len(p),1)),u,I.astype(int))):
        a=draw(*g,eye,c,W*S,H*S,.7); a=cv2.resize(a,(W,H),interpolation=cv2.INTER_AREA); out.append((np.clip(a*.9,0,1)**(1/2.2)*255).astype(np.uint8)[...,::-1])
    return np.concatenate(out,0)
if __name__=='__main__':
    d='test/out/t_rope/'; a=np.concatenate([pair(d+"10.bin",2.7,(0,.02,0)),pair(d+"11.bin",1.15,(0,.01,0))],1)
    for t,y in (('HD now: straight rods',28),('Smooth rope',448)): cv2.putText(a,t,(14,y),cv2.FONT_HERSHEY_SIMPLEX,.75,(255,255,255),2,cv2.LINE_AA)
    cv2.imwrite(sys.argv[1],a)
