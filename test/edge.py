"""python test/edge.py <frames> : where the cave cannon's drops go at the wooden edge (face about z 55.62, top -6.03, deck -6.25)"""
import struct,sys,numpy as np
b=open(sys.argv[1],'rb').read(); k=0; F=[]
while k<len(b): t,n=struct.unpack_from('<ii',b,k); F.append((t/60,np.frombuffer(b,'<f4',n*8,k+8).reshape(-1,8))); k+=8+32*n
T0=float(sys.argv[2]) if len(sys.argv)>2 else 2.5
F=[(t,a[(abs(a[:,0]-7.25)<9)&(a[:,2]>45)&(a[:,2]<75)]) for t,a in F if t>T0]; N=len(F); A=np.vstack([a for t,a in F]); x,y,z=A.T[:3]; c=lambda m:int(m.sum()/N)
front=(z<55.64)&(z>53)&(y>-6.33)
print('alive %d | jet %d | against the edge: low %d, thrown up (over -5.95, slow side) %d | spread in front: width %.1f, depth %.1f | over the edge %d | UNDER the deck %d'%(len(A)/N,c(front&(abs(x-7.25)<.35)&(z<55.2)),c(front&(z>55.2)&(y<-5.95)),c((z>55.2)&(z<56)&(y>-5.95)&(abs(x-7.25)>.35)),np.ptp(np.percentile(x[front],[3,97])) if front.sum()>9 else 0,55.64-np.percentile(z[front&(abs(x-7.25)>.5)],5) if (front&(abs(x-7.25)>.5)).sum()>9 else 0,c((z>55.9)&(y>-6.3)),c((y<-6.33)&(y>-7.5)&(z>53)&(z<61)&(abs(x-7.25)<4))))
seam=(abs(y+6.254)<.012)&(abs(z-55.634)<.012); h=y+6.254
print('   in the seam %d | height over the deck near the edge: half above %.2f, top tenth above %.2f'%(c(seam),*np.percentile(h[(z>54.6)&(z<55.64)&(abs(x-7.25)>.3)],[50,90])))
