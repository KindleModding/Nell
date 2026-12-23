#include "puzzles.h"
enum { F_DIAG = 1,      /* Q E Z C move diagonally */
       F_LETTERS = 2 }; /* Alt with a letter gives the letter, not Ctrl */
struct entry {
    const game *g;
    const char *id, *name, *blurb;
    int flags;
    const char *inks;   /* see gfx.h */
    const char *keys;   /* two lines at the bottom of the screen */
    const char *rules;
    const char *more;   /* more keys, for "How to play" */
};
extern const struct entry entries[];
extern const int n_entries;
