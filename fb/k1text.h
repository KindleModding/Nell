/* Proportional and fixed-width text in pure black and white (gray makes updates twice as slow).
 * Characters are Unicode: Latin-1 plus the few in text_extra; anything else shows as '?'. */
#ifndef K1TEXT_H
#define K1TEXT_H
#include "k1fb.h"

struct glyph { unsigned short off; unsigned char adv, w, h; signed char x, y; };
struct font {
    int height, ascent, cell;       /* the same for every style of one size; cell = fixed width */
    const struct glyph *g;
    const unsigned char *bits;
};
enum { TEXT_BOLD = 1, TEXT_ITALIC = 2, TEXT_FIXED = 4 };
enum { TEXT_SIZES = 3 };
extern const struct font text_fonts[TEXT_SIZES][8];     /* [size][style flags] */
extern const unsigned short text_extra[];

int text_has(int c);                                    /* 1 if the fonts contain it */
const struct glyph *text_glyph(const struct font *f, int c);
int text_char_width(const struct font *f, int c);
int text_width(const struct font *f, const char *s);
/* x, y = top left of the character's cell. Draws only the character, not its background.
 * Both return the x position after the text. */
int text_char(int x, int y, const struct font *f, int color, int c);
int text_draw(int x, int y, const struct font *f, int color, const char *s);  /* Latin-1 */
#endif
