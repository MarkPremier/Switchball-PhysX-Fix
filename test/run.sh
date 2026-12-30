#!/bin/bash
# test/run.sh <seconds> <push 0|1> [levels...]: one folder per level so the logs stay apart, all levels at once
cd "$(dirname "$0")/out"; s=$1; p=$2; shift 2; L=${*:-caveworld5 cloudworld5 iceworld6 lavaworld4}
for l in $L; do ( mkdir -p run_$l/physx_water; cd run_$l; cp -u ../*.dll ../$l.scene .; cp ../../../dll/out/PhysXLoader64.dll ../../../dll/out/harness.exe .; cp ../../../build/$l.water.txt physx_water/$l.txt; [ -f ../settings.ini ] && cp ../settings.ini physx_water/; echo x > $l.vnl; echo x > menu.vnl
  timeout 300 ./harness.exe $l $s $p > run.txt 2>&1; echo "exit $?" >> run.txt ) & done; wait
for l in $L; do echo "=== $l"; cat run_$l/run.txt; grep -vE 'PhysX SDK|scene .* made|host is' run_$l/physx_water/log.txt | cut -c13- | head -${N:-40}; done
