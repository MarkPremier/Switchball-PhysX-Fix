"""Add the Switchball (2007) PhysX levels to Switchball HD as bonus tiles in its Ice, Cave, Cloud and Lava menus.
  python swport.py all                  build and install everything; HD's own levels, balls and scores stay as they are
  python swport.py loader               only put in a newly built water DLL
  python swport.py convert caveworld5   build one level only (written to build/)
  python swport.py sounds               decode the 2007 water sounds only
  python swport.py unlock               open all 30 levels in the player's save; "lock" closes what was not earned
  python swport.py restore              put everything back
Uses the player's own 2007 files in original2007/ (not for redistribution)."""
import os, sys, re, struct, json, hashlib, shutil, zlib, subprocess, base64, tempfile, wave
import xml.etree.ElementTree as ET
from pathlib import Path
ROOT = Path(__file__).resolve().parent
HD = Path(os.environ.get("SWB_HD", r"P:\SteamLibrary\steamapps\common\Switchball"))
HDL = HD / "data/bod/common/script/level"; HDT = HD / "data/bod/common/render/texture"
SRC = ROOT / "original2007"; BUILD = Path(os.environ.get("SWB_BUILD", ROOT / "build")); BACK = Path(os.environ.get("SWB_BACKUP", ROOT / "backup")); MAN = BACK / "manifest.json"
WATER = HD / "physx_water"; DLL = HD / "PhysXLoader64.dll"; REAL = HD / "PhysXLoader64_original.dll"; OURS = ROOT / "dll/out/PhysXLoader64.dll"
LEVELS = {"caveworld5": "caveworld5hw", "cloudworld5": "cloudworld5hw", "iceworld6": "iceworld6hw", "lavaworld4": "lavaworld4hw"}
TEX = [p + "_" + n for n in ("watertank", "watertank_tap", "waterwheel", "waterwheel_stand") for p in "dn"]
VNR = HD / "data/switchball.vnr"
MENU = {"cave": 5, "cloud": 5, "ice": 6, "lava": 4}           # world menu: the level its bonus tile starts
SND = {"water_pour": "event_water_pour", "water_cannon": "water_cannon"}      # ours: 2007 name
crc = lambda s: zlib.crc32(s.encode())
sha = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()

def unchain(b):
    o = bytearray(len(b)); p = 0
    for i, c in enumerate(b): o[i] = ((c ^ 2) - p) & 255; p = c
    return bytes(o)

def unpack(b):
    """2007 'VNZ' file -> plain bytes (chained XOR over a predictor indexed by (previous byte << 7) ^ current byte)."""
    if b[:3] != b"VNZ": return unchain(b)
    n = struct.unpack_from("<I", b, 7)[0]; s = unchain(b[11:]); t = bytearray(b" " * 32768); h = i = p = 0; o = bytearray()
    while len(o) < n and i < len(s):
        f = s[i]; i += 1
        for k in range(8):
            if len(o) >= n: break
            if f >> k & 1: c = t[h]
            elif i < len(s): c = s[i]; i += 1; t[h] = c
            else: break
            o.append(c); h = (p << 7) ^ c; p = c
    if n - len(o) > 128: raise SystemExit("texture did not unpack cleanly")
    return bytes(o) + bytes(n - len(o))   # the last bytes are the 1x1 mip levels

def vec(o, k): return [float(o.get(k + "_" + c)) for c in "xyz"]
def par(o): return {p.get("name"): p.get("value") for p in o.findall("properties/param")}
def world(p, c):
    """Child position given in the parent's frame -> level position."""
    v = vec(c, "pos"); ax = [vec(p, k) for k in ("right", "up", "forward")]
    return [vec(p, "pos")[i] + sum(v[j] * ax[j][i] for j in range(3)) for i in range(3)]
def turn(p, v):
    ax = [vec(p, k) for k in ("right", "up", "forward")]
    return [sum(v[j] * ax[j][i] for j in range(3)) for i in range(3)]

