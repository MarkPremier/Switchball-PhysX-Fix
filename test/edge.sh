#!/bin/bash
# test/edge.sh "name settings... | LIFT=.. TURN=.." ... : Cave 5's second water cannon held against the wooden edge in front of it; where its drops go
cd "$(dirname "$0")/.."
one() { n=$1; shift; d=test/out/t_edge_$n; mkdir -p $d/physx_water; cp test/out/*.dll test/out/caveworld5.scene dll/out/harness.exe $d/; cp ${DLL:-dll/out/PhysXLoader64.dll} $d/PhysXLoader64.dll; cp build/caveworld5.water.txt $d/physx_water/caveworld5.txt; echo forceCannon=1 > $d/physx_water/settings.ini; mkdir -p $d/physx_water/levels; cp build/caveworld5.vnl $d/physx_water/levels/; echo x > $d/caveworld5.vnl; echo x > $d/menu.vnl
  E=(FPS=120); for a; do case $a in [A-Z]*) E+=("$a");; *) echo "$a" >> $d/physx_water/settings.ini;; esac; done; ( cd $d; env EVERY=3 "${E[@]}" timeout 90 ./harness.exe caveworld5 ${SECS:-5} 0 > run.txt 2>&1; echo "exit $?" >> run.txt ); }
for a; do IFS='|' read -ra p <<< "$a"; one "${p[@]}" & done; wait
for a; do IFS='|' read -ra p <<< "$a"; echo "== $a"; python test/edge.py test/out/t_edge_${p[0]}/caveworld5.frames; tail -1 test/out/t_edge_${p[0]}/run.txt; done
