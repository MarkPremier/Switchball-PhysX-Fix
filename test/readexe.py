"""python test/dis.py <rva hex> [max bytes]... : disassembles functions of switchball.exe; v:<rva> dumps a table of code pointers"""
import struct,capstone,re,sys
b=open('P:/SteamLibrary/steamapps/common/Switchball/switchball.exe','rb').read(); pe=struct.unpack_from('<I',b,60)[0]; n=struct.unpack_from('<H',b,pe+6)[0]; o=pe+24+struct.unpack_from('<H',b,pe+20)[0]; S=[struct.unpack_from('<8s4I',b,o+40*i) for i in range(n)]; BASE=struct.unpack_from('<Q',b,pe+48)[0]
def off(r):
    for nm,vs,va,rs,ra in S:
        if va<=r<va+vs: return r-va+ra
def cs(t):
    try: s=b[off(t):off(t)+70].split(b'\0')[0]; return s.decode() if len(s)>3 and s.isascii() and s.decode().isprintable() else ''
    except Exception: return ''
EX={}; e=struct.unpack_from('<I',b,pe+24+112)[0]
if e: d=struct.unpack_from('<11I',b,off(e)); EX={struct.unpack_from('<I',b,off(d[7])+4*struct.unpack_from('<H',b,off(d[9])+2*i)[0])[0]:cs(struct.unpack_from('<I',b,off(d[8])+4*i)[0]) for i in range(d[6])}
pd=[s for s in S if s[0].startswith(b'.pdata')][0]; F=[struct.unpack_from('<3I',b,pd[4]+12*i) for i in range(pd[1]//12)]
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_64)
def fn(r): return next(((x[0],x[1]) for x in F if x[0]<=r<x[1]),(r,r+64))
def dis(r,mx=700):
    a,z=fn(r); print(f'== {a:#x}-{z:#x}')
    for i in md.disasm(b[off(a):off(a)+min(z-a,mx)],a):
        m=re.search(r'rip ([+-]) (0x[0-9a-f]+)',i.op_str); q=i.address+i.size+(1 if m[1]=='+' else -1)*int(m[2],16) if m else (int(i.op_str,16) if i.mnemonic in('call','jmp') and i.op_str.startswith('0x') else 0)
        print(f'{i.address:#x} {i.mnemonic} {i.op_str}'+(f'  ; {q:#x} {EX.get(q) or cs(q)}' if q else ''))
if __name__=='__main__':
    for a in sys.argv[1:]:
        if a=='x': [print(hex(r),k) for r,k in sorted(EX.items()) if 'FACT' in k and ('WaveBank' in k or 'SoundBank' in k)]
        elif a[:2]=='v:': t=int(a[2:],16); [print(f'+{8*i:#x} {struct.unpack_from("<Q",b,off(t)+8*i)[0]-BASE:#x}') for i in range(40)]
        else: r,_,m=a.partition(','); dis(int(r,16),int(m or 700))
