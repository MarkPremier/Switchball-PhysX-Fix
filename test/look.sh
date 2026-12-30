#!/bin/bash
# test/look.sh <out folder> "setting=value ..." : four pictures of the water with these settings (needs test/levels.sh real first)
cd "$(dirname "$0")/.."; o=$1; export SET="$2"
v() { ( [ -n "$7" ] && export NIGHT=1; python test/view.py test/out/$1 $2 $o/$8.png 4 $3 $4 $5 $6 2>&1 | grep -E "exit|complaint" | cut -c1-200 ) & }
v t_real_lavaworld4 lavaworld4 0 2 2.4 -2.4 "" lava; v t_real_iceworld6 iceworld6 1 3 3.2 -3.4 "" ice; v t_real_caveworld5 caveworld5 0 2.2 2.0 -2.2 1 cave; v t_real_cloudworld5 cloudworld5 1 1.6 1.5 -1.8 "" cloud; wait
