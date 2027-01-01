"""test/edgepath.py <frames> : per half second, where the cannon's water is: in front of the wooden edge, over it, hidden in or under the wood, or fallen through; L and R are the sides of x 6.857, a border between two of PhysX's fluid cells"""
import sys,struct,numpy as np
b=open(sys.argv[1],'rb').read(); k=0; print('   s alive  front L/R   over L/R  HIDDEN L/R  FALLEN L/R')
while k<len(b):
    t,n=struct.unpack_from('<ii',b,k); a=np.frombuffer(b,'<f4',n*8,k+8).reshape(-1,8); k+=8+32*n; a=a[a[:,2]>50]
    if not len(a): continue
    x,y,z=a.T[:3]; r=x>6.857; on=(z<62.3)&(x>3.4)&(x<11.1); fell=on&(y<-6.45); hid=on&~fell&(z>55.66)&(y<-6.11); front=on&~fell&~hid&(z<55.66); over=on&~fell&~hid&~front
    print(f'{t/60:5.1f} {len(a):5d}',' '.join(f'{(m&~r).sum():5d}/{(m&r).sum():<5d}' for m in (front,over,hid,fell)))
