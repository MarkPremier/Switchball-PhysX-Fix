#!/bin/bash
# test/jet.sh "name settings... | HOLD=.. SWEEP=.." ... : Ice 6's water cannon swept over the crates on the rails; width of the jet along its way and how long the crates stay
cd "$(dirname "$0")/.."
one() { n=$1; shift; d=test/out/t_jet_$n; rm -rf $d; mkdir -p $d/physx_water; cp test/out/*.dll test/out/iceworld6.scene dll/out/harness.exe $d/; cp ${DLL:-dll/out/PhysXLoader64.dll} $d/PhysXLoader64.dll; cp build/iceworld6.water.txt $d/physx_water/iceworld6.txt; echo forceCannon=1 > $d/physx_water/settings.ini; mkdir -p $d/physx_water/levels; cp build/iceworld6.vnl $d/physx_water/levels/; echo x > $d/iceworld6.vnl; echo x > $d/menu.vnl
  E=(FPS=120); for a; do case $a in [A-Z]*) E+=("$a");; *) echo "$a" >> $d/physx_water/settings.ini;; esac; done; ( cd $d; env EVERY=6 "${E[@]}" timeout 90 ./harness.exe iceworld6 ${SECS:-9} 0 > run.txt 2>&1; echo "exit $?" >> run.txt ); }
for a; do IFS='|' read -ra p <<< "$a"; one "${p[@]}" & done; wait
for a; do IFS='|' read -ra p <<< "$a"; d=test/out/t_jet_${p[0]}; echo "== $a"; python test/jet.py $d/iceworld6.frames; grep crates: $d/run.txt | awk '{print $2"s:"$4}' | tr '\n' ' '; echo; grep -E "exit|hit moving" -h $d/run.txt $d/physx_water/log.txt | tail -2; done
