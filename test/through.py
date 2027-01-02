"""python test/through.py <run folder> <level> [settle seconds] : how many drops go through the walls, lamps, barrels and other bulky things of a level, by type (needs EVERY=1 or 2)"""
import sys,struct,numpy as np
from pathlib import Path
d,lv=sys.argv[1:3]; s=open(f'test/out/{lv}.scene','rb').read(); nm,ni=struct.unpack_from('<ii',s); k=8; ms=[]
for _ in range(nm):
    n,nv,nx=struct.unpack_from('<32sii',s,k); k+=40; v=np.frombuffer(s,'<f4',nv*3,k).reshape(-1,3); k+=12*nv; f=np.frombuffer(s,'<u2',nx,k).reshape(-1,3); k+=2*nx; ms.append((n.split(b'\0')[0].decode(),v,f))
A=("EDGE_CORNER","LAMP_","ENGINE_","BARREL_","PIPE_GLASS","HOVER_","CHECKPOINT","MORPH","PUMP","GENERATOR","MAGNET","FLOORFAN","PUSHPOLE_STAND","CANNON_FOOT","BRIDGE_HALFPIPE","EDGE")
O=[]
for i in range(ni):
    q=struct.unpack_from('<iiiifff12f',s,k+76*i); t,v,f=ms[q[0]]
    if q[3] or 'PROPELLER' in t or not(t.startswith(A) or t=='FAN'): continue
    w=v@np.array(q[7:16]).reshape(3,3)+np.array(q[16:19]); O.append((t,np.array(q[16:19]),w[f].astype('f4'),w.min(0)-.01,w.max(0)+.01))
b=open(f'{d}/{lv}.frames','rb').read(); k=0; last=None; hit={}; near={}; inside={}; back={}; most=0
while k<len(b):
    t,n=struct.unpack_from('<ii',b,k); a=np.frombuffer(b,'<f4',n*8,k+8).reshape(-1,8); k+=8+32*n; most=max(most,n); ids=a[:,7].astype(np.int64); order=np.argsort(ids); ids=ids[order]; p=a[order,:3]
    if last is not None and len(ids) and len(last[0]):
        j=np.searchsorted(last[0],ids); ok=(j<len(last[0])); ok[ok]&=last[0][j[ok]]==ids[ok]; P=last[1][j[ok]]; D=p[ok]-P; L=np.linalg.norm(D,axis=1); m=(L>1e-4)&(L<.5); P,D,I=P[m],D[m],ids[ok][m]; lo,hi=np.minimum(P,P+D),np.maximum(P,P+D)
        if len(P):
            LO,HI=lo.min(0),hi.max(0)
            for o,(ty,pos,T,a0,a1) in enumerate(O):
                if (a0>HI).any() or (a1<LO).any(): continue
                c=np.nonzero(((hi>a0)&(lo<a1)).all(1))[0]
                if not len(c): continue
                near[o]=near.get(o,0)+len(c)
                e1=T[:,1]-T[:,0]; e2=T[:,2]-T[:,0]
                for q in np.array_split(c,len(c)//400+1):
                    Q,R=P[q][:,None],D[q][:,None]; h=np.cross(R,e2[None]); det=(h*e1[None]).sum(-1); g=np.abs(det)>1e-12; iv=np.where(g,1/np.where(g,det,1),0); S=Q-T[None,:,0]; u=(S*h).sum(-1)*iv; z=np.cross(S,e1[None]); v=(R*z).sum(-1)*iv; w=(e2[None]*z).sum(-1)*iv
                    x=g&(u>=0)&(v>=0)&(u+v<=1)&(w>=0)&(w<=1)
                    for i in np.nonzero(x.any(1))[0]:
                        for y in sorted(np.nonzero(x[i])[0],key=lambda y:w[i,y]):
                            nn=np.cross(e1[y],e2[y]); nn/=np.linalg.norm(nn)+1e-12; K=(o,int(I[q[i]]))
                            if det[i,y]>0: inside[K]=nn          # goes in through the front of a face
                            elif K in inside:                    # comes out: by the face it went in, or on the other side
                                if inside.pop(K)@nn>0.5: back[o]=back.get(o,0)+1
                                else: hit[o]=hit.get(o,0)+1
    last=(ids,p)
T={}
for o,c in near.items(): x=T.setdefault(O[o][0],[0,0]); x[0]+=hit.get(o,0); x[1]+=c
print(f'{d.split("/")[-1]}: most drops {most}, went through {sum(x[0] for x in T.values())}, dipped in and came back {sum(back.values())}, still inside {len(inside)} |',', '.join(f'{t} {x[0]} (of {x[1]} close)' for t,x in sorted(T.items(),key=lambda z:-z[1][0])))
