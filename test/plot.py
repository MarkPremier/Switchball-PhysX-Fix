"""python test/plot.py <run folder> <level> <out.png>: side by side top and side view of the last frames (blue) over the trench (brown)"""
import sys, struct, zlib, numpy as np
d, lv, out = sys.argv[1:4]; b = open(f"{d}/{lv}.frames", "rb").read(); k = 0; fr = []
while k < len(b): t, n = struct.unpack_from("<ii", b, k); fr.append(np.frombuffer(b, "<f4", n * 8, k + 8).reshape(-1, 8)); k += 8 + 32 * n
w = [x.split() for x in open(f"build/{lv}.water.txt")]; a = fr[-1][:, :3]
s = open(f"test/out/{lv}.scene", "rb").read(); nm, ni = struct.unpack_from("<ii", s); k = 8; ms = []
for _ in range(nm):
    n, nv, nx = struct.unpack_from("<32sii", s, k); k += 40; v = np.frombuffer(s, "<f4", nv * 3, k).reshape(-1, 3); k += 12 * nv; f = np.frombuffer(s, "<u2", nx, k).reshape(-1, 3); k += 2 * nx; ms.append((n.split(b"\0")[0].decode(), v, f))
pts = []; col = []
for i in range(ni):
    q = struct.unpack_from("<iiiifff12f", s, k + 76 * i); n, v, f = ms[q[0]]
    if q[2] not in (12, 13) and not n.startswith("WATER"): continue
    R = np.array(q[7:16]).reshape(3, 3); p = v @ R + np.array(q[16:19]); t = p[f]; r = np.random.default_rng(1).random((len(f), 40, 2)); r = np.where(r.sum(2, keepdims=True) > 1, 1 - r, r)
    pts.append((t[:, None, 0] + r[..., :1] * (t[:, None, 1] - t[:, None, 0]) + r[..., 1:] * (t[:, None, 2] - t[:, None, 0])).reshape(-1, 3)); col += [(120, 85, 45) if n[0] == "T" else (90, 90, 110)] * len(pts[-1])
e = [np.array(x[2:5], float) for x in w if x[0] == "emitter"]; c = e[int(sys.argv[4]) if len(sys.argv) > 4 else 0]; W = H = 640; S = W / 14
im = np.full((H, 2 * W, 3), 20, np.uint8); P = np.concatenate(pts); C = np.array(col, np.uint8)
def put(p, c3, ax, x0, r):
    x = ((p[:, ax[0]] - c[ax[0]]) * S + W / 2).astype(int); y = (H / 2 - (p[:, ax[1]] - c[ax[1]]) * S * ax[2]).astype(int)
    for dx in range(-r, r + 1):
        for dy in range(-r, r + 1):
            m = (x + dx >= 0) & (x + dx < W) & (y + dy >= 0) & (y + dy < H); im[(y + dy)[m], (x + dx)[m] + x0] = c3[m] if c3.ndim == 2 else c3
long = 2 if np.ptp(a[:, 2]) >= np.ptp(a[:, 0]) else 0
for ax, x0 in (((0, 2, 1), 0), ((2, 1, 1), W)): put(P, C, ax, x0, 0); put(a, np.array((90, 180, 255), np.uint8), ax, x0, 1)
ch = lambda t, z: struct.pack(">I", len(z)) + t + z + struct.pack(">I", zlib.crc32(t + z))
open(out, "wb").write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", 2 * W, H, 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(b"".join(b"\0" + r.tobytes() for r in im))) + ch(b"IEND", b""))
