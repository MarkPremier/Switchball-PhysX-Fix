#!/bin/bash
# test/music_test.sh : the music patch against the real bank's table, then the trimmed lava track against the 2007 recording
cd "$(dirname "$0")/.."; d=test/out/t_music; rm -rf $d; mkdir -p $d/physx_water; cp test/out/*.dll $d/; cp dll/out/PhysXLoader64.dll dll/out/musictest.exe $d/
for l in caveworld5 cloudworld5 iceworld6 lavaworld4; do cp build/$l.water.txt $d/physx_water/$l.txt; done
X="P:/SteamLibrary/steamapps/common/Switchball/data/bod/common/audio/xact/wavebank_music.xwb"; ( cd $d; ./musictest.exe "$X" > run.txt; echo "exit $?" >> run.txt ); cat $d/run.txt | sort -u | grep -v '^TRIM'; grep -E 'music|instead' $d/physx_water/log.txt | cut -c13- | sort | uniq -c
cd test; python - "$X" $(grep -m1 TRIM ../$d/run.txt) <<'P'
import sys, numpy as np, music as m
o, n, dur, loop = map(int, sys.argv[3:7]); f = open(sys.argv[1], "rb"); f.seek(o); h = m.slow(m.adpcm(f.read(n), 524), 44100) / 32768; a = m.old("lava")[0]; r = [m.match(h, a[s:s + 40000])[:2] + (s / 4000,) for s in range(0, len(a) - 40000, 40000)]
print(f"trimmed lava track {len(h)/4000:.2f} s (2007: {len(a)/4000:.2f} s), table says {dur/44100:.2f} s, loop {loop/44100:.2f} s; median match {np.median([x[0] for x in r]):.3f}, median shift {np.median([x[1]-x[2] for x in r])*1000:.1f} ms, whole track {m.match(h, a)[0]:.3f}")
P
