"""test/planks.py <frames>: where trough water is around Cave 5's three planks"""
import sys,struct,numpy as np
b=open(sys.argv[1],'rb').read(); i=0; fr=[]
while i<len(b): t,n=struct.unpack_from('<ii',b,i); fr.append(np.frombuffer(b,'<f4',n*8,i+8).reshape(-1,8)); i+=8+32*n
fr=fr[len(fr)//2:]; m=len(fr); a=np.concatenate(fr); a=a[(a[:,2]<32)&(a[:,0]>8)]; T=-8.339
on=a[(a[:,0]>14.37)&(a[:,0]<15.39)&(a[:,2]>18.64)&(a[:,2]<20.64)&(a[:,1]>T-.02)&(a[:,1]<T+.5)&~((a[:,0]>15.1)&(a[:,1]>T+.1)&(a[:,2]>20.05))]
lo=a[(a[:,1]<T-.1)&(a[:,1]>T-.45)]; gap=((lo[:,0]>14.95)&(lo[:,0]<15.13)|(lo[:,0]>14.6)&(lo[:,0]<14.77))&(lo[:,2]>18.64)&(lo[:,2]<20.64); dk=a[(a[:,0]>15.43)&(a[:,1]<T+.15)&(a[:,1]>T-.05)&(a[:,2]<23)]
c=np.histogram2d(on[:,0],on[:,2],[np.linspace(14.37,15.39,6),np.linspace(18.64,20.64,11)])[0]/m
print(f'all {len(a)//m} | on the planks {len(on)/m:.0f} per frame, over {100*(c>.3).mean():.0f}% of the wood, above 0.1: {100*(on[:,1]>T+.1).mean():.0f}% | just below: through the gaps {100*gap.mean():.0f}%, past the edges {100*(1-gap.mean()):.0f}% | back on the platform {len(dk)/m:.0f}')
