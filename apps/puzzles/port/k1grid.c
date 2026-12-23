/* The unchanged grid.c, but the center of a tile is computed only once per shape. It takes this
 * processor, without floating point, a tenth of a second, and large grids have hundreds of tiles. */
#define grid_find_incentre slow_find_incentre
#include "grid.c"
#undef grid_find_incentre
void grid_find_incentre(grid_face *f);

#define CORNERS 24
#define SHAPES 256
static struct shape { int order, xy[2 * CORNERS], ix, iy; double r; } shapes[SHAPES];
static int n_shapes;

static int same(const int *a, const int *b, int n)      /* give or take rounding */
{
    while (n-- > 0) if (abs(a[n] - b[n]) > 1) return 0;
    return 1;
}

void grid_find_incentre(grid_face *f)
{
    int xy[2 * CORNERS], i, x0 = f->dots[0]->x, y0 = f->dots[0]->y;
    struct shape *s;

    if (f->has_incentre) return;
    if (f->order > CORNERS) { slow_find_incentre(f); return; }
    memset(xy, 0, sizeof xy);
    for (i = 0; i < f->order; i++) { xy[2 * i] = f->dots[i]->x - x0; xy[2 * i + 1] = f->dots[i]->y - y0; }
    for (s = shapes; s < shapes + n_shapes; s++)
        if (s->order == f->order && same(s->xy, xy, 2 * f->order)) {
            f->ix = x0 + s->ix; f->iy = y0 + s->iy; f->iradius = s->r;
            f->has_incentre = true;
            return;
        }
    slow_find_incentre(f);
    if (n_shapes == SHAPES) return;
    n_shapes++;
    s->order = f->order; memcpy(s->xy, xy, sizeof xy);
    s->ix = f->ix - x0; s->iy = f->iy - y0; s->r = f->iradius;
}
