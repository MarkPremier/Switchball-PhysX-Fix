"""python test/immref.py : fast byte scan of switchball.exe's code for cloth-drawing constants and for calls to given functions (hex args)"""
import sys,re,struct
b=open('P:/SteamLibrary/steamapps/common/Switchball/switchball.exe','rb').read(); pe=struct.unpack_from('<I',b,60)[0]; n=struct.unpack_from('<H',b,pe+6)[0]; o=pe+24+struct.unpack_from('<H',b,pe+20)[0]
for i in range(n):
    s=b[o+40*i:o+40*i+40]
    if s[:5]==b'.text': vs,va,rs,rp=struct.unpack_from('<4I',s,8); T=b[rp:rp+rs]
for a in sys.argv[1:]:
    k,v=a.split(':'); v=int(v,16)
    if k=='imm': print(a,[hex(va+m.start()) for m in re.finditer(re.escape(struct.pack('<I',v)),T)][:40])
    if k=='call': print(a,[hex(va+m.start()) for m in re.finditer(b'[\xe8\xe9]',T) if m.start()+5<=len(T) and va+m.start()+5+struct.unpack_from('<i',T,m.start()+1)[0]==v][:40])
    if k=='lea': print(a,[hex(va+i-3) for i in range(3,len(T)-4) if T[i-3] in(0x48,0x4c) and T[i-2]==0x8d and va+i+4+struct.unpack_from('<i',T,i)[0]==v][:40])
