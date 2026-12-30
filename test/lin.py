"""python test/lin.py start end : straight listing of switchball.exe between two addresses"""
import sys,re,struct; sys.path.insert(0,'test'); import readexe as d
a,z=int(sys.argv[1],16),int(sys.argv[2],16)
for i in d.md.disasm(d.b[d.off(a):d.off(z)],a):
    m=re.search(r'rip ([+-]) (0x[0-9a-f]+)',i.op_str); s=''
    if m: q=i.address+i.size+(1 if m[1]=='+' else -1)*int(m[2],16); s=f'; {q:#x} {d.EX.get(q) or d.cs(q) or ""}'
    print(f'{i.address:#x} {i.mnemonic} {i.op_str} {s}'[:110])
