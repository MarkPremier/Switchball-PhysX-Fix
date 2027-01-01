#!/bin/bash
# test/cannon_test.sh : hinges, spray and camera of the water cannon, on the real switchball.exe (mapped, never run)
cd "$(dirname "$0")/.."; d=test/out/t_cannon; rm -rf $d; mkdir -p $d/physx_water; cp test/out/*.dll $d/; cp dll/out/PhysXLoader64.dll dll/out/cannontest.exe $d/; cd $d; ./cannontest.exe "P:/SteamLibrary/steamapps/common/Switchball/switchball.exe"; r=$?; echo "exit $r"; cut -c13- physx_water/log.txt | sort | uniq -c | head -30; exit $r
