"""python test/compare2007.py : every physics value of the objects and surfaces in the four PhysX levels, 2007 against HD (and what a level then gets)"""
import re, sys, xml.etree.ElementTree as ET
from pathlib import Path
R = Path(__file__).resolve().parent.parent; sys.path.insert(0, str(R)); import swport as S
at = lambda t: dict(re.findall(r'(\w+)\s*=\s*"([^"]*)"', t))
def setups(fs):
    r = {}
    for f in fs:
        for m in re.finditer(r'<actor_setup\s+str_id\s*=\s*"(\w+)"\s*>(.*?)</actor_setup>', re.sub(r"<!--.*?-->", "", f.read_text("latin1"), flags=re.S), re.S):
            g = re.search(r"<physic\b(.*?)/>", m[2], re.S); r[m[1]] = at(g[1]) if g else {}
    return r
T = S.SRC / "text/resource"; old = setups([T / "shared1/setup/actor.vna", T / "shared2/setup/actor.vna"]); new = setups([S.HD / f"data/bod/{x}/script/actor.vna" for x in ("shared1", "shared2")])
mats = lambda f: {a["str_id"]: a for a in (at(m[1]) for m in re.finditer(r"<physic_material\b(.*?)/>", f.read_text("latin1"), re.S))}
def num(a, b):
    try: return abs(float(a) - float(b)) < 1e-6
    except (TypeError, ValueError): return a == b
use = {}
for l, h in S.LEVELS.items():
    for o in ET.parse(S.SRC / "text/v-nuke/level" / (h + ".vnl")).getroot().iter("object"): use.setdefault(o.get("type"), {}).setdefault(l[:-1].replace("world", ""), 0); use[o.get("type")][l[:-1].replace("world", "")] += 1
print("== objects"); same = 0
for t in sorted(use):
    a, b = old.get(t), new.get(t)
    if a is None and b is None: print(f"{t}: in neither file {use[t]}"); continue
    if a is None or b is None: print(f"{t}: only in {'HD' if a is None else '2007'} {use[t]}"); continue
    d = {k: (a.get(k), b.get(k)) for k in {*a, *b} if not num(a.get(k), b.get(k))}
    if d: print(f"{t} {use[t]}: " + "; ".join(f"{k} {x} -> {y}" for k, (x, y) in sorted(d.items())))
    else: same += 1
print(same, "types the same")
for w in S.MENU:
    a = mats(T / f"{w}world/setup/physic_hw.vnp"); b = mats(S.HD / f"data/bod/{w}_world/script/physic.vnp"); print("== surfaces", w)
    for k in sorted({*a} | {*b}):
        if k not in a or k not in b: print(f"  {k} only in {'2007' if k in a else 'HD'}"); continue
        d = {q: (a[k].get(q), b[k].get(q)) for q in {*a[k], *b[k]} if not num(a[k].get(q), b[k].get(q))}
        if d: print(f"  {k}: " + "; ".join(f"{q} {x} -> {y}" for q, (x, y) in sorted(d.items())))
