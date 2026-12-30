"""python test/xref.py rva... : who calls these functions, and vtables that hold them; rtti:<text> lists a class's vtable"""
import sys,struct,re; sys.path.insert(0,'test'); import readexe as d
b=d.b; T=d.S[0][2]; c=b[d.off(T):d.off(T)+d.S[0][3]]
va=lambda o:next(s[2]+o-s[4] for s in d.S if s[4]<=o<s[4]+s[3])
base=struct.unpack_from('<Q',b,struct.unpack_from('<I',b,0x3c)[0]+48)[0]
for a in sys.argv[1:]:
    if a.startswith('rtti:'):
        for m in re.finditer(re.escape(a[5:].encode()),b):
            s=b.rfind(b'.?A',0,m.start()+4); td=va(s)-16
            for q in re.finditer(re.escape(struct.pack('<I',td)),b):
                try: col=va(q.start())-12
                except StopIteration: continue
                for v in re.finditer(re.escape(struct.pack('<Q',base+col)),b):
                    vt=v.start()+8; L=[]
                    while len(L)<40:
                        x=struct.unpack_from('<Q',b,vt+8*len(L))[0]-base
                        if not T<=x<T+len(c): break
                        L.append(hex(x))
                    print(b[s:s+50].split(b'\0')[0],'vtable',hex(va(vt)),L)
        continue
    r=int(a,16); out=[]
    for m in re.finditer(rb'[\xe8\xe9]',c):
        if m.start()+5<=len(c) and T+m.start()+5+struct.unpack_from('<i',c,m.start()+1)[0]==r: out.append((hex(T+m.start()),hex(d.fn(T+m.start())[0])))
    print(a,'called from',out,'pointer at',[hex(va(m.start())) for m in re.finditer(re.escape(struct.pack('<Q',base+r)),b)])
