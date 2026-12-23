/*
 * usbnet: the screen of the USB Network program, and the small server that gives the PC its address.
 *
 *   usbnet KINDLE_IP PC_IP        show the state and wait for a key.
 *                                 Exit status 0: turn the network off, 10: leave it on.
 *   usbnet dhcp KINDLE_IP PC_IP   answer the PC's DHCP requests on usb0. There is only one PC, so it
 *                                 always gets the same address. No router and no DNS server are given,
 *                                 so the PC keeps using its own internet connection.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#ifndef DHCP_ONLY
#include "k1fb.h"
#include "k1key.h"
#include "k1text.h"
#endif

#define IFACE	"usb0"
#ifndef VBUS
#define VBUS	"/sys/devices/platform/pdc/vbus"
#endif

/* ---- DHCP (RFC 2131) ---- */

struct dhcp {
	unsigned char op, htype, hlen, hops, xid[4], secs[2], flags[2];
	unsigned char ciaddr[4], yiaddr[4], siaddr[4], giaddr[4], chaddr[16], sname[64], file[128];
	unsigned char cookie[4], opt[312];
};
enum { DISCOVER = 1, OFFER, REQUEST, DECLINE, ACK, NAK, RELEASE, INFORM };
static const unsigned char cookie[4] = { 99, 130, 83, 99 };

static const unsigned char *option(const struct dhcp *m, int len, int code, int size)
{
	const unsigned char *p = m->opt, *end = (const unsigned char *) m + len;

	while (p < end && *p != 255) {
		if (*p == 0) { p++; continue; }
		if (p + 2 > end || p + 2 + p[1] > end) break;
		if (*p == code) return p[1] == size ? p + 2 : NULL;
		p += 2 + p[1];
	}
	return NULL;
}

/* Turns the request into its answer. Returns the length, 0 for no answer. */
int dhcp_answer(struct dhcp *m, int len, const unsigned char me[4], const unsigned char pc[4])
{
	static const unsigned char mask[4] = { 255, 255, 255, 0 }, lease[4] = { 0, 1, 0x51, 0x80 };	/* a day */
	const unsigned char *t, *srv, *want;
	unsigned char *o = m->opt;
	int type, reply;

	if (len < (int) (sizeof *m - sizeof m->opt) + 3 || m->op != 1 || m->hlen > 16 || memcmp(m->cookie, cookie, 4)) return 0;
	if (!(t = option(m, len, 53, 1))) return 0;
	type = *t;
	srv = option(m, len, 54, 4);
	want = option(m, len, 50, 4);
	if (type == DISCOVER) reply = OFFER;
	else if (type == INFORM) reply = ACK;
	else if (type == REQUEST) {
		if (srv && memcmp(srv, me, 4)) return 0;	/* chose another server */
		if (!want) want = m->ciaddr;
		reply = memcmp(want, pc, 4) ? NAK : ACK;
	} else return 0;

	m->op = 2; m->hops = 0;
	memset(m->secs, 0, 2);
	if (reply == NAK || type == DISCOVER) memset(m->ciaddr, 0, 4);
	memset(m->yiaddr, 0, 4); memset(m->siaddr, 0, 4);
	if (reply != NAK && type != INFORM) memcpy(m->yiaddr, pc, 4);
	memset(m->sname, 0, sizeof m->sname); memset(m->file, 0, sizeof m->file);
	memset(m->opt, 0, sizeof m->opt);
#define OPT(code, data) (*o++ = code, *o++ = 4, memcpy(o, data, 4), o += 4)
	*o++ = 53; *o++ = 1; *o++ = reply;
	OPT(54, me);
	if (reply != NAK) {
		if (type != INFORM) OPT(51, lease);
		OPT(1, mask);
	}
	*o++ = 255;
	return sizeof *m;
}

static int dhcp_server(struct in_addr me, struct in_addr pc)
{
	union { struct dhcp m; char raw[1500]; } b;
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(67) };
	struct ifreq r = { 0 };
	int s = socket(AF_INET, SOCK_DGRAM, 0), on = 1, n;

	strcpy(r.ifr_name, IFACE);
	if (s < 0 || setsockopt(s, SOL_SOCKET, SO_BINDTODEVICE, &r, sizeof r) ||
	    setsockopt(s, SOL_SOCKET, SO_BROADCAST, &on, sizeof on) || bind(s, (void *) &a, sizeof a)) {
		perror("usbnet: DHCP");
		return 1;
	}
	a.sin_port = htons(68);
	a.sin_addr.s_addr = htonl(INADDR_BROADCAST);
	for (;;) {
		memset(&b, 0, sizeof b);
		n = recv(s, &b, sizeof b, 0);
		if (n < 0) { sleep(1); continue; }
		if ((n = dhcp_answer(&b.m, n, (void *) &me, (void *) &pc)) > 0) sendto(s, &b, n, 0, (void *) &a, sizeof a);
	}
}

/* ---- screen ---- */
#ifndef DHCP_ONLY

/* A PC is connected and has switched the network on. */
static int link_up(void)
{
	struct ifreq r = { 0 };
	int s = socket(AF_INET, SOCK_DGRAM, 0), up;

	strcpy(r.ifr_name, IFACE);
	up = s >= 0 && ioctl(s, SIOCGIFFLAGS, &r) == 0 && (r.ifr_flags & IFF_RUNNING);
	if (s >= 0) close(s);
	return up;
}

