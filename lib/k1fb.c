#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include "k1fb.h"
#include "font8x8_basic.h"

#define FBIOGET_VSCREENINFO      0x4600
#define FBIO_EINK_UPDATE_DISPLAY 0x46DB   /* arg: 0 = partial, 1 = full */
#define FBIO_EINK_UPDATE_PARTIAL 0x46DD   /* arg: struct update_area * */

struct update_area {
    int x1, y1, x2, y2;     /* x2/y2 exclusive; x1 and width multiples of 8 */
    int which_fx;           /* -1 = none */
    unsigned char *buffer;  /* NULL = take the pixels from the framebuffer */
};

unsigned char *fb;
static int fd = -1;

int fb_open(void)
{
    unsigned var[40];       /* struct fb_var_screeninfo: 160 bytes */
    void *p;

    fd = open("/dev/fb/0", O_RDWR);
    if (fd < 0) { perror("open /dev/fb/0"); return -1; }
    if (ioctl(fd, FBIOGET_VSCREENINFO, var) < 0) {
        perror("FBIOGET_VSCREENINFO");
        goto fail;
    }
    printf("fb: %ux%u, %u bpp\n", var[0], var[1], var[6]);
    if (var[0] != FB_W || var[1] != FB_H || var[6] != 2) {
        fprintf(stderr, "fb: unexpected geometry, not touching it\n");
        goto fail;
    }
    p = mmap(0, FB_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_LOCKED, fd, 0);
    if (p == MAP_FAILED) { perror("mmap"); goto fail; }
    fb = p;
    return 0;
fail:
    close(fd);
    fd = -1;
    return -1;
}

int fb_open_offline(void)
{
    fb = calloc(1, FB_SIZE);
    return fb ? 0 : -1;
}

void fb_close(void)
{
    if (fd >= 0) {
        munmap(fb, FB_SIZE);
        close(fd);
        fd = -1;
    } else {
        free(fb);
    }
    fb = 0;
}

int fb_dump(const char *path)
{
    static const unsigned char gray[4] = { 255, 170, 85, 0 };
    FILE *f = fopen(path, "wb");
    int i, k;

    if (!f) { perror(path); return -1; }
    fprintf(f, "P5\n%d %d\n255\n", FB_W, FB_H);
    for (i = 0; i < FB_SIZE; i++)
        for (k = 6; k >= 0; k -= 2)
            fputc(gray[(fb[i] >> k) & 3], f);
    return fclose(f);
}

/* The PXA255 cache is virtually indexed: the driver reads this memory through a
 * different address, so our writes must be flushed out first. Always sync the
 * whole mapping, as eips does. */
static int flush(void)
{
    return msync(fb, FB_SIZE, MS_SYNC);
}

int fb_update(int full)
{
    if (fd < 0) return 0;
    if (flush() < 0) return -1;
    return ioctl(fd, FBIO_EINK_UPDATE_DISPLAY, full ? 1 : 0) < 0 ? -1 : 0;
}

int fb_update_rect(int x, int y, int w, int h)
{
    struct update_area a;

    a.x1 = x < 0 ? 0 : x & ~7;
    a.y1 = y < 0 ? 0 : y;
    a.x2 = (x + w + 7) & ~7;
    a.y2 = y + h;
    if (a.x2 > FB_W) a.x2 = FB_W;
    if (a.y2 > FB_H) a.y2 = FB_H;
    a.which_fx = -1;
    a.buffer = 0;
    if (a.x1 >= a.x2 || a.y1 >= a.y2 || fd < 0) return 0;
    if (flush() < 0) return -1;
    return ioctl(fd, FBIO_EINK_UPDATE_PARTIAL, &a) < 0 ? -1 : 0;
}

void fb_clear(int color)
{
    memset(fb, (color & 3) * 0x55, FB_SIZE);
}

void fb_pixel(int x, int y, int color)
{
    unsigned char *p;
    int shift;

    if (x < 0 || y < 0 || x >= FB_W || y >= FB_H) return;
    p = fb + y * FB_STRIDE + (x >> 2);
    shift = 6 - 2 * (x & 3);
    *p = (*p & ~(3 << shift)) | ((color & 3) << shift);
}

void fb_rect(int x, int y, int w, int h, int color)
{
    int i, j;

    for (j = y; j < y + h; j++)
        for (i = x; i < x + w; i++)
            fb_pixel(i, j, color);
}

void fb_text(int x, int y, int scale, int color, const char *s)
{
    int x0 = x, row, col;

    for (; *s; s++) {
        if (*s == '\n') { x = x0; y += 8 * scale; continue; }
        const unsigned char *g = font8x8_basic[*s & 0x7f];
        for (row = 0; row < 8; row++)
            for (col = 0; col < 8; col++)
                if (g[row] >> col & 1)   /* this font has its left pixel in bit 0 */
                    fb_rect(x + col * scale, y + row * scale, scale, scale, color);
        x += 8 * scale;
    }
}
