"""python test/edgepic.py <out.png> <label=frames file> ... : the cave cannon's water at the wooden edge, drawn by the DLL's own code from roughly the player's view. AT=seconds,.. DLL=path"""
import sys,struct,subprocess,shutil,tempfile,os,numpy as np,cv2
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
R=Path(__file__).resolve().parent.parent; at=[float(x) for x in os.environ.get('AT','2.6,3.4').split(',')]; EYE=eval(os.environ.get('EYE','(8.3,-3.6,52.3)')); TO=eval(os.environ.get('TO','(7.2,-6.1,55.2)'))
s=open(R/'test/out/caveworld5.scene','rb').read(); nm,ni=struct.unpack_from('<ii',s); k=8; ms=[]; tris=[]
for _ in range(nm): n,nv,nx=struct.unpack_from('<32sii',s,k); k+=40; v=np.frombuffer(s,'<f4',nv*3,k).reshape(-1,3); k+=12*nv; f=np.frombuffer(s,'<u2',nx,k).reshape(-1,3); k+=2*nx; ms.append((n.split(b'\0')[0].decode(),v,f))
for i in range(ni):
    q=struct.unpack_from('<iiiifff12f',s,k+76*i); n,v,f=ms[q[0]]; pos=np.array(q[16:19])
    if np.linalg.norm(pos-np.array(TO))>25 or n.startswith(('BOARD','WATERCANNON','CANNON_LID')): continue
    t=(v@np.array(q[7:16]).reshape(3,3)+pos)[f].reshape(-1,3); c=(.45,.28,.16) if 'PLANK' in n else (.12,.12,.13) if 'BALL' in n else (.38,.42,.46); tris.append(np.hstack([t,np.zeros_like(t),np.tile(c,(len(t),1))]))
G=np.concatenate(tris).astype('<f4')
def shot(a):
    path,t=a; b=open(path,'rb').read(); k=0; best=None
    while k<len(b):
        T,n=struct.unpack_from('<ii',b,k)
        if best is None or abs(T/60-t)<abs(best[0]-t): best=(T/60,b[k+8:k+8+32*n])
        k+=8+32*n
    w=Path(tempfile.mkdtemp(dir=R/'test/out',prefix='edge_tmp_')); (w/'d.bin').write_bytes(best[1]); G.tofile(w/'d.bin.geo'); (w/'physx_water').mkdir()
    for f in ('PhysXLoader64_original.dll','PhysXCore64.dll','PhysXCooking64.dll','cudart64_30_9.dll'): shutil.copy(R/'test/out'/f,w)
    shutil.copy(R/'dll/out/PhysXLoader64.dll',w); shutil.copy(R/'dll/out/rtest.exe',w)
    r=subprocess.run([str(w/'rtest.exe'),'d.bin','cave','4','o.ppm',*map(str,EYE),*map(str,TO)],cwd=w,capture_output=True,text=True,timeout=100); im=cv2.imread(str(w/'o.ppm')); shutil.rmtree(w,ignore_errors=True)
    if im is None: print(r.stdout[-400:]); im=np.zeros((720,1280,3),np.uint8)
    return cv2.resize(im,(800,450),interpolation=cv2.INTER_AREA)
jobs=[(a.split('=',1)[1],t) for a in sys.argv[2:] for t in at]
with ThreadPoolExecutor(4) as e: P=list(e.map(shot,jobs))
rows=[]
for i,a in enumerate(sys.argv[2:]):
    r=np.hstack(P[i*len(at):(i+1)*len(at)]).copy(); cv2.putText(r,a.split('=',1)[0],(10,30),0,.9,(0,255,255),2); rows.append(r)
cv2.imwrite(sys.argv[1],np.vstack(rows)); print('ok')
