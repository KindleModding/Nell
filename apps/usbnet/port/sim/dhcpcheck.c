/* Throws 2 million broken DHCP packets at the server's parser (under the sanitizers) and checks a few good ones. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef main
struct dhcp;
int dhcp_answer(struct dhcp *m, int len, const unsigned char me[4], const unsigned char pc[4]);
static const unsigned char me[4] = { 192, 168, 17, 244 }, pc[4] = { 192, 168, 17, 201 };
static int make(unsigned char *b, int type, const unsigned char *want, const unsigned char *srv)
{
	unsigned char *o = b + 240;
	memset(b, 0, 1500); b[0] = 1; b[1] = 1; b[2] = 6;
	memcpy(b + 236, "\143\202\123\143", 4);
	*o++ = 53; *o++ = 1; *o++ = type;
	if (want) { *o++ = 50; *o++ = 4; memcpy(o, want, 4); o += 4; }
	if (srv) { *o++ = 54; *o++ = 4; memcpy(o, srv, 4); o += 4; }
	*o++ = 255;
	return o - b;
}
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
	unsigned char *b = malloc(1500), other[4] = { 10, 0, 0, 5 };
	int i, n;

	n = make(b, 1, NULL, NULL); CHECK(dhcp_answer((void *) b, n, me, pc) > 300 && b[242] == 2 && !memcmp(b + 16, pc, 4));
	n = make(b, 3, pc, me); CHECK(dhcp_answer((void *) b, n, me, pc) > 300 && b[242] == 5 && !memcmp(b + 16, pc, 4));
	n = make(b, 3, other, NULL); CHECK(dhcp_answer((void *) b, n, me, pc) > 300 && b[242] == 6 && b[16] == 0);
	n = make(b, 3, pc, other); CHECK(dhcp_answer((void *) b, n, me, pc) == 0);
	n = make(b, 8, NULL, NULL); CHECK(dhcp_answer((void *) b, n, me, pc) > 300 && b[242] == 5 && b[16] == 0);
	n = make(b, 7, NULL, NULL); CHECK(dhcp_answer((void *) b, n, me, pc) == 0);
	free(b);
	srand(1);
	for (i = 0; i < 2000000; i++) {
		n = rand() % 60 + (rand() % 8 ? 236 : 0);
		b = malloc(n > 552 ? n : 552);		/* the answer needs 552; the server's buffer has 1500 */
		make((unsigned char[1500]) { 0 }, 1, NULL, NULL);
		memset(b, 0, 552); b[0] = 1; b[2] = 6; memcpy(b + 236, "\143\202\123\143", 4);
		for (int j = 240; j < n; j++) b[j] = rand() % 3 ? rand() % 60 : rand();
		if (rand() % 2 && n > 243) { b[240] = 53; b[241] = 1; b[242] = rand() % 9; }
		dhcp_answer((void *) b, n, me, pc);
		free(b);
	}
	puts("PASS dhcpcheck");
	return 0;
}
