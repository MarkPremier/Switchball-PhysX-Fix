#!/bin/bash
# test/shadow_test.sh : the shadow patch on the real switchball.exe (mapped, never run), walking through every PhysX level and every level of HD itself (hd_...); SHORT=1 prints one line each
cd "$(dirname "$0")/.."; d=test/out/t_shadow; rm -rf $d; mkdir -p $d/physx_water; cp test/out/*.dll $d/; cp dll/out/PhysXLoader64.dll dll/out/shadowtest.exe $d/; r=0; python test/shadows.py walk $d || exit 1; A=${*:-$(cd $d; ls *.walk | sed "s/.walk//")}
n=0; for l in $A; do n=$((n+1)); [ $((n%12)) = 0 ] && wait; ( cd $d; ./shadowtest.exe "P:/SteamLibrary/steamapps/common/Switchball/switchball.exe" $l.walk > $l.txt 2>&1; echo "exit $?" >> $l.txt ) & done; wait
for l in $A; do echo "-- $l"; if [ -n "$SHORT" ]; then grep -E 'pops|BAD|^exit' $d/$l.txt | sed 's/, [0-9]* at worst//' | tr '\n' ' '; else grep -vE '^ok' $d/$l.txt; fi; echo "$(grep -c '^ok' $d/$l.txt) ok"; grep -q "^exit 0" $d/$l.txt || r=1; done; grep -i shadow $d/physx_water/log.txt | cut -c13- | sort | uniq -c; exit $r
