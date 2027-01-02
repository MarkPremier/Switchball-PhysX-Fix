"""Runs the released installer on scratch copies of the game and compares every byte with swport.py's result.  setup_test.py [name of one case]
Cases: clean, twice, update (a Steam repair or game update under an installed mod), foreign (someone else's old install), broken (wrong 2007 file), worlds"""
import os, sys, shutil, hashlib, json, subprocess, tempfile
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
R = Path(__file__).resolve().parent.parent; sys.path.insert(0, str(R)); import swport as S
G = Path(os.environ.get("SWB_HD", r"P:\SteamLibrary\steamapps\common\Switchball")); BATCH = os.environ.get("SWB_2007", r"C:\Program Files (x86)\Sierra Online\Switchball\switchball.batch"); EXE = R / "installer/out/SwitchballPhysXSetup.exe"
m = json.loads((R / "backup/manifest.json").read_text()); GLASS = "data/rmlui/loadscreen_glass.rcss"; HELP = "data/rmlui/slevel_tutorial.rml"; ROWS = "data/rmlui/help_settings.rml"; LOAD = "data/rmlui/loadscreen.rml"; T = Path(tempfile.mkdtemp(dir=R / "test/out", prefix="setup_")); out = []
h = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
snap = lambda H: {p.relative_to(H).as_posix(): h(p) for p in H.rglob("*") if p.is_file()}
def stock(name):                                 # the game as Steam delivers it, from the backups of the developer's install
    H = T / name; keep = ["data/bod/common/script/level"] + [f"data/bod/{w}_world/script/physic.vnp" for w in ("ice", "cave", "cloud", "lava")] + ["data/rmlui", "switchball.exe"]
    for k in keep: (H / k).parent.mkdir(parents=True, exist_ok=True); (shutil.copytree if (G / k).is_dir() else shutil.copy2)(G / k, H / k)
    for rel in m["menu"]: shutil.copy2(R / "backup/files" / rel, H / rel)
    shutil.copy2(R / "backup/files" / GLASS, H / GLASS); shutil.copy2(R / "backup/files" / HELP, H / HELP); shutil.copy2(R / "backup/files" / ROWS, H / ROWS); shutil.copy2(R / "backup/files" / LOAD, H / LOAD); [p.unlink() for p in (H / "data/rmlui").glob("physx_load_*")]
    shutil.copy2(R / "backup/switchball.vnr", H / "data/switchball.vnr"); shutil.copy2(R / "backup/PhysXLoader64.dll", H / "PhysXLoader64.dll"); (H / "data/bod/common/render/texture").mkdir(parents=True)
    for rel, x in m["menu"].items(): assert h(H / rel) == x["original"]
    assert h(H / "PhysXLoader64.dll") == m["loader"]["original"] and h(H / "data/switchball.vnr") == m["vnr"]["original"]; return H
