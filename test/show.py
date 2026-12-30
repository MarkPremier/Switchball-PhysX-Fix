"""test/show.py <rva> [end] ... : disassembly with strings and targets resolved"""
import sys,re; import readexe as d
b=d.b
def show(a,z=None):
    z=z or d.fn(a)[1]; print(f'== {a:#x}-{z:#x}')
    for i in d.md.disasm(b[d.off(a):d.off(z)],a):
        m=re.search(r'rip ([+-]) (0x[0-9a-f]+)',i.op_str); q=i.address+i.size+(1 if m[1]=='+' else -1)*int(m[2],16) if m else 0; t=''
        if q:
            try: t=(d.cs(q) or '')[:70]
            except Exception: pass
        print(hex(i.address),i.mnemonic,i.op_str,hex(q) if q else '',repr(t) if t else '')
if __name__=='__main__':
    v=[x.split(':') for x in sys.argv[1:]]
    for x in v: show(*[int(y,16) for y in x])
