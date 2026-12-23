#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "k1key.h"

static int kfd = -1;
static unsigned char held[128], tapped[128];

int key_open(void)
{
    kfd = open("/dev/misc/keyboard", O_RDONLY | O_NONBLOCK);
    if (kfd < 0) { perror("open /dev/misc/keyboard"); return -1; }
    return 0;
}

int key_poll(void)
{
    unsigned char c;
    int n = 0;

    while (n < 256 && read(kfd, &c, 1) == 1) {
        n++;
        if (c & 128) held[c & 127] = 0;
        else held[c] = tapped[c] = 1;
    }
    return n;
}

int key_active(int code) { return held[code & 127] || tapped[code & 127]; }
void key_clear(void) { memset(tapped, 0, sizeof tapped); }
void key_close(void) { if (kfd >= 0) close(kfd); kfd = -1; }

static long now_ms(void)
{
    long tv[2];                 /* raw calls: see "Library traps" in docs/screen-and-keys.md */
    syscall(__NR_gettimeofday, tv, 0);
    return (tv[0] & 0xfffff) * 1000 + tv[1] / 1000;
}

int key_wait(int ms)
{
    long start = now_ms(), gone, left;
    unsigned char c;
    struct pollfd p;

    for (;;) {
        if (read(kfd, &c, 1) == 1) return c;
        left = 1000;            /* look again every second, in case poll ever misses one */
        if (ms >= 0) {
            gone = now_ms() - start;
            if (gone < 0 || gone >= ms) return -1;
            if (ms - gone < left) left = ms - gone;
        }
        p.fd = kfd; p.events = POLLIN; p.revents = 0;
        if (poll(&p, 1, left) && !(p.revents & POLLIN)) {
            long ts[2] = { 0, 50000000 };       /* error: don't spin */
            syscall(__NR_nanosleep, ts, 0);
        }
    }
}

int key_char(int code)
{
    static const char map[] = "\0\0001234567890\0\0\0\0qwertyuiop\0\0\0\0asdfghjkl\0\0\0\0\0zxcvbnm\0./\0\0\0 ";
    if (code == KEY_AT) return '@';
    return code >= 0 && code < (int)sizeof map ? map[code] : 0;
}
