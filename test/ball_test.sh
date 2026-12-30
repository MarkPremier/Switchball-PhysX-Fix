#!/bin/bash
# test/ball_test.sh : the "Ball Physics" row on HD's four balls in every world, in HD's own PhysX
cd "$(dirname "$0")/.."; d=test/out/t_ball; rm -rf $d; mkdir -p $d/physx_water $d/a; cp test/out/*.dll $d/; cp dll/out/PhysXLoader64.dll dll/out/balltest.exe $d/
for l in skyworld2 iceworld3 caveworld5 cloudworld1 lavaworld6 race1 coop3 menu skyworld22; do printf HD > $d/a/$l.vnl; done
( cd $d; timeout 120 ./balltest.exe > run.txt 2>&1; echo "exit $?" >> run.txt ); [ -n "$V" ] && cat $d/run.txt || { grep BAD $d/run.txt; grep apart $d/run.txt; tail -2 $d/run.txt; }
