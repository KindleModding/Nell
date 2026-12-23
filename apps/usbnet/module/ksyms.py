import sys,struct,re
d=open(sys.argv[1],'rb').read(); base=0xc0008000
# ksymtab: runs of (value,nameptr) pairs both inside the image
n=len(d)//4; w=struct.unpack('<%dI'%n,d[:n*4]); end=base+len(d)+0x400000
pat=re.compile(rb'[A-Za-z_][A-Za-z0-9_]{1,60}\0')
out={};run=[]
def flush():
    if len(run)>=20:
        for a,s in run: out[s]=a
    run.clear()
i=0
while i+1<n:
    v,p=w[i],w[i+1]
    m=None
    if base<=p<base+len(d) and (base-0x8000<=v<end):
        o=p-base
        if o==0 or d[o-1]==0: m=pat.match(d,o)
    if m: run.append((v,m.group()[:-1].decode())); i+=2
    else:
        flush(); i+=1
flush()
for s in sorted(out): print('%08x %s'%(out[s],s))
