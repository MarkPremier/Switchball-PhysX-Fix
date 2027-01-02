#!/bin/bash
# test/planks.sh "name settings..." ... : Cave 5's trough water on the three planks at its end: how much lands, spreads, drips through the gaps or runs off
cd "$(dirname "$0")/.."
one() { n=$1; shift; d=test/out/t_plank_$n; rm -rf $d; mkdir -p $d/physx_water; cp test/out/*.dll test/out/caveworld5.scene dll/out/harness.exe $d/; cp ${DLL:-dll/out/PhysXLoader64.dll} $d/PhysXLoader64.dll; cp build/caveworld5.water.txt $d/physx_water/; mv $d/physx_water/caveworld5.water.txt $d/physx_water/caveworld5.txt; for a; do echo "$a"; done > $d/physx_water/settings.ini; mkdir -p $d/physx_water/levels; cp build/caveworld5.vnl $d/physx_water/levels/; echo x > $d/caveworld5.vnl; echo x > $d/menu.vnl
  ( cd $d; EVERY=3 MESHTAP=1 timeout 100 ./harness.exe caveworld5 ${SECS:-22} 0 > run.txt 2>&1; echo "exit $?" >> run.txt ); }
for a; do one $a & done; wait
for a; do set -- $a; echo "== $a"; python test/planks.py test/out/t_plank_$1/caveworld5.frames; grep -E "average|exit" test/out/t_plank_$1/run.txt | tr '\n' ' '; grep "lands on" test/out/t_plank_$1/physx_water/log.txt | cut -c13-; echo; done
