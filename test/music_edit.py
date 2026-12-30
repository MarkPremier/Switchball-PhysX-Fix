"""python test/music_edit.py : where each 2007 track's 10 s pieces sit in HD's version, and how loud the leftovers are"""
import numpy as np, music as m
H = {i: h / 32768 for i, h in m.bank()}; O = {k: m.old(k)[0] for k in m.T}
def rms(x): return 20 * np.log10(np.sqrt(np.mean(x * x)) + 1e-9) if len(x) else -999
for k, i in dict(sky=5, ice=0, cave=2, cloud=3, lava=1).items():
    a, h = O[k], H[i]; rows = []
    for s in range(0, len(a) - 40000, 40000):
        c, off, ov, g = m.match(h, a[s:s + 40000]); rows.append((s / m.F, c, off - s / m.F, 1 / g if g else 0))
    c = np.array(rows); ok = c[abs(c[:, 1]) > .5]
    print(f"{k}: {len(ok)}/{len(c)} pieces found, match {np.median(c[:,1]):.3f} (lowest {c[:,1].min():.3f}); HD starts later by {ok[:,2].min():.3f}..{ok[:,2].max():.3f} s; HD louder x{np.median(c[:,3]):.2f} (x{c[:,3].min():.2f}-{c[:,3].max():.2f})")
    off = np.median(ok[:, 2]); e = off + len(a) / m.F; print(f"   2007 length {len(a)/m.F:.2f} s, first 1 s {rms(a[:4000]):.0f} dB, last 1/2/3 s {rms(a[-4000:]):.0f}/{rms(a[-8000:-4000]):.0f}/{rms(a[-12000:-8000]):.0f} dB; HD {len(h)/m.F:.2f} s, before it {rms(h[:max(0,int(off*m.F))]):.0f} dB, after it {len(h)/m.F-e:.2f} s {rms(h[int(e*m.F):]):.0f} dB, HD last 1 s {rms(h[-4000:]):.0f} dB")
    if k == "lava":
        q = h[:int(off * m.F)]; r = []
        for s in range(0, len(q) - 40000, 40000): cc, oo, _, _ = m.match(a, q[s:s + 40000]); r.append(f"{s//4000}s:{cc:.2f}@{oo:.1f}")
        print("   extra opening compared with the 2007 track:", " ".join(r))
