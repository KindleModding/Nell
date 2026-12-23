/* What the Kindle needs beyond the usual interface of midend.c */
#include "puzzles.h"
void k1_finish(midend *me);                     /* jump to the end of any animation */
void k1_clock(midend *me, float seconds);       /* time spent, for Mines */
void k1_no_shortcuts(midend *me);               /* letters are only for the puzzle itself */
void k1_reseed(midend *me);
int  k1_generate(midend *me, int fd);           /* make a puzzle and write it to fd (in a child process) */
const char *k1_install(midend *me, char *data, int len);    /* start the puzzle that k1_generate wrote */
int  k1_moves(midend *me);                      /* position in the undo list */
const game_state *k1_state(midend *me);
const game_drawstate *k1_drawstate(midend *me);
/* Loopy and the odd grids of Mines have no keyboard cursor: walk among the edges or tiles instead.
 * *at = -1 to begin; dir 0 = just look. Gives the place on the canvas, for a pretended click. */
void k1_loopy_walk(const game_state *s, const game_drawstate *ds, int *at, int dir, int *x, int *y);
void k1_mines_walk(const game_state *s, const game_drawstate *ds, int *at, int dir, int *x, int *y);
int  k1_mines_needs_walk(const game_drawstate *ds);
extern int k1_walk_rows;
int  k1_walk(const long (*pts)[2], int n, int at, int dir, long x, long y);
int  k1_loopy_places(const game_state *s);
int  k1_mines_places(const game_drawstate *ds);
#define k1_walk_places(s, ds, id) (*(id) == 'l' ? k1_loopy_places(s) : k1_mines_places(ds))
