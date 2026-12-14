/* yasc modules: the module `shapes`, which imports `geom` (see yasc_module_geom.c)
 * and names its exports geom.NAME. */
#pragma yasc
module shapes;
import geom;

export public { /* the installed C header: yasc_module_c_main.c includes it */
  typedef struct rect { geom.point_t lo, hi; } rect_t;
  int rect_area(rect_t r);
  rect_t rect_shift(rect_t r, geom.point_t d);
  static inline enum geom.dir rect_side(void) { return geom.SOUTH; }
}

int rect_area(rect_t r)
{
  geom.moves++;
  return (r.hi.x - r.lo.x) * (r.hi.y - r.lo.y);
}
rect_t rect_shift(rect_t r, geom.point_t d)
{
  rect_t s = {geom.point_add(r.lo, d), geom.point_add(r.hi, d)};
  geom.moves++;
  return s;
}
