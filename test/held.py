"""python test/held.py <run folder> <level>: how much of the tank water is lost below its lowest drain box"""
import sys, struct, numpy as np
d, l = sys.argv[1:3]; b = open(f"{d}/{l}.frames", "rb").read(); i = 0; fr = []
while i < len(b): t, n = struct.unpack_from("<ii", b, i); fr.append(np.frombuffer(b, "<f4", n * 8, i + 8).reshape(-1, 8)); i += 8 + 32 * n
w = [x.split() for x in open(f"build/{l}.water.txt")]; tank = [x for x in w if x[0] == "tank"][0]; p = np.array(tank[2:5], float); low = []; on = False
for x in w:
    if x[0] in ("tank", "cannon"): on = x[0] == "tank"
    if x[0] == "drain" and on: q = np.array(x[1:], float).reshape(4, 3); low.append(q[0][1] - np.abs(q[1:]).sum(0)[1])
a = np.concatenate(fr[len(fr) // 2:]); a = a[np.linalg.norm(a[:, [0, 2]] - p[[0, 2]], axis=1) < 14]
print(f"{l}: {len(a) // max(1, len(fr) - len(fr) // 2)} drops per frame, {100 * (a[:, 1] < min(low) - 0.3).mean() if len(a) else 0:.1f}% below the lowest drain")
