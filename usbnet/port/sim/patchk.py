# patchk.py IN OUT: copy of the kernel for the emulator only: the missing keyboard/battery chip "answers" at once
import struct,sys
k=bytearray(open(sys.argv[1],'rb').read()); B=0xc0008000
o=0xc0117bbc-B
while k[o:o+4]!=struct.pack('<I',0xe1a0c00d): o-=4
print('IssueCmd at',hex(B+o)); k[o:o+8]=struct.pack('<II',0xe3a00000,0xe1a0f00e)
open(sys.argv[2],'wb').write(k)
