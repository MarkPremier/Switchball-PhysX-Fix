#!/bin/bash
# test/cases.sh: the tap in every state, all at once (name level seconds push env...)
cd "$(dirname "$0")/.."
one() { n=$1 l=$2 t=$3 p=$4; shift 4; d=test/out/q_$n; mkdir -p $d/physx_water; cp test/out/*.dll test/out/$l.scene $d/; cp dll/out/PhysXLoader64.dll dll/out/harness.exe $d/; cp build/$l.water.txt $d/physx_water/$l.txt; echo x > $d/$l.vnl; echo x > $d/menu.vnl; ( cd $d; env "$@" timeout 100 ./harness.exe $l $t $p > run.txt 2>&1; echo "exit $?" >> run.txt ); }
one cave_shut caveworld5 8 1 MESHTAP=1 SHUT=1 SOFT=1 & one ice_open iceworld6 8 1 MESHTAP=1 SOFT=1 & one cloud cloudworld5 8 1 MESHTAP=1 & one lava lavaworld4 8 1 MESHTAP=1 & one cave_notap caveworld5 8 1 NOTANK=1 SHUT=1 & one ice_notap iceworld6 8 1 NOTANK=1 & wait
for x in cave_shut ice_open cloud lava cave_notap ice_notap; do echo "== $x"; grep -E 'exit|average|clean|refused' test/out/q_$x/run.txt | tr '\n' ';'; echo; grep -vE 'PhysX (message|SDK)|found|near|host is' test/out/q_$x/physx_water/log.txt | cut -c13- | head -${N:-26}; done; rm -rf test/out/q_*
