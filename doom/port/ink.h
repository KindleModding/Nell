/* Turns a Doom frame into pure black and white shapes that stay readable on a
 * slow, ghosting e-ink screen. */
enum { STYLE_DITHER, STYLE_INK, STYLE_MAP, STYLE_MENU };
extern unsigned char ink_out[320 * 200];    /* 1 = black (not used by dither) */
void ink_palette(const unsigned char rgb[256][3], const unsigned char *tone);
void ink_render(int style);
void DG_BeforeMenu(void);
void DG_AfterMenu(void);
