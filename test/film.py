"""python test/film.py <out.mp4 | out.png> : the 2007 water look next to the realistic one, same drops, same camera. Drawn by the DLL's own D3D12 code (rtest.exe VIDEO=), encoded by mp4.exe.
Needs test/out/film_<level>/<level>.frames, recorded with EVERY=1. A .png gives one still per scene instead."""
import sys, struct, subprocess, shutil, tempfile, os, numpy as np, cv2
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
R = Path(__file__).resolve().parent.parent; out = sys.argv[1]; still = out.endswith(".png"); W, H = 1920, 1080; SIDE, WIPE = 270, 270
# level, title, emitter, camera start and end (from the emitter), first tick, night, look at (from the emitter; None: the middle of the water)
SCENES = [("lavaworld4", "Lava World 4: water cannon", 0, (2, 2.4, -2.4), (2.6, 1.7, -2.0), 200, 0, None), ("caveworld5", "Cave World 5: tank and trough", 0, (2.2, 2.0, -2.2), (1.6, 1.7, -2.4), 560, 0, None),
          ("iceworld6", "Ice World 6: water cannon", 1, (3, 3.2, -3.4), (2.4, 2.4, -3.2), 200, 0, None), ("cloudworld5", "Cloud World 5: water cannon", 1, (1.6, 1.5, -1.8), (1.9, 1.2, -1.5), 200, 0, None)]
face = cv2.FontFace(r"C:\Windows\Fonts\segoeui.ttf")
def label(im, text, x, y, size, right=False, middle=False):
    box = cv2.getTextSize((W * 2, H), text, (0, 0), face, size, 600); w = box[2] if len(box) == 4 else box[0][0]; x = x - w if right else x - w // 2 if middle else x
    p = im[y - size - 14:y + 18, x - 18:x + w + 18]; p[:] = (p * .35).astype(np.uint8); cv2.putText(im, text, (x, y), (255, 255, 255), face, size, 600)
