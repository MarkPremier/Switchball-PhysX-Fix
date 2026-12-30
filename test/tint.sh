#!/bin/bash
# test/tint.sh <tag> : pictures of the water in all four levels (needs test/levels.sh first); Cave and Ice in dark light
cd "$(dirname "$0")/.."
for l in caveworld5:0:2.2:2.4:-2.6:1 cloudworld5:1:2:2.4:-2.4: iceworld6:1:3:3.2:-3.4:1 lavaworld4:0:2:2.4:-2.4:; do IFS=: read n e x y z k <<<"$l"; ( [ -n "$k" ] && export NIGHT=1; python test/view.py test/out/t_hd_$n $n test/out/tint_$1_$n.png 4 $e $x $y $z | head -3 | cut -c1-200 ) & done; wait