def recannon(m):
    """2007 water cannons hang from the barrel; HD's cannon code wants the foot as root (one unit lower)."""
    r = ET.fromstring(m[0]); up = vec(r, "up"); pos = [a - b for a, b in zip(vec(r, "pos"), up)]
    ax = " ".join(f'{k}_{c}="{r.get(k + "_" + c)}"' for k in ("right", "up", "forward") for c in "xyz")
    kid = {c.get("type")[12:]: c for c in r.findall("object")}
    o = [f'    <object type="CANNON_FOOT" id="{r.get("id")}" {ax} ' + " ".join(f'pos_{c}="{v:.6g}"' for c, v in zip("xyz", pos)) + ">", "        <properties>"]
    o += [f'            <param name="{k}" value="{par(r)[k]}" data_type="{t}" />' for k, t in (("behaviour", "string"), ("dynamic", "string"), ("respawn", "bool"))] + ["        </properties>"]
    one = 'right_x="1" right_y="0" right_z="0" up_x="0" up_y="1" up_z="0" forward_x="0" forward_y="0" forward_z="1"'
    o.append(f'        <object type="WATERCANNON_STAND" id="{kid["STAND"].get("id")}" {one} pos_x="0" pos_y="0.24" pos_z="0" />')
    o.append(f'        <object type="WATERCANNON_BARREL" id="{kid["FOOT"].get("id")}" {one} pos_x="0" pos_y="1" pos_z="0" />')
    o.append(f'        <object type="CANNON_LID" id="{kid["LID"].get("id")}" right_x="-1" right_y="0" right_z="0" up_x="0" up_y="1" up_z="0" forward_x="0" forward_y="0" forward_z="-1" pos_x="0" pos_y="0.5" pos_z="0.56" />')
    o.append(f'        <object type="WATERCANNON_TANK" id="{kid["TANK"].get("id")}" right_x="0" right_y="0" right_z="-1" up_x="0" up_y="1" up_z="0" forward_x="1" forward_y="0" forward_z="0" pos_x="0" pos_y="1.47" pos_z="0.08" />')
    return "\n".join(o) + "\n    </object>\n"

TUBES = {"PIPE_GLASS": 2, "PIPE_GLASS_START": 3, "PIPE_GLASS_BEND_SHORT": 4}
def beside(m):
    """Glass tubes stand 0.005 aside: the regular Cloud 5 has 20 of them in the very same places, and the DLL must tell them apart (bulb.cpp)."""
    return f'{m[1]}{float(m[2]) + 0.005:.6g}"'
TUBE = re.compile(r'(<object type="PIPE_GLASS(?:_START|_BEND_SHORT)?" [^>]*? pos_x=")([^"]*)"')

