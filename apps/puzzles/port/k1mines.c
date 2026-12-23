/* The unchanged mines.c, plus a keyboard cursor for the grids that have none. */
#include "mines.c"
#include "k1midend.h"

int k1_mines_needs_walk(const game_drawstate *ds) { return !ds->grid->has_cursor; }

void k1_mines_walk(const game_state *s, const game_drawstate *ds, int *at, int dir, int *px, int *py)
{
    grid *g = ds->grid->game_grid;
    int i, n = g->num_faces;

    if (*at >= n) *at = -1;
    if (dir || *at < 0) {
        long (*p)[2] = smalloc(n * sizeof *p);
        for (i = 0; i < n; i++) { p[i][0] = g->faces[i]->ix; p[i][1] = g->faces[i]->iy; }
        *at = k1_walk((const long (*)[2])p, n, *at, dir, (g->lowest_x + g->highest_x) / 2, (g->lowest_y + g->highest_y) / 2);
        sfree(p);
    }
    *px = GRID2SCREENX(g->faces[*at]->ix);
    *py = GRID2SCREENY(g->faces[*at]->iy);
}

int k1_mines_places(const game_drawstate *ds) { return ds->grid->game_grid->num_faces; }
