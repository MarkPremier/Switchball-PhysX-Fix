#!/bin/bash
# test/rip.sh [name] ["setting=value ..."] : every cloth, every ball, rolled across through the mod DLL with HD's own buffers; six at a time; dumps the Metalball's rips. RIP=0 turns the rip off
cd "$(dirname "$0")/.."; d=test/out/t_rip$1; mkdir -p $d/physx_water; printf "%s\n" $2 | tr " " "\n" > $d/physx_water/settings.ini; rm -f $d/*.txt $d/*.bin; cp test/out/*.dll dll/out/clothtest.exe dll/out/PhysXLoader64.dll $d/; i=0
while read -r l; do i=$((i+1)); echo "$l" > $d/c$i.txt; ( cd $d; DUMP=d$i HDBUF=1 WHERE= ROLL=1 MOD=1 timeout 90 ./clothtest.exe c$i.txt > o$i.txt 2>&1; echo "exit $?" >> o$i.txt ) & [ $((i%6)) = 0 ] && wait; done < test/out/cloths.txt; wait; for j in $(seq $i); do cat $d/o$j.txt; done
