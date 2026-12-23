/* pump IFACE TTY: pass Ethernet frames between a network interface and a serial port (SLIP framing
 * plus a 16-bit sum), so a real PC can talk through the simulated USB cable. Emulator only. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <fcntl.h>
#include <netpacket/packet.h>
#include <net/if.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <termios.h>
#include <unistd.h>

static void put(int fd, const unsigned char *b, int n)
{
	while (n > 0) { int k = write(fd, b, n); if (k <= 0) return; b += k; n -= k; }
}
int main(int argc, char **argv)
{
	static unsigned char f[2100], out[4400], in[4096];
	int s = socket(PF_PACKET, SOCK_RAW, htons(3)), t = open(argv[2], O_RDWR | O_NOCTTY), len = 0, esc = 0;
	struct sockaddr_ll a = { .sll_family = AF_PACKET, .sll_protocol = htons(3) }, from;
	struct ifreq r = { 0 };
	struct termios m;

	strcpy(r.ifr_name, argv[1]);
	if (s < 0) { perror("socket"); return 1; }
	if (t < 0) { perror(argv[2]); return 1; }
	if (ioctl(s, SIOCGIFINDEX, &r)) { perror(argv[1]); return 1; }
	a.sll_ifindex = r.ifr_ifindex;
	if (bind(s, (void *) &a, sizeof a)) { perror("bind"); return 1; }
	tcgetattr(t, &m); cfmakeraw(&m); cfsetspeed(&m, B115200); m.c_cflag |= CLOCAL | CREAD; tcsetattr(t, TCSANOW, &m);
	for (;;) {
		fd_set q; int i, n;
		FD_ZERO(&q); FD_SET(s, &q); FD_SET(t, &q);
		if (select((s > t ? s : t) + 1, &q, NULL, NULL, NULL) <= 0) continue;
		if (FD_ISSET(s, &q)) {
			socklen_t l = sizeof from; unsigned sum = 0; unsigned char *o = out;
			n = recvfrom(s, f, 2000, 0, (void *) &from, &l);
			if (n > 0 && from.sll_pkttype != PACKET_OUTGOING) {
				for (i = 0; i < n; i++) sum += f[i] * (i % 7 + 1);
				f[n++] = sum >> 8; f[n++] = sum;
				*o++ = 0xc0;
				for (i = 0; i < n; i++) {
					if (f[i] == 0xc0) { *o++ = 0xdb; *o++ = 0xdc; }
					else if (f[i] == 0xdb) { *o++ = 0xdb; *o++ = 0xdd; }
					else *o++ = f[i];
				}
				*o++ = 0xc0;
				put(t, out, o - out);
			}
		}
		if (FD_ISSET(t, &q)) {
			static unsigned char g[2100];
			n = read(t, in, sizeof in);
			for (i = 0; i < n; i++) {
				unsigned char c = in[i];
				if (c == 0xc0) {
					unsigned sum = 0; int j;
					for (j = 0; j < len - 2; j++) sum += g[j] * (j % 7 + 1);
					if (len > 16 && g[len - 2] == (sum >> 8 & 255) && g[len - 1] == (sum & 255)) send(s, g, len - 2, 0);
					len = esc = 0;
				} else if (c == 0xdb) esc = 1;
				else { if (esc) c = c == 0xdc ? 0xc0 : 0xdb; esc = 0; if (len < 2090) g[len++] = c; }
			}
		}
	}
}
