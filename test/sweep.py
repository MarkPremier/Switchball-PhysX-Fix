"""python test/sweep.py <level> <seconds> "a=1,b=2" "a=2" ...: runs variants side by side and prints one line each"""
import sys, os, struct, shutil, subprocess, re, numpy as np
from concurrent.futures import ThreadPoolExecutor
lv, sec = sys.argv[1:3]; O = "test/out"
def one(iv):
    i, v = iv; d = f"{O}/sw{i}"; os.makedirs(d + "/physx_water", exist_ok=True)
    for f in ("PhysXCore64.dll", "PhysXCooking64.dll", "PhysXLoader64_original.dll", "cudart64_30_9.dll", lv + ".scene"): 
        if not os.path.exists(f"{d}/{f}"): shutil.copy(f"{O}/{f}", d)
    for f in ("PhysXLoader64.dll", "harness.exe"): shutil.copy("dll/out/" + f, d)
    shutil.copy(f"build/{lv}.water.txt", f"{d}/physx_water/{lv}.txt"); open(f"{d}/{lv}.vnl", "w").write("x"); open(d + "/physx_water/settings.ini", "w").write(v.replace(",", "\n"))
    r = subprocess.run([os.path.abspath(d + "/harness.exe"), lv, sec, "1"], cwd=d, capture_output=True, text=True, timeout=200).stdout
    b = open(f"{d}/{lv}.frames", "rb").read(); k = 0; fr = []
    while k < len(b): t, n = struct.unpack_from("<ii", b, k); fr.append(np.frombuffer(b, "<f4", n * 8, k + 8).reshape(-1, 8)); k += 8 + 32 * n
    w = [x.split() for x in open(f"build/{lv}.water.txt")]; e = [np.array(x[2:5], float) for x in w if x[0] == "emitter"]; tank = 0 if any(x[0] == "tank" for x in w[:3]) else 1
    a = np.concatenate(fr[-8:]); near = a[np.argmin([np.linalg.norm(a[:, :3] - q, axis=1) for q in e], axis=0) == tank] if len(a) else a
    log = open(d + "/physx_water/log.txt").read(); wheels = re.findall(r"wheel (\d+) turning \((\d+)", log); ms = re.search(r"([\d.]+) ms average, ([\d.]+)", r)
    mv = {}
    if "forceCannon" in v:
        sc = open(f"{O}/{lv}.scene", "rb").read(); nm, ni = struct.unpack_from("<ii", sc); k = 8; ns = []
        for _ in range(nm): n, nv, nx = struct.unpack_from("<32sii", sc, k); k += 40 + 12 * nv + 2 * nx; ns.append(n.split(b"\0")[0].decode())
        st = [(ns[q[0]], np.array(q[16:19])) for q in (struct.unpack_from("<iiiifff12f", sc, k + 76 * i) for i in range(ni)) if q[3]]
        for (n, p0), l in zip(st, open(f"{d}/{lv}.poses")):
            p1 = np.array(l.split()[10:13], float); m = np.linalg.norm(p1 - p0)
            if np.linalg.norm(p0 - e[1 - tank]) < 14 and m > .3 and n[:5] not in ("WATER", "CANNO"[:0] or "-"): mv.setdefault(n, []).append(round(float(m), 1))
        c = a[np.argmin([np.linalg.norm(a[:, :3] - q, axis=1) for q in e], axis=0) != tank]; return f"{v:44s} cannon drops {len(c)//8:5d} far {np.quantile(np.linalg.norm(c[:,:3]-e[1-tank],axis=1),.5) if len(c) else 0:4.1f} wheels {wheels} moved {mv} {ms[1]} ms"
    return f"{v:58s} drops {len(near)//8:5d}  speed {np.linalg.norm(near[:,4:7],axis=1).mean() if len(near) else 0:5.2f}  far {np.quantile(np.linalg.norm(near[:,:3]-e[tank],axis=1),.95) if len(near) else 0:5.1f}  wheels {wheels}  {ms[1] if ms else r[-80:]}/{ms[2] if ms else ''} ms"
with ThreadPoolExecutor(6) as p:
    for x in p.map(one, enumerate(sys.argv[3:])): print(x, flush=True)