def water(name, old):
    """Everything the water DLL needs, as plain lines in level units."""
    root = ET.fromstring(old); objs = root.findall("object"); by = {o.get("id"): o for o in objs}
    f3 = lambda v: " ".join(f"{x:.6g}" for x in v)
    L = [f"level {name}", f"world {name[:name.index('world')]}"]; nd = 0
    for e in (o for o in objs if o.get("type") == "FLUID_EMITTER"):
        own = by[par(e)["attached_to_id"]]; eid = e.get("id")
        if own.get("type") == "WATERTANK":
            tap = own.find("object"); L.append(f"tank {own.get('id')} {f3(vec(own, 'pos'))} {int(par(own)['open'] == 'true')} {f3(world(own, tap))} {f3(vec(own, 'right'))} {f3(vec(own, 'up'))}")
        else:
            up = vec(own, "up"); foot = [a - b for a, b in zip(vec(own, "pos"), up)]
            L.append(f"cannon {own.get('id')} {f3(foot)} {par(own)['behaviour']} {f3(vec(own, 'pos'))} {f3(vec(own, 'forward'))} {f3(up)} {f3(world(own, [c for c in own if c.get('type') == 'WATERCANNON_TANK'][0]))}")
        L.append(f"emitter {eid} {f3(vec(e, 'pos'))} {f3(vec(e, 'right'))} {f3(vec(e, 'up'))} {par(e)['particle_lifetime']}")
        for x in objs:
            if x.get("type") == "FLUID_DRAIN" and par(x)["attached_to_id"] in (eid, own.get("id")):
                nd += 1; L.append("drain " + " ".join(f3([c * (0.125 if k != "pos" else 1) for c in vec(x, k)]) for k in ("pos", "right", "up", "forward")))
    assert nd == sum(o.get("type") == "FLUID_DRAIN" for o in objs)
    for o in objs:
        if o.get("type") in TUBES: p = vec(o, "pos"); p[0] += 0.005; L.append(f"tube {TUBES[o.get('type')]} {f3(p)} {f3(vec(o, 'right'))} {f3(vec(o, 'up'))}")
    gears = [o for o in objs if o.get("type") == "WATERWHEEL_GEARWHEEL"]
    for s in (o for o in objs if o.get("type") == "WATERWHEEL_STAND"):
        p = par(s); k = {c.get("type"): c for c in s.findall("object")}; ax = vec(s, "forward")
        L.append(f"wheel {s.get('id')} {f3(world(s, k['WATERWHEEL']))} {f3(ax)} {f3(vec(by[p['trigger_id']], 'pos'))} {p.get('object_to_activate', '0')}")
        if "WATERWHEEL_GEARWHEEL" in k:
            q = world(s, k["WATERWHEEL_GEARWHEEL"]); L.append(f"gear {f3(q)} {f3(ax)} 1"); left = [vec(g, "pos") for g in gears]; sg = 1
            while left:                                  # walk along the chain, every neighbour turns the other way
                n = min(left, key=lambda v: sum((a - b) ** 2 for a, b in zip(v, q)))
                left.remove(n); sg = -sg; q = n; L.append(f"gear {f3(q)} {f3(ax)} {sg}")
    w = name[:name.index("world")]
    pm = lambda t: {m[1]: [re.search(r'\b%s\s*=\s*"([^"]*)"' % k, m[0])[1] for k in ("static_friction", "dynamic_friction", "restitution")] for m in re.finditer(r'<physic_material\b[^>]*?str_id\s*=\s*"(\w+)".*?/>', t, re.S)}
    q = SRC / f"text/resource/{w}world/setup"; hw = pm((q / "physic_hw.vnp").read_text("latin1")); sw = pm((q / "physic.vnp").read_text("latin1"))
    hd = pm((HD / f"data/bod/{w}_world/script/physic.vnp").read_text("latin1"))
    for k, v in hw.items():                              # only the surfaces that the 2007 game changed for PhysX levels
        if v != sw.get(k) and k in hd: L.append(f"friction {k} {' '.join(hd[k])} {v[0]} {v[1]}")
    return "\n".join(L) + "\n"

# The gyrocopter that ends Lava 4 heads for waypoint 2818, which the 2007 file does not have; HD would fly it to the middle of the level.
# This is where the one in the regular Lava 4 goes: 160.375 units ahead and 1.11 up.
EXIT = """    <object type="WAYPOINT" id="2818" right_x="1" right_y="0" right_z="0" up_x="0" up_y="1" up_z="0" forward_x="0" forward_y="0" forward_z="1" pos_x="-207" pos_y="7.4416" pos_z="-63.6024">
        <properties>
            <param name="dynamic" value="default" data_type="string" />
            <param name="respawn" value="false" data_type="bool" />
        </properties>
    </object>
"""

