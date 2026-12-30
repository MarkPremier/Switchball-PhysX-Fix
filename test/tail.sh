#!/bin/bash
# test/tail.sh "name key=value ..." : Cave 5, the tap is shut after 10 s; when the tail of the water leaves each part of the trough (2007 video D9pwdowRZuc: first straight empty ~48.3 s, tunnel mouth ~49.5 s)  The original times are read off glitter in a video, so they are rough.
cd "$(dirname "$0")/.."; l=caveworld5
one() { d=test/out/tail_$1; shift; rm -rf $d; mkdir -p $d/physx_water; cp test/out/*.dll test/out/$l.scene dll/out/PhysXLoader64.dll dll/out/harness.exe $d/; cp build/$l.water.txt $d/physx_water/$l.txt; for a; do echo "$a"; done > $d/physx_water/settings.ini; echo x > $d/$l.vnl; echo x > $d/menu.vnl; ( cd $d; env SHUT=1 PUSHAT=10 EVERY=6 MESHTAP=1 timeout 100 ./harness.exe $l 20 1 > run.txt 2>&1; echo "exit $?" >> run.txt ); }
for a; do one $a & done; wait
for a; do set -- $a; d=test/out/tail_$1; echo "== $a: $(tail -1 $d/run.txt) $(grep -E 'water o(n|ff)' $d/physx_water/log.txt | grep 1318 | cut -c1-60 | tr '\n' ';')"; python - $d/$l.frames <<'P'
import struct,sys,numpy as np
b=open(sys.argv[1],'rb').read(); i=0; T=[]; N=[]
Z={'before z23.4 (lamps)':lambda a:(a[:,2]>23.4)&(a[:,2]<24.6),'first straight (z 22.2-23.4)':lambda a:(a[:,2]>22.2)&(a[:,2]<=23.4),'bend':lambda a:(a[:,2]<=22.2)&(a[:,2]>20.0)&(a[:,0]>20.9),'bend to tunnel (x 20.4-20.9)':lambda a:(a[:,0]<=20.9)&(a[:,0]>20.4)&(a[:,2]<21.2),'x 19.4-20.4':lambda a:(a[:,0]<=20.4)&(a[:,0]>19.4)&(a[:,2]<21.2),'between lamps (x 17.3-19.4)':lambda a:(a[:,0]<=19.4)&(a[:,0]>17.28)&(a[:,2]<21.2)}
while i<len(b): t,n=struct.unpack_from('<ii',b,i); a=np.frombuffer(b,'<f4',n*8,i+8).reshape(-1,8); i+=8+32*n; a=a[(a[:,1]>-8.2)&(a[:,1]<-5.4)]; T.append(t/60); N.append([f(a).sum() for f in Z.values()])
T=np.array(T); N=np.array(N,float)
for k,z in enumerate(Z):
    full=N[(T>7)&(T<10),k].mean(); g=lambda q: next((T[j] for j in range(len(T)) if T[j]>10 and (N[j:,k]<=q*full).all()),float('nan')); print(f'  {z:30s} {full:6.0f} drops; down to half at {g(.5):5.2f} s, a tenth {g(.1):5.2f} s, 2% {g(.02):5.2f} s')
P
done
