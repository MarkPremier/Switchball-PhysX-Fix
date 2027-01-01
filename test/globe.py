"""python test/globe.py : HD's own glass shaders, compiled the way the game does it. At a PhysX level's water cannon they must leave no trace (the mod draws that bowl itself), three units away they must draw exactly what HD draws."""
import sys,subprocess,os,shutil,numpy as np
from concurrent.futures import ThreadPoolExecutor
GAME='P:/SteamLibrary/steamapps/common/Switchball/'; R=GAME+'data/bod/'; B=np.array([50.5275,10.9565,17.5074])
def run(away):
    d=os.path.abspath('test/out/t_globe'+('_'+'_'.join('%.3f'%x for x in away) if away else '')); shutil.rmtree(d,ignore_errors=True); m=d+'/data/bod/common/render/model'; os.makedirs(m); os.makedirs(d+'/physx_water'); shutil.copy('build/iceworld6.water.txt',d+'/physx_water/iceworld6.txt'); tank=R+'common/render/model/rm_watercannon_tank_hd.aem'; shutil.copy(tank,m); shutil.copy(R+'common/render/model/rm_watertank_hd.aem',m); [shutil.copy(R+f'common/render/model/rm_pipe_glass{x}_hd.aem',m) for x in ('','_start','_bend_short')]
    for f in os.listdir('test/out'):
        if f.endswith('.dll'): shutil.copy('test/out/'+f,d)
    shutil.copy('dll/out/PhysXLoader64.dll',d); shutil.copy('dll/out/globetest.exe',d); W,H=480,360; raw=np.tile(np.array([.3,.25,.5,0],'<f4'),(H,W,1)); open(d+'/back.raw','wb').write(np.array([W,H],'<i4').tobytes()+raw.tobytes()); o=np.array(away or (0,0,0),float)
    env=dict(os.environ); env.update(AWAY=' '.join(map(str,o))) if away else env.pop('AWAY',0)
    r=subprocess.run([d+'/globetest.exe',GAME+'switchball.exe',tank,R+'ice_world/render/texture/d_refl.dds',d+'/back.raw',*map(str,B+o+[0,2.9,3.0]),*map(str,B+o+[0,.47,0]),'14',d+'/x','0','ice'],cwd=d,capture_output=True,text=True,env=env,timeout=60)
    hd,mod=[np.fromfile(f'{d}/x_{k}.raw','<f4').reshape(H,W,4) for k in ('hd','mod')]; return r,np.abs(hd-raw).max(2)>1e-4,np.abs(mod-raw).max(),np.abs(mod-hd).max()
T=np.array([23.63,7.33,21])-[50.5275,11.4265,17.5874]      # the level's water tank
P=[[float(x) for x in l.split()[2:5]] for l in open('build/iceworld6.water.txt') if l.startswith('tube ')]; P=[np.array(p)-[50.5275,11.4265,17.5874] for p in P]      # its glass tubes
with ThreadPoolExecutor(3) as e: at=list(e.map(run,[tuple(p) for p in P])); beside=list(e.map(run,[tuple(p-[.005,0,0]) for p in P]))      # the second: where a regular level could have one
with ThreadPoolExecutor(3) as e: (r,seen,left,_),(r2,seen2,_,diff),(r3,seen3,left3,_)=e.map(run,(None,(3.,0,0),tuple(T)))
log=open('test/out/t_globe/physx_water/log.txt').read(); bad=r.returncode or r2.returncode or r3.returncode; print(r.stdout.strip()[-1800:])
for ok,w in ((seen.mean()>.1,'HD draws its glass over %.0f%% of the picture'%(seen.mean()*100)),(left==0,'at the PhysX cannon nothing of it is left, outline included'),(seen3.mean()>.1 and left3==0,'nor at the water tank'),('dome: 714 corners, 1 water tanks' in log,'the dome and its place are read'),(len(P)==3 and all(q[0].returncode==0 and q[1].mean()>.1 and q[2]==0 for q in at),'nor at the three glass tubes'),(all(q[0].returncode==0 and q[1].mean()>.1 and q[3]==0 for q in beside),'a tube 0.005 away, as in the regular levels, is exactly as HD draws it'),(seen2.mean()>.1 and diff==0,'a bowl anywhere else is exactly as HD draws it')): print('ok ' if ok else 'BAD',w); bad=bad or not ok
sys.exit(1 if bad else 0)
