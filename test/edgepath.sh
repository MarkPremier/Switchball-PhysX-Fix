#!/bin/bash
# test/edgepath.sh <tag> "<seconds lift yaw fire; ...>" <seconds> [settings...] : a player at the cave cannon who aims, sprays and stops. Shows each half second where the water is.
cd "$(dirname "$0")/.."; d=test/out/t_path_$1; p="1637; $2"; secs=$3; shift 3; rm -rf "$d"; mkdir -p $d/physx_water
for f in test/out/*.dll test/out/caveworld5.scene dll/out/harness.exe; do ln -f $f $d/ 2>/dev/null || cp $f $d/; done; rm -f $d/PhysXLoader64.dll; cp ${DLL:-dll/out/PhysXLoader64.dll} $d/PhysXLoader64.dll; cp build/caveworld5.water.txt $d/physx_water/caveworld5.txt; mkdir -p $d/physx_water/levels; cp build/caveworld5.vnl $d/physx_water/levels/
{ for a; do echo "$a"; done; } > $d/physx_water/settings.ini; echo x > $d/caveworld5.vnl; echo x > $d/menu.vnl
( cd $d; EVERY=${EVERY:-30} FPS=120 PATH5="$p" timeout 200 ./harness.exe caveworld5 $secs $PUSH > run.txt 2>&1; echo "exit $?" >> run.txt ); grep -E "ms average|steps over|exit" $d/run.txt
python test/edgepath.py $d/caveworld5.frames
