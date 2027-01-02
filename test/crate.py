"""python test/crate.py <run folder> : where water leaves Cloud World 5's cannon platform. Followed drop by drop: how each gets below the floor: over a kerb, over a corner board, through a corner board, or through the floor itself"""
import sys,struct,numpy as np
d=sys.argv[1]; b=open(f'{d}/cloudworld5.frames','rb').read(); k=0; last={}; out={}; seen=set(); n_in=0
X0,X1,Z0,Z1,Y=-62.41,-58.30,67.93,75.96,-25.12       # PLATFORM_4X8
def corner(x,z): return (x>-59.36 or x<-61.37) and (z>73.94 or z<69.94)      # where the 1 high boards stand
crossed={}; where=[]
while k<len(b):
    t,n=struct.unpack_from('<ii',b,k); a=np.frombuffer(b,'<f4',n*8,k+8).reshape(-1,8); k+=8+32*n; a=a[a[:,7].astype(int)&1==1]
    if t<120: continue
    for x,y,z,_,_,_,_,i in a.tolist():
        i=int(i); o=last.get(i)
        if o and abs(o[0]-x)+abs(o[1]-y)+abs(o[2]-z)<.8:
            was=X0<o[0]<X1 and Z0<o[2]<Z1; now=X0<x<X1 and Z0<z<Z1
            if was and o[1]>Y-.02:
                if now and y<Y-.06: out['through the floor']=out.get('through the floor',0)+1; where.append((x,z))
                elif not now and y<-23.9:
                    c='corner board, over the top' if corner(o[0],o[2]) and o[1]>-24.15 else 'THROUGH a corner board' if corner(o[0],o[2]) else 'over a kerb' if o[1]>-25.0 else 'through a kerb'
                    if o[0]<-62.2 and 70.9<o[2]<72.95: c='off at the bridge'
                    out[c]=out.get(c,0)+1; where.append((x,z))
        last[i]=(x,y,z); seen.add(i)
print(d.split('crate_')[-1],'|',', '.join(f'{a} {b}' for a,b in sorted(out.items(),key=lambda q:-q[1])),'| last frame',n)
if where: w=np.array(where); h,_,_=np.histogram2d(w[:,0],w[:,1],bins=[np.arange(-63,-57,1),np.arange(67,78,1)]); print('   by x (down) and z (67..77)'); print('\n'.join('   '+' '.join(f'{int(v):5d}' for v in r) for r in h))
