/* yasc modules: the module `geom`, imported by yasc_module_shapes.c and
 * yasc_module_main.c (test_qemu.py test_yasc_modules_run builds them in order). */
#pragma yasc
module geom;
#include <stddef.h>

export public { /* the installed C header: yasc_module_c_main.c includes it */
  typedef struct point { int x, y; } point_t;
  typedef struct grid grid_t; /* opaque: its body stays here */
  enum dir { NORTH = 1, EAST = 2, SOUTH = 4 };
  int moves = 0;
  size_t point_size(void);
  point_t point_add(point_t a, point_t b);
  inline int manhattan(point_t p) { return (p.x < 0 ? -p.x : p.x) + (p.y < 0 ? -p.y : p.y); }
  int geom_calls(void);
  grid_t *borrows(static) grid_get(void);
  int grid_cells(const grid_t *g);
}

struct grid { int w, h; };

int calls; /* private: internal linkage */

@discard int count(void) { return ++calls; } /* private too; its result may be dropped */

size_t point_size(void) { count(); return sizeof(point_t); }
point_t point_add(point_t a, point_t b)
{
  point_t r = {a.x + b.x, a.y + b.y};
  count();
  return r;
}
int geom_calls(void) { return calls; }

grid_t the_grid = {8, 6};
grid_t *borrows(static) grid_get(void) { return &the_grid; }
int grid_cells(const grid_t *g) { return g->w * g->h; }
