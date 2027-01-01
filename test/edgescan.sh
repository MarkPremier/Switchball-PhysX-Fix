#!/bin/bash
# test/edgescan.sh <tag> [settings...] : the cave cannon held at many angles against the wooden edge in front of it. LIFTS, YAWS, DLL
cd "$(dirname "$0")/.."; tag=$1; shift; rm -rf test/out/t_scan_$tag; n=0
for l in ${LIFTS:-7 9 11 13 15 18 22}; do for y in ${YAWS:--8 -4 0 4 8}; do d=test/out/t_scan_$tag/${l}_$y; mkdir -p $d/physx_water; for f in test/out/*.dll test/out/caveworld5.scene dll/out/harness.exe; do ln -f $f $d/ 2>/dev/null || cp $f $d/; done; rm -f $d/PhysXLoader64.dll; cp ${DLL:-dll/out/PhysXLoader64.dll} $d/PhysXLoader64.dll; cp build/caveworld5.water.txt $d/physx_water/caveworld5.txt; mkdir -p $d/physx_water/levels; cp build/caveworld5.vnl $d/physx_water/levels/
  { echo forceCannon=1; echo tankRate=1; for a; do echo "$a"; done; } > $d/physx_water/settings.ini; echo x > $d/caveworld5.vnl; echo x > $d/menu.vnl
  ( cd $d; EVERY=6 FPS=120 SWEEP="$l $y $y 1" timeout 60 ./harness.exe caveworld5 ${SECS:-5} 0 > run.txt 2>&1; echo "exit $?" >> run.txt ) & n=$((n+1)); [ $((n%12)) = 0 ] && wait; done; done; wait
python test/edgescan.py test/out/t_scan_$tag