def convert(name):
    old = (SRC / "text/v-nuke/level" / (LEVELS[name] + ".vnl")).read_text("latin1").replace("\r\n", "\n")
    hd = (HDL / (name + ".vnl")).read_text("latin1").replace("\r\n", "\n")
    head = re.search(r"<properties>.*?</properties>", hd, re.S).group()      # HD world name and light
    t = re.sub(r"<properties>.*?</properties>", lambda m: head, old, count=1, flags=re.S)
    t, nf = re.subn(r'[ \t]*<object type="FLUID_\w+"[^>]*?(?:/>|>.*?</object>)\n', "", t, flags=re.S)
    k = [0]
    def spawn(m):
        b = m.group()
        if 'name="first_spawnpoint" value="true"' in b: n = 0
        else: k[0] += 1; n = k[0]
        return re.sub(r'([ \t]*)(<param name="powerball_can_spawn")', lambda q: f'{q[1]}<param name="order_number" value="{n}" data_type="int" />\n{q[1]}{q[2]}', b)
    t = re.sub(r'<object type="PLAYER_SPAWNPOINT".*?</object>', spawn, t, flags=re.S)
    t = re.sub(r'    <object type="WATERCANNON_BARREL".*?\n    </object>\n', recannon, t, flags=re.S); t = TUBE.sub(beside, t)
    exits = 'name="first_waypoint_id" value="2818"' in t and 'id="2818"' not in t
    if exits: t = t.replace("</level>", EXIT + "</level>")
    a, b = ET.fromstring(old), ET.fromstring(t)
    assert len(a.findall("object")) - len(b.findall("object")) == nf - exits and "FLUID_" not in re.sub("fluid_", "", t)
    ids = [o.get("id") for o in b.findall("object")]
    print(f"{name}: {len(ids)} objects kept, {nf} fluid objects removed, duplicate ids: {len(ids) - len(set(ids))}")
    BUILD.mkdir(exist_ok=True); out = BUILD / (name + ".vnl"); out.write_bytes(t.replace("\n", "\r\n").encode("latin1"))
    side = water(name, old); (BUILD / (name + ".water.txt")).write_text(side); print("   ", ", ".join(f"{sum(l.startswith(k + ' ') for l in side.splitlines())} {k}" for k in ("tank", "cannon", "emitter", "drain", "wheel", "gear", "tube", "friction")))
    for x in TEX:
        f = SRC / f"packed/resource/common/graphic/texture/{x}.dds"; r = unpack(f.read_bytes())
        assert r[:4] == b"DDS "; (BUILD / (x + ".dds")).write_bytes(r)
    return out

