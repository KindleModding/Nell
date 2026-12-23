/* A small terminal: takes the bytes a program prints, keeps the screen and the text that scrolled away.
 * Knows the VT100 commands and the common additions of the Linux console and xterm; no colours. */
#ifndef VT_H
#define VT_H
enum { VT_COLS = 88, VT_ROWS = 60, VT_KEEP = 2048 };        /* largest screen; lines kept in all */
enum { A_BOLD = 1, A_UNDER = 2, A_REV = 4, A_BACK = 8 };    /* A_BACK: coloured background */

struct cell { unsigned short ch; unsigned short at; };
struct line { struct cell c[VT_COLS]; int wrapped; };       /* wrapped: goes on in the next line */

/* Lines are numbered from the start of the session. The screen is top ... top + rows - 1. */
extern struct vt {
    int cols, rows, cx, cy;
    long top, first;            /* first = oldest line still kept */
    long touched;               /* lowest line number written or moved to; the caller resets it */
    int alt;                    /* a full-screen program has switched to the second screen */
    int bell;                   /* the program beeped or flashed the screen; the caller resets it */
    int appkeys, cursor;        /* arrow keys send ESC O x; cursor is visible */
} vt;

int  vt_open(int cols, int rows);
void vt_put(const unsigned char *s, int n);
void vt_resize(int cols, int rows);         /* long lines are wrapped again */
const struct line *vt_row(int y);           /* a row of the screen */
const struct line *vt_line(long n);         /* a line of the main screen or the text before it */
long vt_end(void);                          /* last line in use */
int  vt_inverted(void);                     /* nearly the whole screen is white on black */
void vt_reply(const char *s);               /* supplied by the caller: an answer for the program */
#endif
