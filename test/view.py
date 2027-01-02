"""python test/view.py <run folder> <level> <out.png> <samples> <emitter> dx dy dz : draws the last frame's water with the DLL's own D3D12 code (rtest.exe); camera sits at emitter + d"""
import sys, struct, subprocess, zlib, os, shutil, tempfile, numpy as np
from pathlib import Path
R = Path(__file__).resolve().parent.parent; d, lv, out, sm, em = sys.argv[1:6]; off = np.array([float(x) for x in sys.argv[6:9]])
b = open(f"{d}/{lv}.frames", "rb").read(); k = 0; fr = []
while k < len(b): t, n = struct.unpack_from("<ii", b, k); fr.append(np.frombuffer(b, "<f4", n * 8, k + 8).reshape(-1, 8)); k += 8 + 32 * n
s = open(R / f"test/out/{lv}.scene", "rb").read(); nm, ni = struct.unpack_from("<ii", s); k = 8; ms = []
for _ in range(nm):
    n, nv, nx = struct.unpack_from("<32sii", s, k); k += 40; v = np.frombuffer(s, "<f4", nv * 3, k).reshape(-1, 3); k += 12 * nv; f = np.frombuffer(s, "<u2", nx, k).reshape(-1, 3); k += 2 * nx; ms.append((n.split(b"\0")[0].decode(), v, f))
e = [np.array(x.split()[2:5], float) for x in open(R / f"build/{lv}.water.txt") if x.startswith("emitter")][int(em)]
a = fr[int(os.environ.get("AT", -1))]; near = a[np.linalg.norm(a[:, :3] - e, axis=1) < 5]; to = near[:, :3].mean(0) if len(near) else e; tris = []
if os.environ.get("LOOK"): to = np.array([float(x) for x in os.environ["LOOK"].split()])
for i in range(ni):
    q = struct.unpack_from("<iiiifff12f", s, k + 76 * i); n, v, f = ms[q[0]]; pos = np.array(q[16:19])
    if os.environ.get("CRATE") and n == "WOODCRATE_LARGE" and np.linalg.norm(pos - e) < 3:      # CRATE="x y z turn": where the run had put it
        cx, cy, cz, ca = map(float, os.environ["CRATE"].split()); ca = np.radians(ca); pos = np.array([cx, cy, cz]); q = q[:7] + (np.cos(ca), 0, -np.sin(ca), 0, 1, 0, np.sin(ca), 0, np.cos(ca)) + tuple(pos)
    if os.environ.get("MOVED") and n.startswith("WATERCANNON"):      # where the run has left the cannon's parts
        P = [l.split() for l in open(f"{d}/{lv}.poses") if l.startswith(n + " ")]; P = [np.array(x[1:13], float) for x in P if np.linalg.norm(np.array(x[10:13], float) - pos) < .6]
        if P: pos = P[0][9:]; q = q[:7] + tuple(P[0])
    if np.linalg.norm(pos - e) > 25: continue
    p = v @ np.array(q[7:16]).reshape(3, 3) + pos; t = p[f].reshape(-1, 3); c = (.45, .3, .17) if "WOOD" in n or n[0] == "T" else (.5, .5, .52) if "WATER" in n or "CANNON" in n else (.36, .4, .33)
    if os.environ.get("FLOOR") and c == (.36, .4, .33): c = tuple(map(float, os.environ["FLOOR"].split()))
    if n == "WATERTANK" or n.startswith("WATERTANK"): c = (.55, .42, .25)
    tris.append(np.hstack([t, np.zeros_like(t), np.tile(c, (len(t), 1))]))
w = Path(tempfile.mkdtemp(dir=R / "test/out")); a.astype("<f4").tofile(w / "d.bin"); np.concatenate(tris).astype("<f4").tofile(w / "d.bin.geo")
for f in ("PhysXLoader64_original.dll", "PhysXCore64.dll", "PhysXCooking64.dll", "cudart64_30_9.dll"): shutil.copy(R / "test/out" / f, w)
for f in ("PhysXLoader64.dll", "rtest.exe"): shutil.copy(R / "dll/out" / f, w)
if os.environ.get("DLL"): shutil.copy(R / os.environ["DLL"], w / "PhysXLoader64.dll")
(w / "data/bod/common/render/model").mkdir(parents=True); shutil.copy("P:/SteamLibrary/steamapps/common/Switchball/data/bod/common/render/model/rm_watercannon_tank_hd.aem", w / "data/bod/common/render/model")      # without it the mod leaves the shaders alone
(w / "physx_water").mkdir(); [shutil.copy(R / f"test/out/load/{x}.dds", w / f"physx_water/{y}.dds") for x, y in (("ren_waterdrop3", "waterdrop"), ("ren_fluid_env", "waterglow")) if (R / f"test/out/load/{x}.dds").exists() and not os.environ.get("NOPIC")]; (w / "physx_water/settings.ini").write_text(os.environ.get("SET", "").replace(" ", "\n")); c = e + off
os.environ.setdefault("EXE", "P:/SteamLibrary/steamapps/common/Switchball/switchball.exe")
r = subprocess.run([str(w / "rtest.exe"), "d.bin", lv[:lv.index("world")], sm, "o.ppm", *map(str, c), *map(str, to)], cwd=w, capture_output=True, text=True, timeout=100)
print(lv, sm, "drops", len(a), "near", len(near), "exit", r.returncode, r.stdout.strip()[-1800:], r.stderr[-300:]); lg = w / "physx_water/log.txt"; print(lg.read_text()[-1100:] if lg.exists() else "no log")
if (w / "o.ppm").exists():
    x = (w / "o.ppm").read_bytes(); im = np.frombuffer(x[-1280 * 720 * 3:], np.uint8).reshape(720, 1280, 3); ch = lambda t, z: struct.pack(">I", len(z)) + t + z + struct.pack(">I", zlib.crc32(t + z))
    open(out, "wb").write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", 1280, 720, 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(b"".join(b"\0" + q.tobytes() for q in im))) + ch(b"IEND", b""))
shutil.rmtree(w, ignore_errors=True)
