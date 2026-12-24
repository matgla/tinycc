/* A yasc program using the modules: `import`, not #include.  Macros never
 * cross an import, in either direction. */
#include <stdio.h>

import shapes;    /* its names: shapes.rect_make, shapes.rect_t, ... */
import lib.vec *; /* its names as they are: vec2_t, vec_get, AXIS_X */

int main(void)
{
  shapes.rect_t r = shapes.rect_make(0, 0, 4, 3);
  vec2_t by = {2, 1};
  shapes.rect_t m = shapes.rect_move(r, by);

  printf("area %d width %d\n", shapes.rect_area(m), shapes.rect_width(m));
  printf("moved to %d,%d\n", vec_get(m.lo, AXIS_X), vec_get(m.lo, AXIS_Y));
  printf("dot %d\n", vec_dot(m.lo, m.hi));
  printf("vector ops %d\n", vec_ops);
  return 0;
}
