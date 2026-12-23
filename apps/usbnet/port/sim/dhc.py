# dhc.py IFACE: a minimal DHCP client on a raw socket; sets the address it is given
import socket,struct,subprocess,sys,time
i=sys.argv[1]; mac=bytes.fromhex('024b31000002')
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.setsockopt(1,25,i.encode()+b'\0'); s.setsockopt(1,6,1); s.bind(('',68)); s.settimeout(1)
subprocess.run(['ip','route','add','default','dev',i])
def ask(t,extra=b''):
    m=struct.pack('>BBBBIHH',1,1,6,0,0x1234,0,0x8000)+bytes(16)+mac+bytes(202)+b'\x63\x82\x53\x63'+bytes([53,1,t])+extra+b'\xff'
    for _ in range(25):
        s.sendto(m,('255.255.255.255',67))
        try: r,a=s.recvfrom(2000); return r,a
        except TimeoutError: pass
    sys.exit('no DHCP answer')
r,a=ask(1); ip=r[16:20]; print('offer',socket.inet_ntoa(ip),'from',a,'type',r[242])
r,a=ask(3,bytes([50,4])+ip+bytes([54,4])+socket.inet_aton(a[0])); print('answer type',r[242],r[240:270].hex())
subprocess.run(['ip','route','del','default','dev',i]); subprocess.run(['ip','addr','add',socket.inet_ntoa(ip)+'/24','dev',i],check=True)
