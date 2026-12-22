"""java14.py CLASSDIR EBOOKDIR - relabel class files as Java 1.4 (version 48) and check
that every java.* class and method they use is also used by Amazon's own jars, so it
must exist in the Kindle's Java. Prints the ones it can't confirm; fails on newer features."""
import glob, os, struct, sys, zipfile

def refs(d):
    n = struct.unpack('>H', d[8:10])[0]; cp = [None] * n; p = 10; i = 1
    while i < n:
        t = d[p]
        if t == 1:
            l = struct.unpack('>H', d[p+1:p+3])[0]; cp[i] = d[p+3:p+3+l].decode('utf8', 'replace'); p += 3 + l
        elif t in (7, 8): cp[i] = (t, struct.unpack('>H', d[p+1:p+3])[0]); p += 3
        elif t in (9, 10, 11, 12): cp[i] = (t,) + struct.unpack('>HH', d[p+1:p+5]); p += 5
        elif t in (3, 4): p += 5
        elif t in (5, 6): p += 9; i += 1
        else: raise SystemExit('constant type %d is newer than Java 1.4' % t)
        i += 1
    out = set()
    for e in cp:
        if isinstance(e, tuple) and e[0] == 7: out.add(cp[e[1]])
        if isinstance(e, tuple) and e[0] in (9, 10, 11):
            nt = cp[e[2]]; out.add(cp[cp[e[1]][1]] + '.' + cp[nt[1]] + cp[nt[2]])
    return {r for r in out if r.startswith('java')}

known = set()
for j in glob.glob(sys.argv[2] + '/*/*.jar'):
    z = zipfile.ZipFile(j)
    for n in z.namelist():
        if n.endswith('.class'): known |= refs(z.read(n))
mine = set()
for root, _, fs in os.walk(sys.argv[1]):
    for f in fs:
        path = os.path.join(root, f); d = bytearray(open(path, 'rb').read())
        mine |= refs(d); d[4:8] = struct.pack('>HH', 0, 48); open(path, 'wb').write(d)
bad = sorted(mine - known)
print('java14: %d library references, %d not seen in the stock jars' % (len(mine), len(bad)))
for b in bad: print('   check by hand:', b)
new = [b for b in bad if any(x in b for x in ('StringBuilder', 'java/util/Objects', 'java/lang/invoke', 'java/lang/Iterable', 'java/lang/Enum'))]
if new: raise SystemExit('FAIL: needs a newer Java')
