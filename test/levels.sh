#!/bin/bash
# test/levels.sh "name key=value ...": all four levels at the game's step size, cannons forced on, plus the Airball against the current
cd "$(dirname "$0")/.."; sets=("$@")
one() { d=test/out/t_$1; l=$2; t=$3; shift 3; rm -rf $d; mkdir -p $d/physx_water; cp test/out/*.dll test/out/$l.scene $d/; cp dll/out/PhysXLoader64.dll dll/out/harness.exe $d/; cp build/$l.water.txt $d/physx_water/$l.txt; for a in $C; do echo "$a"; done > $d/physx_water/settings.ini; [ -z "$R" ] && echo forceCannon=1 >> $d/physx_water/settings.ini; mkdir -p $d/physx_water/levels; cp build/$l.vnl $d/physx_water/levels/; echo x > $d/$l.vnl; echo x > $d/menu.vnl; ( cd $d; [ -n "$R" ] && export ROUTE="$R"; MESHTAP=1 timeout 115 ./harness.exe $l $t ${PUSH:-0} > run.txt 2>&1; echo "exit $?" >> run.txt ); }
[ -n "$REPORT" ] || { for a in "${sets[@]}"; do set -- $a; n=$1; shift; C="$*"
  for l in caveworld5 cloudworld5 iceworld6 lavaworld4; do R= one ${n}_$l $l 18 & done; R="0.3 0.5 5" one ${n}_air caveworld5 22 & R="0.3 9 5 0.2" one ${n}_power caveworld5 22 & done; wait; }
for a in "${sets[@]}"; do set -- $a; n=$1; echo "=== $a"
  for l in caveworld5 cloudworld5 iceworld6 lavaworld4; do d=test/out/t_${n}_$l; echo "$l $(grep -E 'average|exit|clean' $d/run.txt | tr '\n' ' ') $(python test/held.py $d $l 2>&1 | tail -1 | cut -c1-150)"; grep -E 'wheel .*(turning|still)|refused|REFUSED|MISSING' $d/physx_water/log.txt | cut -c13- | sort | uniq -c | tr '\n' ';'; grep -E '[0-9]+: [0-9]+ drops' $d/physx_water/log.txt | tail -6 | cut -c13- | tr '\n' ' '; echo; done
  for b in air power; do echo "${b}ball: $(grep -E 'route' test/out/t_${n}_$b/run.txt | tail -4 | tr '\n' ' ')"; done; done
