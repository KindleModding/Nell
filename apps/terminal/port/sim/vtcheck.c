/* vtcheck COLS ROWS < bytes: print the screen that vt.c makes of them, and the cursor. With "resize" as a
 * third argument, also change the size back and forth all the time (for the memory checks). */
#include <stdio.h>
#include <stdlib.h>
#include "vt.h"
void vt_reply(const char *s) { (void)s; }
int main(int argc, char **argv)
{
    unsigned char b[97];
    int n, x, y, i = 0;
    vt_open(atoi(argv[1]), atoi(argv[2]));
    while ((n = fread(b, 1, sizeof b, stdin)) > 0) {
        vt_put(b, n);
        if (argc > 3 && ++i % 3 == 0) { vt_resize(40 + i * 7 % 48, 10 + i * 5 % 50); vt_end(); }
    }
    for (y = 0; y < vt.rows; y++) {
        const struct line *l = vt_row(y);
        for (n = vt.cols; n && l->c[n - 1].ch == ' '; n--) ;
        for (x = 0; x < n; x++) putchar(l->c[x].ch < 128 ? l->c[x].ch : '#');
        putchar('\n');
    }
    printf("cursor %d %d\n", vt.cx, vt.cy);
    return 0;
}
