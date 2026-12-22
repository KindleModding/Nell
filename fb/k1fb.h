/* k1fb - minimal framebuffer access for the Kindle 1 (Apollo e-ink, einkfb.ko).
 *
 * Interface recovered from the stock 1.2 firmware (einkfb.ko, /usr/sbin/eips):
 *   /dev/fb/0, 600x800, 2 bits/pixel, 150 bytes/row, leftmost pixel in the
 *   top bits of each byte. 0 = white ... 3 = black (inverted from a normal fb).
 * Drawing only changes memory; nothing shows until one of the update calls. */
#ifndef K1FB_H
#define K1FB_H

#define FB_W      600
#define FB_H      800
#define FB_STRIDE (FB_W / 4)
#define FB_SIZE   (FB_STRIDE * FB_H)

enum { WHITE = 0, LIGHT = 1, DARK = 2, BLACK = 3 };

extern unsigned char *fb;

int  fb_open(void);              /* map the real screen; 0 on success */
int  fb_open_offline(void);      /* plain memory instead, for testing under qemu */
int  fb_dump(const char *path);  /* write the buffer as an 8-bit PGM image */
void fb_close(void);

/* Both return 0 on success, -1 with errno set. The driver also returns success
 * while silently ignoring updates if the device is asleep. */
int  fb_update(int full);        /* full=1: flashing refresh; 0: changed areas only */
int  fb_update_rect(int x, int y, int w, int h); /* widened to 8-pixel columns */

void fb_clear(int color);
void fb_pixel(int x, int y, int color);
void fb_rect(int x, int y, int w, int h, int color);
void fb_text(int x, int y, int scale, int color, const char *s); /* 8*scale px cells */

void catch_faults(void);         /* fault.c: print registers on a crash */
#endif
