#!/bin/bash
# test/bonus_test.sh : the bonus level patches on the real switchball.exe (mapped, never run)
cd "$(dirname "$0")/.."; d=test/out/t_bonus; rm -rf $d; mkdir -p $d/physx_water/levels $d/a; cp test/out/*.dll $d/; cp dll/out/PhysXLoader64.dll dll/out/bonustest.exe $d/
for l in caveworld5 cloudworld5 iceworld6 lavaworld4; do printf HD > $d/a/$l.vnl; printf "PhysX $l" > $d/physx_water/levels/$l.vnl; done; printf HD > $d/a/menu.vnl; cp build/cloudworld5.vnl $d/real.vnl; cp build/lavaworld4.vnl $d/real4.vnl
( cd $d; ./bonustest.exe "P:/SteamLibrary/steamapps/common/Switchball/switchball.exe" > run.txt 2>&1; echo "exit $?" >> run.txt ); [ -n "$V" ] && cat $d/run.txt || { grep -E 'BAD|not loaded' $d/run.txt; echo "$(grep -c '^ok' $d/run.txt) ok"; tail -2 $d/run.txt; }; grep -i bonus $d/physx_water/log.txt | cut -c13- | sort | uniq -c
