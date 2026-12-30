#!/bin/bash
# test/cloth.sh : HD's ten cloths in HD's own PhysX with each ball (needs test/out/cloths.txt); six at a time; MOD=1 goes through the mod DLL, ROLL=1 rolls the balls across
cd "$(dirname "$0")/.."; d=test/out/t_cloth; rm -rf $d; mkdir -p $d; cp test/out/*.dll dll/out/clothtest.exe dll/out/PhysXLoader64.dll $d/; mkdir -p $d/physx_water; i=0
while read -r l; do i=$((i+1)); echo "$l" > $d/c$i.txt; ( cd $d; timeout 100 ./clothtest.exe c$i.txt > o$i.txt 2>&1; echo "exit $?" >> o$i.txt ) & [ $((i%6)) = 0 ] && wait; done < test/out/cloths.txt; wait; for j in $(seq $i); do cat $d/o$j.txt; done
