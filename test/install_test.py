"""Installs and removes on scratch copies of the game files and compares every byte. install_test.py today|clean"""
import os, sys, shutil, hashlib, subprocess, tempfile, json
from pathlib import Path
mode = sys.argv[1]; R = Path(__file__).resolve().parent.parent; G = Path(r"P:\SteamLibrary\steamapps\common\Switchball"); T = Path(tempfile.mkdtemp(dir=R / "test/out")); H = T / "game"; B = T / "backup"
keep = ["PhysXLoader64.dll", "data/switchball.vnr", "data/bod/common/script/level", "data/rmlui", "physx_water"] + [f"data/bod/{w}_world/script" for w in ("sky", "ice", "cave", "cloud", "lava")] + ["data/bod/shared1/script", "data/bod/shared2/script"]
if (G / "PhysXLoader64_original.dll").exists(): keep.append("PhysXLoader64_original.dll")
for k in keep:
    (H / k).parent.mkdir(parents=True, exist_ok=True); (shutil.copytree if (G / k).is_dir() else shutil.copy2)(G / k, H / k)
tx = H / "data/bod/common/render/texture"; tx.mkdir(parents=True); shutil.copytree(R / "backup", B); m = json.loads((B / "manifest.json").read_text())
for k in m["added"]: shutil.copy2(G / "data/bod/common/render/texture" / Path(k).name, tx / Path(k).name)
real = lambda: {str(p): (p.stat().st_size, p.stat().st_mtime_ns) for k in keep for p in ([G / k] if (G / k).is_file() else (G / k).rglob("*"))}; before = real()
snap = lambda: {p.relative_to(H).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in H.rglob("*") if p.is_file()}
# what the game looked like before any of this
stock = {k: v for k, v in snap().items() if not k.startswith("physx_water") and k != "PhysXLoader64_original.dll" and Path(k).name not in {Path(a).name for a in m["added"]}}
stock["PhysXLoader64.dll"] = m["loader"]["original"]; stock["data/switchball.vnr"] = m["vnr"]["original"]
for n, h in m.get("levels", {}).items(): stock[f"data/bod/common/script/level/{n}.vnl"] = h
for n, h in m.get("files", {}).items(): stock[n] = h
for n, h in m.get("menu", {}).items(): stock[n] = h["original"]
env = dict(os.environ, SWB_HD=str(H), SWB_BACKUP=str(B), SWB_BUILD=str(T / "build")); bat = lambda n: subprocess.run(["cmd", "/c", str(R / n), "/q"], env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL)
bad = 0
def ok(c, s): global bad; bad += not c; print("ok " if c else "BAD", s)
if mode == "clean":                                      # a player who never had an earlier version
    r = bat("Remove PhysX levels.bat"); ok(r.returncode == 0 and snap() == stock, f"clean start {r.stderr[-300:]}"); shutil.rmtree(B)
r = bat("Install PhysX levels.bat"); ok(r.returncode == 0, f"install {r.stderr[-600:]}"); one = snap(); r = bat("Install PhysX levels.bat"); ok(r.returncode == 0 and snap() == one, f"a second install changes nothing {r.stderr[-300:]}")
new = sorted(k for k in one if k not in stock); changed = sorted(k for k in one if k in stock and one[k] != stock[k]); print("  changed:", *changed); print("  new:", *new)
ok(set(changed) == {"PhysXLoader64.dll", "data/switchball.vnr"} | {f"data/rmlui/single_level_{w}.{e}" for w in ("ice", "cave", "cloud", "lava") for e in ("rml", "rcss")}, "HD's levels and ball values are untouched")
ok(all(f"physx_water/{n}.txt" in new and f"physx_water/levels/{n}.vnl" in new for n in ("caveworld5", "cloudworld5", "iceworld6", "lavaworld4")) and "physx_water/skyworld1.txt" not in new, "four bonus levels, nothing left in Sky World 1")
for n in ("caveworld5", "cloudworld5", "iceworld6", "lavaworld4"):
    for a, b in ((H / f"physx_water/levels/{n}.vnl", R / f"build/{n}.vnl"), (H / f"physx_water/{n}.txt", R / f"build/{n}.water.txt")): ok(a.read_bytes() == b.read_bytes(), f"{a.name} is the same as the tested one")
if mode == "today": shutil.rmtree(R / "test/out/menu", ignore_errors=True); shutil.copytree(H / "data/rmlui", R / "test/out/menu")
r = bat("Remove PhysX levels.bat"); end = snap(); ok(r.returncode == 0 and end == stock, f"back to stock {r.stderr[-300:]} {[k for k in set(stock) | set(end) if stock.get(k) != end.get(k)][:9]}")
ok(real() == before, "real game folder untouched"); print(mode, bad, "bad"); shutil.rmtree(T); sys.exit(bad)