def run(*a): r = subprocess.run([str(EXE), *map(str, a)], capture_output=True, text=True, encoding="utf8", stdin=subprocess.DEVNULL); return r.returncode, r.stdout.strip()
def ok(case, c, s): out.append((case, bool(c), s)); print("ok " if c else "BAD", case + ":", s, flush=True)
def clean(H, was):
    c, t = run("install", H, BATCH); ok("clean", c == 0 and "not decoded" not in t, "install " + (t if c else "")); now = snap(H)
    for n in S.LEVELS:
        ok("clean", (H / f"physx_water/levels/{n}.vnl").read_bytes() == (R / f"build/{n}.vnl").read_bytes(), f"{n}.vnl is the tested one"); ok("clean", (H / f"physx_water/{n}.txt").read_bytes() == (R / f"build/{n}.water.txt").read_bytes(), f"{n}.txt is the tested one")
    for k in S.SND: ok("clean", (H / f"physx_water/{k}.wav").read_bytes() == (R / f"build/{k}.wav").read_bytes(), f"{k}.wav is the tested one")
    for x in S.TEX: a, b = (H / f"data/bod/common/render/texture/{x}.dds").read_bytes(), (R / f"build/{x}.dds").read_bytes(); d = [i for i in range(len(b)) if a[i] != b[i]]; ok("clean", len(a) == len(b) and (not d or d[0] >= len(b) - 128), f"{x}.dds is the tested one ({len(d)} bytes of the smallest sizes were cut off before)")
    for n, size in (("waterdrop", 64), ("waterglow", 0)): b = (H / f"physx_water/{n}.dds").read_bytes(); ok("clean", b[:4] == b"DDS " and len(b) > 128 and (not size or int.from_bytes(b[12:16], "little") == size) and not (R / f"release/{n}.dds").exists(), f"{n}.dds taken from the 2007 game ({len(b)} bytes)")
    for rel, x in m["menu"].items(): ok("clean", now[rel] == x["ours"], f"{rel} is the tested one")
    ok("clean", now["data/switchball.vnr"] == m["vnr"]["patched"], "switchball.vnr is the tested one"); ok("clean", now["PhysXLoader64.dll"] == h(R / "dll/out/PhysXLoader64.dll") and now["PhysXLoader64_original.dll"] == was["PhysXLoader64.dll"], "both DLLs in place")
    allowed = {"PhysXLoader64.dll", "data/switchball.vnr", GLASS, HELP, ROWS, LOAD, *m["menu"]}; t = (H / GLASS).read_text("latin1"); pics = sorted(p.name for p in (R / "pictures").glob("*.png"))
    ok("clean", (H / GLASS).read_bytes().startswith((R / "backup/files" / GLASS).read_bytes()) and t.count("#loadscreen.physx") == len(pics) and all(f"image({p} fill)" in t and h(H / "data/rmlui" / p) == h(R / "pictures" / p) for p in pics), f"loading pictures: {', '.join(pics)}"); ok("clean", {k for k in was if now.get(k) != was[k]} == allowed, "no other game file changed"); print("    new:", *sorted(k for k in now if k not in was and "backup" not in k))
    import xml.dom.minidom as X; q = (H / HELP).read_text("latin1"); d = X.parseString(q); ids = [p.getAttribute("id") for p in d.getElementsByTagName("p")]; ok("clean", ids.count("title25") == ids.count("string_description25") == 1 and len(ids) == len(set(ids)) and "#slevel_tutorial.physx #title25" in q and [l for l in q.splitlines() if l in (o := (R / "backup/files" / HELP).read_text("latin1").splitlines())] == o, "water cannon help window added, the rest of the page untouched")
    q = (H / LOAD).read_text("latin1"); d = X.parseString(q); ids = [e.getAttribute("id") for e in d.getElementsByTagName("*") if e.getAttribute("id")]; new = [l for l in q.splitlines() if l not in (o := (R / "backup/files" / LOAD).read_text("latin1").splitlines())]; (R / "test/out/load").mkdir(exist_ok=True); shutil.copy2(H / LOAD, R / "test/out/load/loadscreen.rml")
    ok("clean", len(ids) == len(set(ids)) and {"loading_physx", "loading_slot7", "loading_level", "loading_slot6"} <= set(ids) and len([l for l in o if l not in q.splitlines()]) == 1 and all("physx" in l.lower() or l in ("<style>", "</style>") for l in new), "the loading page names the PhysX version, and only when it is marked")
    q = (H / ROWS).read_text("latin1"); d = X.parseString(q); ids = [e.getAttribute("id") for e in d.getElementsByTagName("*") if e.getAttribute("id")]; o = (R / "backup/files" / ROWS).read_text("latin1").splitlines(); want = [f"{a}{n}{b}" for n in (7, 8, 9) for a, b in (("ListHeader", ""), ("TooltipChooser", ""), ("Chooser", ""), ("Chooser", "_arrow_left"), ("Chooser", "_arrow_right"), ("Chooser", "_item0"), ("Chooser", "_item1"))]
    left = iter(q.splitlines()); ok("clean", len(ids) == len(set(ids)) and all(w in ids for w in want) and all(l in left for l in o), "settings page: three rows more, nothing else touched"); (H / "physx_water/menu.txt").write_text("water=0\nball=1\n"); run("install", H, BATCH, "nosound"); ok("clean", (H / "physx_water/menu.txt").read_text() == "water=0\nball=1\n", "an update keeps what was picked in the menu")
    c, t = run("remove", H); ok("clean", c == 0 and snap(H) == was and not (H / "physx_water").exists(), "remove leaves the game as Steam delivers it " + t[:0 if c == 0 else 300])
