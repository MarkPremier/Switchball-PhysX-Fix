"""python test/jet.py <frames> : how wide the cannon's jet is at each distance from the nozzle, before it meets the crates"""
import struct,sys,numpy as np
b=open(sys.argv[1],'rb').read(); k=0; F=[]
while k<len(b): t,n=struct.unpack_from('<ii',b,k); F.append((t/60,np.frombuffer(b,'<f4',n*8,k+8).reshape(-1,8))); k+=8+32*n
W={}
for t,a in F:
    if t<1.5: continue
    a=a[a[:,0]>40]; r=16.86-a[:,2]
    for m in (.5,1,2,3,4,5):
        q=a[abs(r-m)<.12]
        if len(q)>=8: W.setdefault(m,[]).append((np.ptp(np.percentile(q[:,0],[5,95])),np.ptp(np.percentile(q[:,1],[5,95])),len(q)))
print('width x height:',' '.join('%g: %.2fx%.2f'%(m,*np.median(np.array(w),0)[:2]) for m,w in sorted(W.items())),'| in flight',int(np.median([len(a[a[:,0]>40]) for t,a in F if t>1.5])))
