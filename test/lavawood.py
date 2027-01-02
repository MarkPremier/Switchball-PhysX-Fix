"""test/lavawood.py <frames> : drops per frame inside each of the ramp's posts and beams, and how the jet stands on both sides of them"""
import sys,struct,numpy as np
b=open(sys.argv[1],'rb').read(); k=0; F=[]
while k<len(b): t,n=struct.unpack_from('<ii',b,k); a=np.frombuffer(b,'<f4',n*8,k+8).reshape(-1,8); k+=8+32*n; F+=[a] if t>180 else []
a=np.vstack(F); N=len(F); x,y,z=a.T[:3]
for n,c,h in (('post at the bend (1979)',(-21.244,11.67,-27.64),(.1,.5,.1)),('beam at the bend (1977)',(-21.244,12.27,-27.64),(.1,.1,.5)),('post at the high end (1973)',(-22.76,12.44,-27.63),(.1,.5,.1)),('beam at the high end (1993)',(-22.76,13.04,-27.63),(.1,.1,.5))):
    f=lambda dz,g=.02:((abs(x-c[0])<h[0]-g)&(abs(y-c[1])<h[1]-g)&(abs(z-c[2]-dz)<h[2]-g)).sum()/N
    print(f'  {n}: in front {f(h[2]*2+.1):.2f}, INSIDE {f(0):.2f}, behind {f(-h[2]*2-.1):.2f}')