def sounds():
    """The two 2007 water sounds as plain WAV files. Edge, which every Windows has, does the Ogg decoding."""
    need = [k for k in SND if not (BUILD / (k + ".wav")).exists()]
    if not need: return
    BUILD.mkdir(exist_ok=True); ogg = {k: unpack((SRC / f"packed/resource/common/sound/{SND[k]}.ogg").read_bytes()) for k in need}
    edge = next((p for p in (Path(os.environ.get(v, "")) / "Microsoft/Edge/Application/msedge.exe" for v in ("ProgramFiles(x86)", "ProgramFiles")) if p.exists()), None)
    if not edge: raise SystemExit("Microsoft Edge is needed to decode the 2007 water sounds")
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        for k, b in ogg.items():
            assert b[:4] == b"OggS" and b[28:35] == b"\x01vorbis", k
            rate = struct.unpack_from("<I", b, 40)[0]; want = struct.unpack_from("<q", b, b.rfind(b"OggS") + 6)[0]
            (Path(t) / "a.html").write_text("""<body>wait<script>(async()=>{try{const b=Uint8Array.from(atob("%s"),c=>c.charCodeAt(0));const a=await new OfflineAudioContext(1,1,%d).decodeAudioData(b.buffer);
const f=a.getChannelData(0),o=new Uint8Array(f.length*2),v=new DataView(o.buffer);for(let i=0;i<f.length;i++)v.setInt16(2*i,Math.max(-32768,Math.min(32767,Math.round(f[i]*32767))),true);
let s="";for(let i=0;i<o.length;i+=8190)s+=btoa(String.fromCharCode(...o.subarray(i,i+8190)));document.body.textContent="PCM:"+s+":END"}catch(e){document.body.textContent="failed "+e}})()</script>""" % (base64.b64encode(b).decode(), rate))
            out = subprocess.run([str(edge), "--headless=new", "--disable-gpu", "--no-first-run", f"--user-data-dir={t}\\p", "--virtual-time-budget=20000", "--dump-dom", (Path(t) / "a.html").as_uri()], capture_output=True, text=True, timeout=90).stdout
            m = re.search(r"PCM:([A-Za-z0-9+/=]+):END", out)
            if not m: raise SystemExit(f"{k}: Edge could not decode it")
            pcm = base64.b64decode(m[1]); assert abs(len(pcm) // 2 - want) < 3000, (k, len(pcm) // 2, want)
            with wave.open(str(BUILD / (k + ".wav")), "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate); w.writeframes(pcm)
            print("decoded", k, len(pcm) // 2, "samples")

def closed():
    if "switchball.exe" in subprocess.run(["tasklist"], capture_output=True, text=True).stdout.lower(): raise SystemExit("close Switchball HD first")

def register(man):
    """HD only finds files listed in switchball.vnr; the key is crc32(type + '_' + name)."""
    bak = BACK / "switchball.vnr"
    if "vnr" not in man:
        if bak.exists(): raise SystemExit("registry backup exists but is not in the manifest; check it first")
        shutil.copy2(VNR, bak); assert sha(VNR) == sha(bak); man["vnr"] = {"original": sha(bak)}; MAN.write_text(json.dumps(man, indent=1))
    t = bak.read_bytes().decode("latin1")
    m = re.search(r'(<resources_b11_r0 .*?<container bid="0" pid="%d" number_resources=")(\d+)(">\r\n)(.*?)(\t</container>)' % crc("common"), t, re.S)
    stamp = re.search(r'thi="\d+" tlo="\d+"', m[4])[0]
    new = "".join(f'\t\t<data rid="{crc("render_texture_" + x)}" tid="{crc("dds")}" {stamp}/>\r\n' for x in TEX if f'rid="{crc("render_texture_" + x)}"' not in m[4])
    t = t[:m.start()] + m[1] + str(int(m[2]) + new.count("<data")) + m[3] + m[4] + new + m[5] + t[m.end():]
    VNR.write_bytes(t.encode("latin1")); man["vnr"]["patched"] = sha(VNR); MAN.write_text(json.dumps(man, indent=1))
    print("registered", new.count("<data"), "textures")

def keep(man, group, rel):
    """Back up one game file the first time it is changed."""
    tgt, bak = HD / rel, BACK / "files" / rel; g = man.setdefault(group, {})
    if rel not in g:
        if bak.exists() and sha(bak) != sha(tgt): raise SystemExit(f"{bak} exists but is not in the manifest; check it first")
        bak.parent.mkdir(parents=True, exist_ok=True); shutil.copy2(tgt, bak); assert sha(tgt) == sha(bak); g[rel] = {"original": sha(bak)}; save(man)
    assert sha(bak) == g[rel]["original"]
    if sha(tgt) not in g[rel].values(): raise SystemExit(f"{tgt} was changed by something else (a game update?); check it first")
    return tgt, bak

def save(man): MAN.write_text(json.dumps(man, indent=1))

def tidy(man):
    """Earlier versions of this mod replaced HD's own levels and ball values. Put those back for good."""
    for n, h in list(man.get("levels", {}).items()):
        bak = BACK / (n + ".vnl"); assert sha(bak) == h; tgt = HDL / (n + ".vnl")
        if sha(tgt) != h: shutil.copy2(bak, tgt); print("HD's own level is back in", n)
        w = WATER / (n + ".txt")
        if n not in LEVELS and w.exists() and sha(w) == man.get("water", {}).get(w.name): w.unlink(); del man["water"][w.name]
        del man["levels"][n]; save(man)
    for rel, h in list(man.get("files", {}).items()):
        bak = BACK / "files" / rel; assert sha(bak) == h
        if sha(HD / rel) != h: shutil.copy2(bak, HD / rel); print("HD's own values are back in", rel)
        del man["files"][rel]; save(man)

def put(man, src, name):
    d = WATER / name; d.parent.mkdir(parents=True, exist_ok=True); shutil.copyfile(src, d); man.setdefault("water", {})[name] = sha(d); save(man)

def menus(man):
    """A seventh tile at the end of a world's level menu; the row moves half a tile to the left to stay centred."""
    for w, n in MENU.items():
        rel = f"data/rmlui/single_level_{w}"
        tgt, bak = keep(man, "menu", rel + ".rml"); t = bak.read_bytes().decode("latin1"); one = lambda a, b: (t.count(a) == 1 or sys.exit(f"{tgt.name} is not the expected page")) and t.replace(a, b)
        tip = f'\t<p id="TooltipBtn6" class="vc">'; btn = '\t<div id="Btn6" class="skin-AchievementButton">'; art = '\t<div id="level_6"></div>'; lab = '\t<div id="complete_6"></div>'
        t = one(tip, f'\t<p id="TooltipBtn7" class="vc"><span>PhysX bonus: Level {n} with the 2007 water</span></p>\r\n' + tip); t = one(btn, '\t<div id="Btn7" class="skin-AchievementButton"><div class="shine"></div></div>\r\n' + btn)
        t = one(art, '\t<div id="level_7"></div>\r\n' + art); t = one(lab, '\t<div id="Btn7_label" class="ach-label"><span>PhysX</span></div>\r\n' + lab); new = t.encode("latin1"); man["menu"][rel + ".rml"]["ours"] = hashlib.sha256(new).hexdigest(); save(man); tgt.write_bytes(new)
        tgt, bak = keep(man, "menu", rel + ".rcss"); t = bak.read_bytes().decode("latin1"); rule = lambda i: re.search(r"#%s\r\n\{\r\n.*?\r\n\}\r\n" % i, t, re.S)
        extra = "\r\n/* PhysX bonus level */\r\n"
        for old, i, more in (("Btn6", "Btn7", ""), ("level_6", "level_7", ""), ("Btn6_label", "Btn7_label", ""), ("TooltipBtn6", "TooltipBtn7", "\tcolor: #fff4dfff;\r\n")):
            r = rule(old)[0].replace("#" + old, "#" + i, 1)
            if i == "Btn7_label": r = r.replace("\tdisplay: none;\r\n", "")
            if not i.startswith("Tooltip"): r = re.sub(r"left: (\d+)px", lambda m: f"left: {int(m[1]) + 88}px", r)
            else: r = r.replace("\tcolor: #0f0f0fff;\r\n", more)
            extra += r + "\r\n"
        def shift(m): return re.sub(r"left: (\d+)px", lambda q: f"left: {int(q[1]) - 88}px", m[0], count=1)
        t, k = re.subn(r"#(?:Btn|level_|lock_|complete_|gold_|silver_|bronze_)[1-6](?:_label)?\r\n\{.*?\}", shift, t, flags=re.S)
        if k != 48: raise SystemExit(f"{tgt.name} is not the expected page ({k})")
        new = (t + extra).encode("latin1"); man["menu"][rel + ".rcss"]["ours"] = hashlib.sha256(new).hexdigest(); save(man); tgt.write_bytes(new)
    print("bonus tiles in", ", ".join(MENU))

def install():
    closed(); BACK.mkdir(exist_ok=True); man = json.loads(MAN.read_text()) if MAN.exists() else {"added": {}}
    tidy(man); sounds()
    for n in LEVELS: out = convert(n); put(man, out, f"levels/{n}.vnl"); put(man, BUILD / (n + ".water.txt"), n + ".txt")
    for k in SND: put(man, BUILD / (k + ".wav"), k + ".wav")
    for x in TEX:
        d = HDT / (x + ".dds")
        if d.exists() and d.name not in {Path(k).name for k in man["added"]}: continue
        man["added"][str(d)] = sha(BUILD / (x + ".dds")); save(man); shutil.copyfile(BUILD / (x + ".dds"), d)
    register(man); menus(man); loader()

def loader():
    """The water DLL takes the place of PhysXLoader64.dll and passes everything on to the real one beside it."""
    closed(); man = json.loads(MAN.read_text()); bak = BACK / "PhysXLoader64.dll"
    if "loader" not in man:
        if bak.exists() or REAL.exists(): raise SystemExit("a loader backup exists but is not in the manifest; check it first")
        shutil.copy2(DLL, bak); assert sha(DLL) == sha(bak); man["loader"] = {"original": sha(bak)}
    assert sha(bak) == man["loader"]["original"]
    if sha(DLL) not in (man["loader"]["original"], man["loader"].get("ours")): raise SystemExit("PhysXLoader64.dll was changed by something else (a game update?); check it first")
    man["loader"]["ours"] = sha(OURS); MAN.write_text(json.dumps(man, indent=1))
    shutil.copy2(bak, REAL); shutil.copyfile(OURS, DLL); print("installed the water DLL | backup", bak)

def unlock(how):
    """The DLL opens ("all") or closes ("mine") the levels the next time the page with the five worlds is shown; the game saves that itself."""
    closed()
    if not REAL.exists(): raise SystemExit("the PhysX levels are not installed; run Install PhysX levels.bat first")
    for i, s in enumerate(sorted(Path(r"C:\Program Files (x86)\Steam\userdata").glob("*/1588760/remote/user.cfg"))):
        d = BACK / "save" / f"{i}_{sha(s)[:12]}_user.cfg"; d.parent.mkdir(parents=True, exist_ok=True)
        if not d.exists(): shutil.copy2(s, d); print("copied your save to", d)
    (WATER / "unlock.txt").write_text(how)
    print("all 30 levels open" if how == "all" else "only the levels you earned stay open", "the next time you open Single Player")

def restore():
    closed()
    man = json.loads(MAN.read_text()); tidy(man)
    for rel, h in man.get("menu", {}).items():
        bak = BACK / "files" / rel; assert sha(bak) == h["original"]
        if sha(HD / rel) == h.get("ours"): shutil.copy2(bak, HD / rel); print("restored", rel)
    if "vnr" in man:
        assert sha(BACK / "switchball.vnr") == man["vnr"]["original"]; shutil.copy2(BACK / "switchball.vnr", VNR); print("restored switchball.vnr")
    if "loader" in man:
        bak = BACK / "PhysXLoader64.dll"; assert sha(bak) == man["loader"]["original"]
        if sha(DLL) == man["loader"].get("ours"): shutil.copy2(bak, DLL); print("restored PhysXLoader64.dll")
        if REAL.exists() and sha(DLL) == man["loader"]["original"]: REAL.unlink()
    for p, h in man.get("water", {}).items():
        p = WATER / ("levels" if p.startswith("levels/") else "") / Path(p).name      # by name only, so a scratch copy can never reach the real game
        if p.exists() and sha(p) == h: p.unlink()
    if (WATER / "levels").exists() and not any((WATER / "levels").iterdir()): (WATER / "levels").rmdir()
    if WATER.exists():
        [(WATER / k).unlink(missing_ok=True) for k in ("log.txt", "unlock.txt", "my_unlocks.txt")]
        if not any(WATER.iterdir()): WATER.rmdir()
    for p, h in man["added"].items():
        p = HDT / Path(p).name
        if p.exists() and sha(p) == h: p.unlink(); print("removed", p)

if __name__ == "__main__":
    c = sys.argv[1:]
    if c[:1] == ["convert"]: convert(c[1])
    elif c == ["sounds"]: sounds()
    elif c == ["all"]: install()
    elif c == ["loader"]: loader()
    elif c == ["restore"]: restore()
    elif c == ["unlock"]: unlock("all")
    elif c == ["lock"]: unlock("mine")
    else: print(__doc__)
