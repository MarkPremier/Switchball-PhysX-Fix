"""Writes the collision shapes of a converted level for harness.exe: python test/export_scene.py iceworld6"""
import re, struct, sys, xml.etree.ElementTree as ET
from pathlib import Path
R = Path(__file__).resolve().parent.parent; sys.path.insert(0, str(R)); import swport as S
P = S.HD / "data/bod/common/physic/model"
vna = "".join((S.HD / f"data/bod/{x}/script/actor.vna").read_text("latin1") for x in ("shared1", "shared2"))
setup = {}
for m in re.finditer(r'<actor_setup str_id\s*=\s*"(\w+)">(.*?)</actor_setup>', vna, re.S):
    g = re.search(r'<physic\b(.*?)/>', m[2], re.S)
    if g: setup[m[1]] = dict(re.findall(r'(\w+)\s*=\s*"([^"]*)"', g[1]))
def mats(w):
    t = (S.HD / f"data/bod/{w}_world/script/physic.vnp").read_text("latin1"); r = {}
    for m in re.finditer(r'<physic_material\b(.*?)/>', t, re.S): a = dict(re.findall(r'(\w+)\s*=\s*"([^"]*)"', m[1])); r[a["str_id"]] = a
    return r
def main(name):
    root = ET.parse(S.BUILD / (name + ".vnl")).getroot(); M = mats(name[:name.index("world")]); meshes = {}; inst = []
    def add(o, par, fc, dyn):
        t = o.get("type"); r, u, f = (S.vec(o, k) for k in ("right", "up", "forward")); p = S.vec(o, "pos")
        if par is not None: r, u, f = (S.turn(par, v) for v in (r, u, f)); p = S.world(par, o)
        q = S.par(o); fc = q.get("fluid_collision", "false") == "true"; dy = q.get("dynamic", "default")
        s = setup.get(t); fn = P / f"rm_{t.lower()}.phm"
        if s and fn.exists():
            mat = s["material"]; moving = not mat.endswith("_STATIC") and dy != "false"
            if t == "WATERCANNON_TANK": moving = True                # as after the actor.vna change
            grp = (13 if moving else 12) if fc else int(s["collision_group_id"])
            a = M.get(mat) or M.get(mat + "_STATIC") or M["WOOD_GENERAL"]
            i = meshes.setdefault(t, len(meshes)); kind = {"COLLISION_BOX": 1, "COLLISION_SPHERE": 2, "COLLISION_CONVEX": 3}.get(s["collision_object"], 0)
            inst.append(struct.pack("<iiiifff12f", i, kind, grp, moving, float(a["density"]), float(a["static_friction"]), float(a["dynamic_friction"]), *r, *u, *f, *p))
        for c in o.findall("object"):
            w = ET.Element("object", dict(type=t)); 
            for k, v in zip(("right", "up", "forward", "pos"), (r, u, f, p)):
                for ax, x in zip("xyz", v): w.set(f"{k}_{ax}", repr(x))
            add(c, w, fc, dyn)
    for o in root.findall("object"): add(o, None, False, True)
    b = struct.pack("<ii", len(meshes), len(inst))
    for t in meshes:
        d = (P / f"rm_{t.lower()}.phm").read_bytes(); ni, nv = struct.unpack_from("<II", d, 42); b += struct.pack("<32sii", t.encode()[:31], nv, ni) + d[50:50 + 12 * nv + 2 * ni]
    out = R / "test/out"; out.mkdir(exist_ok=True); (out / (name + ".scene")).write_bytes(b + b"".join(inst)); print(name, len(meshes), "shapes", len(inst), "bodies")
for n in sys.argv[1:] or S.LEVELS: main(n)
