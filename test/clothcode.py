"""Finds the functions of switchball.exe that call PhysX cloth functions; with addresses, prints those functions."""
import sys,re,struct; sys.path.insert(0,'test'); import readexe as d
T=d.S[0][2]; c=d.b[d.off(T):d.off(T)+d.S[0][3]]
def calls(slot):
    out=set()
    for m in re.finditer(rb'\xff[\x90-\x97]'+re.escape(struct.pack('<I',slot)),c): out.add((hex(d.fn(T+m.start())[0]),hex(T+m.start())))
    return sorted(out)
def f(r):
    a,z=d.fn(r); print(f'== {a:#x}-{z:#x}')
    for i in d.md.disasm(d.b[d.off(a):d.off(z)],a):
        if i.mnemonic=='nop': continue
        m=re.search(r'rip ([+-]) (0x[0-9a-f]+)',i.op_str); s=''
        if m:
            q=i.address+i.size+(1 if m[1]=='+' else -1)*int(m[2],16); s=d.EX.get(q) or d.cs(q) or ''; o=d.off(q)
            if not s and o and o+4<=len(d.b) and 'xmm' in i.op_str: s='%g'%struct.unpack_from('<f',d.b,o)[0]
            s=f'; {q:#x} {s}'
        print(f'{i.address:#x} {i.mnemonic} {i.op_str} {s}'[:125])
if len(sys.argv)>1:
    for a in sys.argv[1:]: f(int(a,16))
else:
    for n,s in (('createCloth',0x420),('releaseCloth',0x428),('createClothMesh',0xa8),('attachVertexToGlobal',0x110),('attachToShape',0xf0),('attachColliding',0xf8),('attachVertexToShape',0x108),('tearVertex',0x148),('setFlags',0x2f0)): r=calls(s); print(n,len(r),r[:10])