/* There is power on the cable, whatever is at the other end. */
static int cable_in(void)
{
	FILE *f = fopen(VBUS, "r");
	int v = 0;

	if (f) { if (fscanf(f, "%d", &v) != 1) v = 0; fclose(f); }
	return v != 0;
}

enum { NO_CABLE, NO_PC, CONNECTED };
static int state(void) { return link_up() ? CONNECTED : cable_in() ? NO_PC : NO_CABLE; }

/* Open connections to our port 22 */
static int logins(void)
{
	FILE *f = fopen("/proc/net/tcp", "r");
	unsigned port, state;
	char line[256];
	int n = 0;

	if (!f) return 0;
	while (fgets(line, sizeof line, f))
		if (sscanf(line, " %*d: %*x:%x %*x:%*x %x", &port, &state) == 2 && port == 22 && state == 1) n++;
	fclose(f);
	return n;
}

static const struct font *normal, *bold, *fixed;

static int say(int y, const struct font *f, const char *s) { text_draw(40, y, f, BLACK, s); return y + f->height + 6; }

enum { STATUS_Y = 130, STATUS_H = 96 };

static void draw_status(int st, int n)
{
	char s[80];

	fb_rect(0, STATUS_Y, FB_W, STATUS_H, WHITE);
	if (st == CONNECTED) {
		int y = say(STATUS_Y, bold, "Connected to a computer.");
		snprintf(s, sizeof s, n == 1 ? "1 login" : "%d logins", n);
		say(y, normal, n ? s : "Nobody is logged in.");
	} else if (st == NO_PC) {
		int y = say(STATUS_Y, bold, "The cable is in, but no computer answers.");
		y = say(y, normal, "Wait a little, or pull it out and put it back.");
		say(y, normal, "Windows alone can't use this: see the README.");
	} else say(STATUS_Y, bold, "Plug in the USB cable.");
}

static void draw_page(const char *me, const char *pc)
{
	char s[120];
	int y;

	fb_clear(WHITE);
	say(50, &text_fonts[2][TEXT_BOLD], "USB Network");
	fb_rect(40, 104, FB_W - 80, 2, BLACK);
	y = STATUS_Y + STATUS_H + 20;
	y = say(y, normal, "On the computer:") + 6;
	snprintf(s, sizeof s, "ssh root@%s", me); y = say(y, fixed, s);
	snprintf(s, sizeof s, "scp -O FILE root@%s:/mnt/us/", me); y = say(y, fixed, s) + 14;
	snprintf(s, sizeof s, "The computer's own address is %s.", pc); y = say(y, normal, s);
	y = say(y, normal, "It gets it by itself (DHCP), or set it by hand.") + 14;
	y = say(y, normal, "While this is on, the Kindle doesn't show up as a");
	y = say(y, normal, "drive, and anyone at the computer who knows the");
	y = say(y, normal, "root password can log in.") + 30;
	fb_rect(40, y, FB_W - 80, 2, BLACK);
	y += 20;
	y = say(y, bold, "Back: turn it off");
	y = say(y, bold, "Enter: leave it on and return to the Kindle") + 6;
	y = say(y, normal, "Left on, it goes on in the background, but pauses");
	say(y, normal, "while the Kindle sleeps. On this page it doesn't.");
}

static int screen(const char *me, const char *pc)
{
	int st = state(), n = logins(), k;

	if (fb_open() || key_open()) { fprintf(stderr, "usbnet: no screen or keyboard\n"); return 0; }
	normal = &text_fonts[1][0]; bold = &text_fonts[1][TEXT_BOLD]; fixed = &text_fonts[1][TEXT_FIXED];
	draw_page(me, pc);
	draw_status(st, n);
	fb_update(1);
	for (;;) {
		int u, m;

		k = key_wait(1000);
		if (k == KEY_ENTER || k == KEY_BACK) break;
		u = state(); m = u == CONNECTED ? logins() : 0;
		if (u != st || m != n) {
			draw_status(st = u, n = m);
			fb_update_rect(0, STATUS_Y, FB_W, STATUS_H);
		}
	}
	if (k == KEY_BACK && cable_in()) {
		/* The Kindle becomes a drive again. If a computer is connected at that moment it opens the
		 * drive at once, while we are still running from it. */
		fb_clear(WHITE);
		say(50, &text_fonts[2][TEXT_BOLD], "USB Network");
		fb_rect(40, 104, FB_W - 80, 2, BLACK);
		say(STATUS_Y, bold, "Unplug the USB cable to turn it off.");
		say(STATUS_Y + 60, normal, "Enter: leave it on after all");
		fb_update(1);
		while (k = key_wait(500), cable_in())
			if (k == KEY_ENTER) return 10;
		return 0;
	}
	return k == KEY_ENTER ? 10 : 0;
}
#endif

int main(int argc, char **argv)
{
	struct in_addr me, pc;
	int d = argc == 4 && !strcmp(argv[1], "dhcp");

	if ((!d && argc != 3) || !inet_aton(argv[1 + d], &me) || !inet_aton(argv[2 + d], &pc)) {
		fprintf(stderr, "usage: usbnet [dhcp] KINDLE_IP PC_IP\n");
		return 2;
	}
	if (d) return dhcp_server(me, pc);
#ifndef DHCP_ONLY
	catch_faults();
	return screen(argv[1], argv[2]);
#else
	return 2;
#endif
}