def twice(H, was):
    run("install", H, BATCH, "nosound"); a = snap(H); (H / "physx_water/settings.ini").write_text("tankRate=160"); c, t = run("install", H, BATCH, "nosound"); b = snap(H); b.pop("physx_water/settings.ini"); ok("twice", c == 0 and a == b, "a second install changes nothing")
    c, t = run("remove", H); now = snap(H); ok("twice", c == 0 and now.pop("physx_water/settings.ini", None) and now == was, "remove keeps the player's settings.ini"); c, t = run("remove", H); ok("twice", c == 0 and "nothing to remove" in t, "a second remove does no harm")
def update(H, was):
    run("install", H, BATCH, "nosound"); p = H / "data/rmlui/single_level_ice.rml"; new = (R / "backup/files/data/rmlui/single_level_ice.rml").read_bytes() + b"<!-- new version -->\r\n"; p.write_bytes(new); shutil.copy2(R / "backup/PhysXLoader64.dll", H / "PhysXLoader64.dll")
    c, t = run("install", H, BATCH, "nosound"); ok("update", c == 0 and b"new version" in p.read_bytes() and b'id="Btn7"' in p.read_bytes(), "after an update the new page is patched, not the old one put back"); c, t = run("remove", H); now = snap(H); ok("update", c == 0 and p.read_bytes() == new and {k for k in was if now[k] != was[k]} == {"data/rmlui/single_level_ice.rml"} and len(now) == len(was), "remove keeps the updated page")
def from090(H, was):                              # the first public version on the game, then this one
    old = R / "test/out/v090/SwitchballPhysXSetup.exe"
    if not old.exists(): import zipfile; zipfile.ZipFile(R / "dist/Switchball-PhysX-Mod-v0.9.0.zip").extract("SwitchballPhysXSetup.exe", old.parent)
    c = subprocess.run([str(old), "install", str(H), BATCH, "nosound"], capture_output=True).returncode; ok("from090", c == 0 and "physx" not in (H / GLASS).read_text("latin1").lower(), "0.9.0 is in"); c, t = run("install", H, BATCH, "nosound"); ok("from090", c == 0 and h(H / "PhysXLoader64.dll") == h(R / "dll/out/PhysXLoader64.dll") and "#loadscreen.physx" in (H / GLASS).read_text("latin1"), "this version goes over it")
    c, t = run("remove", H); ok("from090", c == 0 and snap(H) == was, "and removes cleanly")
def foreign(H, was):
    run("install", H, BATCH, "nosound"); shutil.rmtree(H / "physx_water/backup"); a = snap(H); c, t = run("install", H, BATCH, "nosound"); ok("foreign", c == 1 and "Verify" in t and snap(H) == a, "an install without backups is refused and left alone"); c, t = run("remove", H); ok("foreign", c == 1 and "Verify" in t and snap(H) == a, "and so is its removal")
def broken(H, was):
    bad = T / "bad.batch"; bad.write_bytes(os.urandom(4096)); c, t = run("install", H, bad); ok("broken", c == 1 and snap(H) == was, "wrong file: " + t)
    b = bytearray(Path(BATCH).read_bytes()); i = b.find(b"caveworld5hw.vnl"); import struct; a = struct.unpack_from("<I", b, b.rfind(b"data", 0, i) - 12)[0]; b[a + 3000] ^= 0x15; bad.write_bytes(b); c, t = run("install", H, bad); ok("broken", c == 1 and snap(H) == was, "changed level: " + t[-150:]); bad.unlink(); c, t = run("install", T, BATCH); ok("broken", c == 1, "not a game folder: " + t[-80:])
def worlds(H, was):
    c, t = run("close", H); ok("worlds", c == 1 and snap(H) == was, "not without the mod: " + t); run("install", H, BATCH, "nosound"); c, t = run("close", H); ok("worlds", c == 0 and (H / "physx_water/unlock.txt").read_text() == "mine", "close"); c, t = run("open", H); ok("worlds", c == 0 and (H / "physx_water/unlock.txt").read_text() == "all", "open"); print("   ", t.replace("\r\n", " | "))
cases = [clean, twice, update, from090, foreign, broken, worlds]; cases = [c for c in cases if len(sys.argv) < 2 or c.__name__ == sys.argv[1]]
def one(f):
    try: H = stock(f.__name__); f(H, snap(H))
    except Exception as e: ok(f.__name__, False, repr(e))
with ThreadPoolExecutor(7) as x: list(x.map(one, cases))
bad = sum(not c for _, c, _ in out); print(len(out), "checks,", bad, "bad"); shutil.rmtree(T, ignore_errors=True); sys.exit(bool(bad))
