#!/bin/bash
# builds the DLL and the test programs (only the parts whose source changed; ALL=1 for everything); prints errors only and fails loudly
cd "$(dirname "$0")/../dll"; if [ -z "$ALL" ]; then [ out/ps_full.h -nt water.hlsl ] && [ out/ps_full.h -nt build.cmd ] && export SKIP_fx=1; for x in mp4 clothtest ropetest balltest harness rtest musictest bonustest shadowtest globetest cannontest; do [ out/$x.exe -nt $x.cpp ] && export SKIP_$x=1; done; fi
touch out/.start; o=$(powershell.exe -NoProfile -Command "& '.\\build.cmd' 2>&1; exit \$LASTEXITCODE" 2>/dev/null); r=$?; echo "$o" | grep -E 'error [A-Z]+[0-9]+|warning C4[0-9]*: .*unini'; [ $r = 0 ] && [ out/PhysXLoader64.dll -nt out/.start ] && echo "build ok" || { echo "BUILD FAILED"; exit 1; }
