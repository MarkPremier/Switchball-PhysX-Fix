"""python test/jetline.py <run folder> ... : is Cloud World 5's jet one stream? How far its drops lie sideways (z) and from the middle of the fall (along 1-unit steps of x), and where strays are"""
import sys,struct,numpy as np
for d in sys.argv[1:]:
    b=open(f'{d}/cloudworld5.frames','rb').read();i=0;fr=[]
    while i<len(b): k,n=struct.unpack_from('<ii',b,i);fr.append(np.frombuffer(b,'<f4',n*8,i+8).reshape(-1,8));i+=8+32*n
    fr=fr[len(fr)//3:]; a=np.concatenate([f[f[:,7].astype(int)&1==1] for f in fr]); v=a[:,4:7]
    t=np.linspace(0,3,3001); D=.05; vx=11*np.exp(-D*t); px=-61.5842+11/D*(1-np.exp(-D*t)); py=-24.0518-9.81/D*(t-(1-np.exp(-D*t))/D); P=np.c_[px,py]
    x=np.searchsorted(px,a[:,0]).clip(0,3000); off=np.min([np.hypot(a[:,0]-P[np.clip(x+o,0,3000),0],a[:,1]-P[np.clip(x+o,0,3000),1]) for o in range(-300,301,6)],axis=0); off=np.hypot(off,a[:,2]-71.943); far=off>.4
    print(d.split('/')[-1],f'{len(a)/len(fr):.0f} drops | off the line: median {np.median(off):.2f}, 9 in 10 within {np.percentile(off,90):.2f}, strays {far.mean()*100:.1f}%'); h=np.histogram(a[far,0],bins=range(-64,-34,3)); print('   strays by x',dict(zip(h[1].tolist(),(h[0]/len(fr)).round().astype(int).tolist())))
