"""python test/where.py <level>: where the drops are at the end, and which drain boxes sit at the end of the stream"""
import sys, struct, numpy as np
l = sys.argv[1]; b = open(f"test/out/run_{l}/{l}.frames", "rb").read(); i = 0; fr = []
while i < len(b): t, n = struct.unpack_from("<ii", b, i); fr.append((t, np.frombuffer(b, "<f4", n * 8, i + 8).reshape(-1, 8))); i += 8 + 32 * n
w = [x.split() for x in open(f"build/{l}.water.txt")]; src = None; em = []; dr = {}
for x in w:
    if x[0] == "emitter": src = x[1]; em.append((src, np.array(x[2:5], float), np.array(x[5:8], float))); dr[src] = []
    if x[0] == "drain": dr[src].append(np.array(x[1:], float).reshape(4, 3))
a = np.concatenate([f for t, f in fr[len(fr)//2:]])
for s, p, d in em:
    k = a[np.linalg.norm(a[:, :3] - p, axis=1) < 40]; near = k if s == em[0][0] and len(em) == 1 else k[[np.argmin([np.linalg.norm(q[:3] - e[1]) for e in em]) == [e[0] for e in em].index(s) for q in k]] if len(k) else k
    print(l, "emitter", s, p.round(2), "dir", d, "drops/frame", len(near) // max(1, len(fr) // 2))
    if len(near):
        print("   box", near[:, :3].min(0).round(2), near[:, :3].max(0).round(2), "speed", np.linalg.norm(near[:, 4:7], axis=1).mean().round(2))
        old = near[near[:, 3] < np.quantile(near[:, 3], .1)]; print("   oldest at", old[:, :3].mean(0).round(2), "life left", old[:, 3].mean().round(2))
        for q in dr[s]:
            h = np.abs(q[1:]).sum(0); gap = np.maximum(np.abs(near[:, :3] - q[0]) - h, 0).max(1); print("   drain", (q[0]-h).round(2), (q[0]+h).round(2), "drops touching", int((gap < .08).sum()))
