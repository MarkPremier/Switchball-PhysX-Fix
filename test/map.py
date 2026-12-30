"""python test/map.py: top view of the start of Cave 5 from the level's real shapes, with the way to the pump -> test/out/map_cave5.svg"""
import struct, xml.etree.ElementTree as ET
from pathlib import Path
P=Path('P:/SteamLibrary/steamapps/common/Switchball/data/bod/common/physic/model')
r=ET.parse('build/caveworld5.vnl').getroot(); g=lambda o,k:[float(o.get(f'{k}_{c}')) for c in 'xyz']
X0,X1,Z0,Z1,K=11.5,27,9.5,30.5,48; W=int((X1-X0)*K); H=int((Z1-Z0)*K); T=lambda x,z:((x-X0)*K,(Z1-z)*K); tris=[]; out=[]
col={'PLATFORM':(120,96,66),'BRIDGE':(140,114,80),'TRENCH':(60,120,185),'PLANK':(176,140,90),'WATERTANK':(150,80,60),'MORPH':(90,190,90),'GENERATOR':(215,180,60),'PUMP':(215,90,205),'BARREL':(110,70,40),'EDGE':(95,78,58)}
for o in r.findall('object'):
    t=o.get('type'); c=next((v for k,v in col.items() if t.startswith(k)),None); f=P/f'rm_{t.lower()}.phm'
    if not c or not f.exists() or not -13<g(o,'pos')[1]<-3: continue
    b=f.read_bytes(); ni,nv=struct.unpack_from('<II',b,42); v=[struct.unpack_from('<3f',b,50+12*i) for i in range(nv)]; ix=struct.unpack_from(f'<{ni}H',b,50+12*nv)
    R,U,Fw,Q=(g(o,k) for k in('right','up','forward','pos')); w=[[Q[i]+p[0]*R[i]+p[1]*U[i]+p[2]*Fw[i] for i in range(3)] for p in v]
    if o.get('id')=='1190': c=(70,225,255)
    for i in range(0,ni-2,3): a=[w[j] for j in ix[i:i+3]]; tris.append((sum(p[1] for p in a)/3,a,c))
for y,a,c in sorted(tris,key=lambda t:t[0]):
    s=max(.55,min(1.15,1+(y+7)*.12)); q='#%02x%02x%02x'%tuple(min(255,int(k*s)) for k in c); out.append('<polygon points="%s" fill="%s" stroke="%s" stroke-width=".6"/>'%(' '.join('%.1f,%.1f'%T(p[0],p[2]) for p in a),q,q))
way=[(16.34,18.81),(17.4,17.9),(18.43,18.0),(18.43,20.3),(20.9,20.4),(21.75,21.4),(21.81,24.2),(23.3,24.6),(24.9,25.0),(24.9,28.4),(19.2,28.4),(17.9,26.1)]
line=lambda ps,x='':'<polyline points="%s" fill="none" stroke="#ffee40" stroke-width="6" stroke-linejoin="round" %s/>'%(' '.join('%.1f,%.1f'%T(*p) for p in ps),x)
out+=[line(way),line([(17.9,26.1),(14.4,26.05)],'stroke-dasharray="4 12" stroke-linecap="round"')]
def lab(x,z,s,lx,lz,c='#fff'):
    (a,b),(e,f)=T(x,z),T(lx,lz); w=len(s)*11.5+18; out.append(f'<line x1="{a:.0f}" y1="{b:.0f}" x2="{e:.0f}" y2="{f:.0f}" stroke="{c}" stroke-width="2"/><circle cx="{a:.0f}" cy="{b:.0f}" r="5" fill="{c}"/><rect x="{e-w/2:.0f}" y="{f-17:.0f}" width="{w:.0f}" height="34" rx="6" fill="#000" stroke="{c}"/><text x="{e:.0f}" y="{f+7:.0f}" text-anchor="middle" fill="{c}" font-family="Segoe UI" font-weight="600" font-size="20">{s}</text>')
lab(16.34,18.81,'1 Airball changer',14.0,16.4,'#46e1ff'); lab(18.43,18.3,'2 Ramp',15.2,14.6); lab(21.81,22.6,'3 Up the empty trough',24.2,21.6); lab(17.85,26.08,'4 Pump',16.6,28.6); lab(14.3,26.0,'5 Float across',13.6,23.6); lab(20.34,18.81,'Powerball changer',23.0,15.0); lab(21.9,19.13,'Jump power-up',24.9,17.6); lab(21.8,25.6,'Tank',21.8,29.6); lab(18.44,13.4,'You arrive here',18.44,10.4)
Path('test/out/map_cave5.svg').write_text(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}"><rect width="100%" height="100%" fill="#181c24"/>{"".join(out)}</svg>'); print(W,H)
