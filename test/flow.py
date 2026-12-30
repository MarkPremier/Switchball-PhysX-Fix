"""python test/flow.py <run folder> <level> <axis x|z>: speed, height and age of the tank water along its trough"""
import sys, struct, numpy as np
d, l, ax = sys.argv[1:4]; b = open(f"{d}/{l}.frames", "rb").read(); i = 0; fr = []
while i < len(b): t, n = struct.unpack_from("<ii", b, i); fr.append(np.frombuffer(b, "<f4", n * 8, i + 8).reshape(-1, 8)); i += 8 + 32 * n
w = [x.split() for x in open(f"{d}/physx_water/{l}.txt")]; tank = [x for x in w if x[0] == "tank"][0]; p = np.array(tank[2:5], float); em = [x for x in w if x[0] == "emitter"]; life = float(em[[x[0] for x in w if x[0] in ("tank", "cannon")].index("tank")][-1]); life += 5   # fallTime
k = {"x": 0, "z": 2}[ax]; o = 2 - k; f = fr[len(fr) * 2 // 3:]; a = np.concatenate(f); w2 = 12 if (l, ax) == ("caveworld5", "x") else 3; a = a[(abs(a[:, o] - p[o]) < w2) & (abs(a[:, k] - p[k]) < 25) & (a[:, 1] < p[1] + 2)]
print(l, len(a) // len(f), "drops per frame"); s = a[:, k]
if not len(a): sys.exit()
for q in np.arange(np.floor(s.min()), np.ceil(s.max()), 1): m = a[(s >= q) & (s < q + 1)]; len(m) and print(f"  {ax} {q:6.1f}  drops {len(m)/len(f):6.1f}  y {m[:,1].min():6.2f} {np.median(m[:,1]):6.2f} {m[:,1].max():6.2f}  speed {np.linalg.norm(m[:,4:7],axis=1).mean():5.2f}  age {life-m[:,3].mean():5.2f}")