def prepare(sc):
    lv, title, em, c0, c1, first, night, look = sc; b = open(R / f"test/out/film_{lv}/{lv}.frames", "rb").read(); k = 0; fr = []
    while k < len(b): t, n = struct.unpack_from("<ii", b, k); fr.append((t, b[k:k + 8 + 32 * n])); k += 8 + 32 * n
    cut = [x for t, x in fr if t >= first][:SIDE + WIPE]; assert len(cut) == SIDE + WIPE, (lv, len(cut)); cut = cut[120:121] if still else cut
    e = [np.array(x.split()[2:5], float) for x in open(R / f"build/{lv}.water.txt") if x.startswith("emitter")][em]; a = np.frombuffer(cut[len(cut) // 2], "<f4", offset=8).reshape(-1, 8)[:, :3]; a = a[np.linalg.norm(a - e, axis=1) < 5]; to = e + np.array(look) if look else a.mean(0)
    s = open(R / f"test/out/{lv}.scene", "rb").read(); nm, ni = struct.unpack_from("<ii", s); k = 8; ms = []; tris = []
    for _ in range(nm): n, nv, nx = struct.unpack_from("<32sii", s, k); k += 40; v = np.frombuffer(s, "<f4", nv * 3, k).reshape(-1, 3); k += 12 * nv; f = np.frombuffer(s, "<u2", nx, k).reshape(-1, 3); k += 2 * nx; ms.append((n.split(b"\0")[0].decode(), v, f))
    for i in range(ni):
        q = struct.unpack_from("<iiiifff12f", s, k + 76 * i); n, v, f = ms[q[0]]; pos = np.array(q[16:19])
        if np.linalg.norm(pos - e) > 40: continue
        t = (v @ np.array(q[7:16]).reshape(3, 3) + pos)[f].reshape(-1, 3); c = (.55, .42, .25) if n.startswith("WATERTANK") else (.45, .3, .17) if "WOOD" in n or n[0] == "T" else (.5, .5, .52) if "WATER" in n or "CANNON" in n else (.36, .4, .33); tris.append(np.hstack([t, np.zeros_like(t), np.tile(c, (len(t), 1))]))
    ps = []
    for real in (0, 1):
        w = Path(tempfile.mkdtemp(dir=R / "test/out", prefix="film_tmp_")); dirs.append(w); (w / "d.bin").write_bytes(b"".join(cut)); np.concatenate(tris).astype("<f4").tofile(w / "d.bin.geo"); (w / "physx_water").mkdir(); (w / "physx_water/settings.ini").write_text(f"real={real}")
        for f in ("PhysXLoader64_original.dll", "PhysXCore64.dll", "PhysXCooking64.dll", "cudart64_30_9.dll"): shutil.copy(R / "test/out" / f, w)
        for f in ("PhysXLoader64.dll", "rtest.exe"): shutil.copy(R / "dll/out" / f, w)
        env = {**os.environ, "VIDEO": f"{W} {H} " + " ".join(map(str, e + c1))}; env.update({"NIGHT": "1"} if night else {})
        ps.append(subprocess.Popen([str(w / "rtest.exe"), "d.bin", lv[:lv.index("world")], "4", "-", *map(str, e + c0), *map(str, to)], cwd=w, stdout=subprocess.PIPE, stderr=open(w / "err.txt", "w"), env=env, bufsize=0)); procs.append(ps[-1])
    return title, len(cut), ps
def take(p):
    b = bytearray(W * H * 3); m = memoryview(b); k = 0
    while k < len(b): n = p.stdout.readinto(m[k:]); assert n, "renderer stopped"; k += n
    return np.frombuffer(b, np.uint8).reshape(H, W, 3)
def compose(i, a, b, title):
    if i < SIDE: im = np.hstack([a[:, W // 4:W * 3 // 4], b[:, W // 4:W * 3 // 4]]); im[:, W // 2 - 2:W // 2 + 2] = 255; x = W // 2
    else:
        u = min(max((i - SIDE - 40) / (WIPE - 130), 0), 1); u = u * u * (3 - 2 * u); x = int(round(W * u)); im = a.copy(); im[:, :x] = b[:, :x]
        if 0 < x < W: im[:, max(x - 2, 0):x + 2] = 255
        old, new = x < W - 420, x > 470
    if i < SIDE: label(im, "2007 look", 48, 84, 44); label(im, "New realistic look", W - 48, 84, 44, True)
    else:
        if new: label(im, "New realistic look", 48, 84, 44)
        if old: label(im, "2007 look", W - 48, 84, 44, True)
    label(im, title, W // 2, H - 44, 34, middle=True); return im
dirs, procs = [], []; made = []
try:
    with ThreadPoolExecutor(4) as x: ready = list(x.map(prepare, SCENES))
    if still: cv2.imwrite(out, np.vstack([np.hstack([cv2.resize(compose(k, take_a, take_b, t), (960, 540)) for k in (0, SIDE + 110)]) for t, n, ps in ready for take_a, take_b in [(take(ps[0]), take(ps[1]))]]))
    else:
        enc = subprocess.Popen([str(R / "dll/out/mp4.exe"), out, str(W), str(H), "60", "12"], stdin=subprocess.PIPE)
        with ThreadPoolExecutor(3) as x:
            for t, n, ps in ready:
                last = None
                for i in range(n):
                    fa, fb = x.submit(take, ps[0]), x.submit(take, ps[1]); im = compose(i, fa.result(), fb.result(), t)
                    if last: last.result()
                    last = x.submit(enc.stdin.write, im.tobytes())
                last.result()
        enc.stdin.close(); print("encoder", enc.wait())
    print("renderers", [p.wait(20) for p in procs])
finally:
    for p in procs:
        if p.poll() is None: p.kill(); p.wait()
    for w in dirs:
        t = (w / "err.txt").read_text() if (w / "err.txt").exists() else ""; print(t.strip()[-200:]) if "FAILED" in t or "D3D12" in t else None; shutil.rmtree(w, ignore_errors=True)
