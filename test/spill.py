# test/spill.py <run folder>...: where the Cave 5 tank's drops are, late in a run. Trough path follows the level's own troughs.
import struct, sys, math
P=[(21.81,24.6),(21.81,22.3),(21.75,21.2),(20.9,20.4),(19.86,20.3),(15.4,20.3)]
def off(x,z):
    r=9
    for (a,b),(c,d) in zip(P,P[1:]):
        t=max(0,min(1,((x-a)*(c-a)+(z-b)*(d-b))/((c-a)**2+(d-b)**2))); r=min(r,math.hypot(x-a-t*(c-a),z-b-t*(d-b)))
    return r
for f in sys.argv[1:]:
    d=open(f+'/caveworld5.frames','rb').read(); i=0; fr=[]
    while i<len(d): t,n=struct.unpack_from('<2i',d,i); i+=8; fr.append((t,[struct.unpack_from('<3f',d,i+32*k) for k in range(n)])); i+=32*n
    late=fr[-6:]; N=sum(len(x) for _,x in late) or 1; c={'in trough':0,'over the side':0,'under the trough':0,'past the end':0,'at tank':0}; near={}
    for _,ps in late:
        for x,y,z in ps:
            if x>14 and z<30 and x<26:
                o=off(x,z); fl=-7.26 if z>23.7 else -7.75
                k='at tank' if z>24.75 else 'past the end' if x<15.4 else 'over the side' if o>0.55 else 'under the trough' if y<(-7.42 if z>23.7 else -7.6 if z>22.8 else -8.05) else 'in trough'
                c[k]+=1
                if k in('over the side','under the trough'): q=(round(x),round(z)); near[q]=near.get(q,0)+1
    print(f.split('/')[-1],'drops/frame',N//len(late),{k:f'{100*v/N:.1f}%' for k,v in c.items()},'spill spots',sorted(near.items(),key=lambda a:-a[1])[:4])
