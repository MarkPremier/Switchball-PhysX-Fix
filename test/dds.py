"""DXT1/DXT5 top level of a .dds (bytes) as an RGBA array; unpack07(path) opens a file of the 2007 archive first"""
import sys,struct,numpy as np
def dds(b):
    h,w=struct.unpack_from('<II',b,12); four=b[84:88]; bs=8 if four==b'DXT1' else 16; n=(w//4)*(h//4); a=np.frombuffer(b,np.uint8,n*bs,128).reshape(n,bs); c=a[:,-8:]
    c0=c[:,0].astype(int)|c[:,1].astype(int)<<8; c1=c[:,2].astype(int)|c[:,3].astype(int)<<8
    f=lambda c:np.stack([(c>>11)*255//31,((c>>5)&63)*255//63,(c&31)*255//31],1)
    A,B=f(c0),f(c1); o=(c0>c1)|(bs==16); pal=np.stack([A,B,np.where(o[:,None],(2*A+B)//3,(A+B)//2),np.where(o[:,None],(A+2*B)//3,0)],1)
    bits=c[:,4:8].astype(np.uint32); bits=bits[:,0]|bits[:,1]<<8|bits[:,2]<<16|bits[:,3]<<24; px=pal[np.arange(n)[:,None],(bits[:,None]>>(2*np.arange(16,dtype=np.uint32)))&3]; al=np.full((n,16),255)
    if bs==16:
        a0,a1=a[:,0].astype(int),a[:,1].astype(int); pa=np.zeros((n,8),int); pa[:,0]=a0; pa[:,1]=a1; big=a0>a1
        for k in range(1,7): pa[:,k+1]=np.where(big,((7-k)*a0+k*a1)//7,((5-k)*a0+k*a1)//5 if k<5 else (0 if k==5 else 255))
        v=np.zeros(n,np.uint64)
        for k in range(6): v|=a[:,2+k].astype(np.uint64)<<np.uint64(8*k)
        al=pa[np.arange(n)[:,None],((v[:,None]>>(np.uint64(3)*np.arange(16,dtype=np.uint64)))&np.uint64(7)).astype(int)]
    return np.concatenate([px,al[:,:,None]],2).reshape(h//4,w//4,4,4,4).transpose(0,2,1,3,4).reshape(h,w,4).astype(np.uint8)
def unpack07(n):
    sys.path.insert(0,'.'); import swport; return bytes(swport.unpack(open('original2007/packed/resource/'+n,'rb').read()))
