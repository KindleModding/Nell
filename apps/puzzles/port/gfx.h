/* Screen output for the puzzles, in pure black and white. Puzzles draw color numbers into a canvas;
 * show_canvas() turns each color into white, black or a pattern. */
#ifndef GFX_H
#define GFX_H
#include "k1text.h"
#include "puzzles.h"

struct cluefont { int px; struct font f[2]; };          /* plain, bold */
extern const struct cluefont clue_fonts[];
extern const drawing_api k1_drawing;

enum { CANVAS_W = 600, CANVAS_H = 664 };
extern char status_text[200];

/* inks: exceptions to the automatic choice, "NUMBER=FTL ..." or "FROM-TO=FTL" with
 *   F fill: . white  l light dots  m gray  c checks  d dark  # black  / \ - | + x o patterns
 *   T text: r plain  b bold  g gray  w white on what is there  e white on a black box (errors)  k black on a white box
 *   L line: b black  B bold  d dotted  w white         _ keeps the automatic choice */
void set_colors(const float *rgb, int n, const char *inks);
void clear_canvas(void);
void show_canvas(int x0, int y0, int w, int h);         /* into fb, centered part of size w x h */
#endif
