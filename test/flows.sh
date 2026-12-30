#!/bin/bash
# test/flows.sh "name key=value ..." ... : tank water in the levels of $LV with the tap opened, several settings side by side; speed along the trough
cd "$(dirname "$0")/.."; LV=${LV:-caveworld5 iceworld6}; T=${T:-24}; S=("$@")
one() { n=$1 l=$2; shift 2; d=test/out/w_${n}_$l; rm -rf $d; mkdir -p $d/physx_water; cp test/out/*.dll test/out/$l.scene $d/; cp dll/out/PhysXLoader64.dll dll/out/harness.exe $d/; cp build/$l.water.txt $d/physx_water/$l.txt; for a; do echo "$a"; done > $d/physx_water/settings.ini; echo x > $d/$l.vnl; echo x > $d/menu.vnl; p=1; [ $l = caveworld5 ] && p=0; ( cd $d; MESHTAP=1 timeout 110 ./harness.exe $l $T $p > run.txt 2>&1; echo "exit $?" >> run.txt ); }
for a in "${S[@]}"; do set -- $a; for l in $LV; do one $1 $l "${@:2}" & done; done; wait
for a in "${S[@]}"; do set -- $a; for l in $LV; do d=test/out/w_$1_$l; echo "=== $a | $l $(grep -E 'average|exit' $d/run.txt | tr '\n' ' ')"; ax=z; python test/flow.py $d $l z | tail -n +2; [ $l = caveworld5 ] && python test/flow.py $d $l x | tail -n +2; [ $l = caveworld5 ] && python test/spill.py $d; grep -E "wheel|drains" $d/physx_water/log.txt | cut -c13-110; done; done
