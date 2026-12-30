#!/bin/bash
# test/respawn.sh name [dll] : a lost ball after 12.05/12.3 s (the game makes the water parts anew), then the lever is pushed shut at 15 s. Lever, glass tank and wheel must be found again and still work.
cd "$(dirname "$0")/.."; dll=${2:-dll/out/PhysXLoader64.dll}
one() { l=$2 at=$3 shutat=$4; d=test/out/re_$1_${l}_${at}_$shutat; rm -rf $d; mkdir -p $d/physx_water; cp test/out/*.dll test/out/$l.scene dll/out/harness.exe $d/; cp $dll $d/PhysXLoader64.dll; cp build/$l.water.txt $d/physx_water/$l.txt; echo x > $d/$l.vnl; echo x > $d/menu.vnl; ( cd $d; env $([ $l = caveworld5 ] && echo SHUT=1) PUSHAT=$shutat RESPAWN=$at EVERY=6 MESHTAP=1 timeout 100 ./harness.exe $l $([ $l = caveworld5 ] && echo 20 || echo 32) 1 > run.txt 2>&1; echo "exit $?" >> run.txt ); }
C="caveworld5,12.05,15 caveworld5,12.3,15 caveworld5,15,11 iceworld6,12.05,15"
for c in $C; do one $1 ${c//,/ } "$dll" & done; wait
for c in $C; do set -- $1 ${c//,/ }; d=test/out/re_$1_$2_$3_$4; echo "== $1 $2: respawn at $3 s, lever pushed at $4 s: $(tail -1 $d/run.txt), $(grep respawn: $d/run.txt)"; grep -E "found (tap|cannon glass|cannon barrel|wheel|gear)|slider|joint|water o(n|ff)|wheel .*(turning|still)|MISSING|touched|told" $d/physx_water/log.txt | cut -c1-130; done
