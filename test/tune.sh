#!/bin/bash
# test/tune.sh "name key=value key=value" ...: Cave 5 with other water settings, side by side at the game's step size
cd "$(dirname "$0")/.."
one() { set -- $1; n=$1; shift; d=test/out/t_$n; rm -rf $d; mkdir -p $d/physx_water; cp test/out/*.dll test/out/caveworld5.scene $d/; cp dll/out/PhysXLoader64.dll dll/out/harness.exe $d/; cp build/caveworld5.water.txt $d/physx_water/caveworld5.txt; for a; do echo "$a"; done > $d/physx_water/settings.ini; echo x > $d/caveworld5.vnl; echo x > $d/menu.vnl; ( cd $d; timeout 110 ./harness.exe caveworld5 ${T:-20} 0 > run.txt 2>&1; echo "exit $?" >> run.txt ); }
for a; do one "$a" & done; wait
for a; do set -- $a; python test/spill.py test/out/t_$1; echo "   [$*] $(grep -E 'average|exit' test/out/t_$1/run.txt | tr '\n' ' ')"; done
