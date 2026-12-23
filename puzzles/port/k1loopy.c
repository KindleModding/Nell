/* The unchanged loopy.c, plus a keyboard cursor that walks from edge to edge. */
#include "loopy.c"
#include "k1midend.h"

/* The nearest point in a direction (a bit more than 45 degrees to either side), else "at" itself.
 * If at < 0, the one nearest to x, y. In irregular grids a few points can't be reached that way, so
 * dir '.' steps through all points, beginning with those nearest to where the last direction led. */
int k1_walk_rows = 1;
int k1_walk(const long (*pts)[2], int n, int at, int dir, long x, long y)
{
    int i, best = at;
    static int anchor, rank, came_to = -1;
    static long column;         /* going up and down keeps to this one, as in a text editor */
    long bestd = -1;

    if (at >= 0 && dir == '.') {
        if (!rank) anchor = at;
        if (anchor >= n) anchor = 0;
        if (++rank >= n) rank = 0;
        for (i = 0; i < n; i++) {               /* the one with exactly "rank" points before it */
            int j, before = 0;
            long d = labs(pts[i][0] - pts[anchor][0]) + labs(pts[i][1] - pts[anchor][1]);
            for (j = 0; j < n && before <= rank; j++) {
                long e = labs(pts[j][0] - pts[anchor][0]) + labs(pts[j][1] - pts[anchor][1]);
                before += e < d || (e == d && j < i);
            }
            if (before == rank) return i;
        }
        return at;
    }
    rank = 0;
    if (at < 0 || at != came_to) column = at < 0 ? x : pts[at][0];
    if (at >= 0) { x = pts[at][0]; y = pts[at][1]; }
    for (i = 0; i < n; i++) {
        long dx = pts[i][0] - x, dy = pts[i][1] - y, along, across, d;
        if (at < 0) d = labs(dx) + labs(dy);
        else {
            along = dir == CURSOR_UP ? -dy : dir == CURSOR_DOWN ? dy : dir == CURSOR_LEFT ? -dx : dx;
            across = labs(dir == CURSOR_UP || dir == CURSOR_DOWN ? dx : dy);
            if (i == at || along <= 0 || across > along * 5 / 4) continue;
            /* sideways: stay in the row. Up and down: the next row, so that a square grid gives
             * vertical and horizontal lines in turn. */
            if (k1_walk_rows && (dir == CURSOR_UP || dir == CURSOR_DOWN)) d = 2 * along + labs(pts[i][0] - column);
            else d = along + across * 3 / 2;
        }
        if (bestd < 0 || d < bestd) { best = i; bestd = d; }
    }
    if (best != at && (dir == CURSOR_LEFT || dir == CURSOR_RIGHT)) column = pts[best][0];
    return came_to = best;
}

void k1_loopy_walk(const game_state *s, const game_drawstate *ds, int *at, int dir, int *px, int *py)
{
    grid *g = s->game_grid;
    int i, n = g->num_edges;

    if (*at >= n) *at = -1;
    if (dir || *at < 0) {
        long (*p)[2] = smalloc(n * sizeof *p);          /* midpoints, doubled */
        for (i = 0; i < n; i++) {
            p[i][0] = g->edges[i]->dot1->x + g->edges[i]->dot2->x;
            p[i][1] = g->edges[i]->dot1->y + g->edges[i]->dot2->y;
        }
        *at = k1_walk((const long (*)[2])p, n, *at, dir, g->lowest_x + g->highest_x, g->lowest_y + g->highest_y);
        sfree(p);
    }
    {
        grid_edge *e = g->edges[*at];
        *px = BORDER(ds->tilesize) + ((e->dot1->x + e->dot2->x) / 2 - g->lowest_x) * ds->tilesize / g->tilesize;
        *py = BORDER(ds->tilesize) + ((e->dot1->y + e->dot2->y) / 2 - g->lowest_y) * ds->tilesize / g->tilesize;
    }
}

int k1_loopy_places(const game_state *s) { return s->game_grid->num_edges; }
