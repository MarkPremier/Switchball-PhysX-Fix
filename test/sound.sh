#!/bin/bash
# test/sound.sh [volume]: the water sounds in all four levels, taps opened and cannons on; 0.001 is too quiet to hear
cd "$(dirname "$0")/.."; L="caveworld5 cloudworld5 iceworld6 lavaworld4"
one() { l=$1; d=test/out/s_$l; rm -rf $d; mkdir -p $d/physx_water; cp test/out/*.dll test/out/$l.scene $d/; cp dll/out/PhysXLoader64.dll dll/out/harness.exe $d/; cp build/$l.water.txt $d/physx_water/$l.txt; cp build/*.wav $d/physx_water/; echo forceCannon=1 > $d/physx_water/settings.ini; echo x > $d/$l.vnl; echo x > $d/menu.vnl; ( cd $d; SOUND=$V MESHTAP=1 timeout 110 ./harness.exe $l 14 1 > run.txt 2>&1; echo "exit $?" >> run.txt ); }
V=${1:-0.001}; for l in $L; do one $l & done; wait
for l in $L; do echo "== $l"; grep -E '^sound|exit|clean|average' test/out/s_$l/run.txt; grep -iE 'sound' test/out/s_$l/physx_water/log.txt | cut -c13-; done; rm -rf test/out/s_*
