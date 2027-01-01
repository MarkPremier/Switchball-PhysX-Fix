"""python test/shadows.py [back] : objects near the ball whose shadow HD leaves out because its shadow camera starts too close (20 units from the ball towards the sun)"""
import sys,struct,re,xml.etree.ElementTree as ET
from pathlib import Path
R=Path(__file__).resolve().parent.parent; sys.path.insert(0,str(R)); import swport as S
import numpy as np
back=float(sys.argv[1]) if len(sys.argv)>1 and sys.argv[1]!="walk" else 20.
SUN=dict(sky=(-.5,-.6,.63),ice=(-.55,-.66,-.52),cave=(.21,-.47,-.86),cloud=(-.47,-.5,-.72),lava=(.45,-.51,.72))
P=S.HD/"data/bod/common/physic/model"; rad={}
def radius(t):
    if t not in rad:
        f=P/f"rm_{t.lower()}.phm"; rad[t]=0.
        if f.exists():
            d=f.read_bytes(); ni,nv=struct.unpack_from("<II",d,42); v=np.frombuffer(d,"<f4",3*nv,50).reshape(-1,3); rad[t]=float(np.linalg.norm(v,axis=1).max()) if nv else 0.
    return rad[t]
def load(f):
    out=[]; sp=[]
    def add(o,par):
        t=o.get("type"); r,u,w=(S.vec(o,k) for k in ("right","up","forward")); p=S.vec(o,"pos")
        if par is not None: r,u,w=(S.turn(par,v) for v in (r,u,w)); p=S.world(par,o)
        if radius(t)>.3: out.append((*p,radius(t)))
        if t=="PLAYER_SPAWNPOINT": sp.append((int(S.par(o).get("order_number",0)),p))
        q=ET.Element("object",dict(type=t))
        for k,v in zip(("right","up","forward","pos"),(r,u,w,p)):
            for a,x in zip("xyz",v): q.set(f"{k}_{a}",repr(x))
        for c in o.findall("object"): add(c,q)
    for o in ET.parse(f).getroot().findall("object"): add(o,None)
    sp.sort(); return np.array(out),np.array([p for _,p in sp])
def measure(f,world):
    o,sp=load(f); d=np.array(SUN[world]); d/=np.linalg.norm(d); u=np.cross(d,(0,1,0)); u/=np.linalg.norm(u); v=np.cross(u,d); miss=[]; pops=0; last=None
    for a,b in zip(sp[:-1],sp[1:]):
        for t in np.linspace(0,1,60,endpoint=False):
            q=o[:,:3]-(a+(b-a)*t); near=(abs(q@u)<20)&(abs(q@v)<20); gone=near&(q@d+o[:,3]<-(back-1)); miss.append(gone.sum())
            if last is not None: pops+=int((gone!=last)[near].sum())
            last=gone
    return len(o),len(sp),np.mean(miss),max(miss),pops
if __name__=="__main__":
    if sys.argv[1:2]==["walk"]:      # the PhysX levels as input for shadowtest.exe
        for w in SUN:
            for f in [*(S.HD/"physx_water/levels").glob(w+"world?.vnl"),*(S.HD/"data/bod/common/script/level").glob(w+"world?.vnl")]: o,sp=load(f); (Path(sys.argv[2])/(("" if "physx_water" in str(f) else "hd_")+f.stem+".walk")).write_text("%g %g %g\n"%SUN[w]+"".join("b %g %g %g\n"%tuple(p) for p in sp)+"".join("o %g %g %g %g\n"%tuple(x) for x in o))
        sys.exit()
    L=S.HD/"data/bod/common/script/level"; B=S.HD/"physx_water/levels"
    print("level          objects  missing on average  worst  times one pops")
    for w in SUN:
        for f in sorted(L.glob(w+"world?.vnl"))+sorted(B.glob(w+"world?.vnl")):
            r=measure(f,w); print(f"{f.stem+(' PhysX' if f.parent==B else ''):18}{r[0]:5}{r[2]:14.1f}{r[3]:13}{r[4]:12}")
