#!/bin/bash
# test/aim.sh lift... : Lava 4, water cannon aimed at its wheel's blades (as the player would) and lifted by so many degrees; 10 to 13 turns it. AT="x y z" aims elsewhere
cd "$(dirname "$0")/.."
one() { d=test/out/t_aim$1; rm -rf $d; mkdir -p $d/physx_water; cp test/out/*.dll test/out/lavaworld4.scene dll/out/harness.exe $d/; cp dll/out/PhysXLoader64.dll $d/; cp build/lavaworld4.water.txt $d/physx_water/lavaworld4.txt; echo forceCannon=1 > $d/physx_water/settings.ini; echo x > $d/lavaworld4.vnl; echo x > $d/menu.vnl; ( cd $d; AIM="${AT:--22.45 13.2 -27.6} $1" MESHTAP=1 timeout 60 ./harness.exe lavaworld4 14 0 > run.txt 2>&1; echo "exit $?" >> run.txt ); }
for p; do one $p & done; wait
for p; do echo "lift $p: $(grep -hE 'turned|exit' test/out/t_aim$p/run.txt | tr '\n' ' ') $(grep -E 'wheel 1686' test/out/t_aim$p/physx_water/log.txt | cut -c13- | tr '\n' ';') $(grep -E '1940: ' test/out/t_aim$p/physx_water/log.txt | tail -1 | cut -c13-)"
python - test/out/t_aim$p/lavaworld4.frames <<'P'
import struct,sys,numpy as np
b=open(sys.argv[1],'rb').read(); k=0
while k<len(b): t,n=struct.unpack_from('<ii',b,k); a=np.frombuffer(b,'<f4',n*8,k+8).reshape(-1,8); k+=8+32*n
a=a[(a[:,1]>10)&(a[:,2]<-19)]; print('   jet passes',[tuple(float(x) for x in np.round(q[:,:3].mean(0),1)) for z in np.arange(-21.5,-28.4,-1) for q in [a[(a[:,2]<z)&(a[:,2]>z-.6)]] if len(q)])
P
done
