#!/bin/bash
# test/crate.sh <tag> : Cloud World 5 solved the way a player does it: the large crate stands in the fixed cannon's jet. Two places for the crate, with PhysX as it is and with PhysX letting water through everything fixed there
# (LEAK, as happens in the game). crate.py then tells where the water gets out. DLL=<file>, T=<seconds>
cd "$(dirname "$0")/.."
one() { d=test/out/t_crate_$1_$2; rm -rf $d; mkdir -p $d/physx_water/levels; for f in test/out/*.dll test/out/cloudworld5.scene dll/out/harness.exe; do ln -f $f $d/ 2>/dev/null || cp $f $d/; done; rm -f $d/PhysXLoader64.dll; cp ${DLL:-dll/out/PhysXLoader64.dll} $d/PhysXLoader64.dll; cp build/cloudworld5.water.txt $d/physx_water/cloudworld5.txt; cp build/cloudworld5.vnl $d/physx_water/levels/; for q in $SET; do echo $q; done > $d/physx_water/settings.ini; echo x > $d/cloudworld5.vnl; echo x > $d/menu.vnl
  ( cd $d; if [ -n "$6" ]; then export LEAK="-64 -57 66 78"; fi; CRATEAT="WOODCRATE_LARGE $3 -24.62 $4 $5" EVERY=${EVERY:-2} FPS=120 timeout 100 ./harness.exe cloudworld5 ${T:-9} 0 > run.txt 2>&1; echo "exit $?" >> run.txt ); }
# CASES="name|crate x|crate z|crate turn|leak" ...; KNOCK="yaw lift" turns the barrel first
C=(${CASES:-"mid|-59.5|71.94|0|" "side|-59.5|71.45|0|" "midleak|-59.5|71.94|0|y" "sideleak|-59.5|71.45|0|y"}); [ -n "$CASES" ] || C=("mid|-59.5|71.94|0|" "side|-59.5|71.45|0|" "midleak|-59.5|71.94|0|y" "sideleak|-59.5|71.45|0|y")
for c in "${C[@]}"; do IFS='|' read n x z a l <<< "$c"; one $1 $n "$x" "$z" "$a" "$l" & done; wait
for c in "${C[@]}"; do n=${c%%|*}; python test/crate.py test/out/t_crate_$1_$n > test/out/t_crate_$1_$n/result.txt & done; wait; for c in "${C[@]}"; do n=${c%%|*}; if [ -n "$MAP" ]; then cat test/out/t_crate_$1_$n/result.txt; else head -1 test/out/t_crate_$1_$n/result.txt; fi; grep -E "crash|exit [1-9]|average" test/out/t_crate_$1_$n/run.txt | cut -c1-120; done
