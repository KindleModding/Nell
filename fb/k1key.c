#include <fcntl.h>
#include <stdio.h>
#include <string.h>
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
