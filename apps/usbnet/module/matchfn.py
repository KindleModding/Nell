# matchfn.py KERNEL.raw OBJ...: is each compiled function present in the kernel image (relocated words ignored)?
import sys,struct,re
k=open(sys.argv[1],'rb').read()
for f in sys.argv[2:]:
    d=open(f,'rb').read(); shoff=struct.unpack_from('<I',d,32)[0]; n,sx=struct.unpack_from('<HH',d,48)
    sh=[struct.unpack_from('<10I',d,shoff+40*i) for i in range(n)]
    st=d[sh[sx][4]:]; nm=lambda t,o:t[o:t.index(b'\0',o)].decode()
    rel={}
    for s in sh:
        if s[1]==9:
            rel.setdefault(s[7],set()).update(struct.unpack_from('<I',d,s[4]+j)[0]&~3 for j in range(0,s[5],8))
    ok=bad=0;miss=[]
    for s in sh:
        if s[1]!=2: continue
        strs=d[sh[s[6]][4]:sh[s[6]][4]+sh[s[6]][5]]
        for j in range(0,s[5],16):
            no,val,size,info,_,sec=struct.unpack_from('<IIIBBH',d,s[4]+j)
            if info&15!=2 or size<24 or sec>=n: continue
            b=d[sh[sec][4]+val:sh[sec][4]+val+size]; r=rel.get(sec,())
            p=b''.join(b'[\\s\\S]{4}' if (val+o) in r else re.escape(b[o:o+4]) for o in range(0,size,4))
            if re.search(p,k): ok+=1
            else: bad+=1; miss.append('%s(%d)'%(nm(strs,no),size))
    print(f.split('/')[-1],'found',ok,'missing',bad,' '.join(miss[:14]))
