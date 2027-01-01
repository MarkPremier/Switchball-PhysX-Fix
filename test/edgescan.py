"""test/edgescan.py <folder of edgescan.sh> : per angle, the drops per frame in flight, piled in one spot, spread and visible in front, over the edge, and inside or under the wood"""
import sys,struct,glob,os,numpy as np
T=-6.254; rows=[]
for d in sorted(glob.glob(sys.argv[1]+'/*'),key=lambda p:tuple(map(float,os.path.basename(p).split('_')))):
    b=open(d+'/caveworld5.frames','rb').read(); k=0; F=[]
    while k<len(b): t,n=struct.unpack_from('<ii',b,k); F.append((t/60,np.frombuffer(b,'<f4',n*8,k+8).reshape(-1,8))); k+=8+32*n
    F=[a[a[:,2]>50] for t,a in F if t>3]; N=len(F); a=np.vstack(F); x,y,z=a.T[:3]
    hid=((z>55.64)&(z<55.9)&(y<-6.06)&(abs(x-7.25)<1.9))|((y<T-.01)&(y>-7)&(z>52)&(z<61))
    front=(z<55.645)&(y>T-.01); jet=front&(np.hypot(a[:,4],a[:,6])>6); rest=front&~jet; over=(z>55.645)&~hid&(y>T-.5)
    g=np.round(a[rest|hid][:,:3]/.06).astype(int); pile=0
    if len(g): u,c=np.unique(g,axis=0,return_counts=True); pile=c[c>N*12].sum()/N
    ar=len(np.unique(np.round(a[rest][:,[0,2]]/.15).astype(int),axis=0)) if rest.any() else 0
    rows.append((os.path.basename(d),len(a)/N,jet.sum()/N,rest.sum()/N,ar,over.sum()/N,hid.sum()/N,pile)); 
print('lift_yaw  alive  jet  resting in front (area)  over  INSIDE/UNDER  PILED IN ONE SPOT')
for r in rows: print(f'{r[0]:8} {r[1]:6.0f} {r[2]:4.0f} {r[3]:8.0f} ({r[4]:4d}) {r[5]:10.0f} {r[6]:10.0f} {r[7]:12.0f}')
