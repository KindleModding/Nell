/* k1screen save FILE | restore FILE
 * Keep a copy of the screen while another program uses it. Both commands also
 * empty the keyboard queue, so key presses don't leak between the interface and
 * the program. Exits 1 on failure; launch.sh carries on regardless. */
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include "../lib/k1fb.h"

static int whole(int f, char *p, int n, int wr) {
    while (n > 0) {
        int r = wr ? write(f, p, n) : read(f, p, n);
        if (r <= 0) return -1;
        p += r; n -= r;
    }
    return 0;
}

int main(int argc, char **argv) {
    char junk[256];
    int f, k, tries = 64, restore;
    if (argc != 3) return 2;
    restore = !strcmp(argv[1], "restore");
    k = open("/dev/misc/keyboard", O_RDONLY | O_NONBLOCK);
    if (k >= 0) { while (tries-- && read(k, junk, sizeof junk) > 0) ; close(k); }
    f = restore ? open(argv[2], O_RDONLY) : open(argv[2], O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (f < 0 || fb_open() != 0) return 1;
    if (whole(f, (char *)fb, FB_SIZE, !restore)) return 1;
    if (restore && fb_update(1)) return 1;
    return 0;
}
