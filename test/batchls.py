"""python -I test/batchls.py a.batch : entries of a 2007 archive, read-only"""
import sys, struct, re
b=open(sys.argv[1],'rb').read(); n=struct.unpack_from('<I',b,0x20)[0]; o=0x24; N=[]
for _ in range(n):
    a,s,l=struct.unpack_from('<3I',b,o); N.append((b[o+12:o+12+l].decode('latin1').rstrip('\0'),s)); o+=12+l
print(sys.argv[1],len(b),'files',n); L=[x for x in N if x[0].lower().endswith('.vnl')]; print('levels',len(L),[re.split(r'[\\/]',x[0])[-1] for x in L])
print('water files',[x[0] for x in N if re.search(r'hw|fluid|water',x[0],re.I)][:40])
