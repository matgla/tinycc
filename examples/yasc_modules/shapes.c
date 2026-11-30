/* shapes: rectangles on top of lib.vec -- a module importing a module.
 * `as v` gives lib.vec a short name here: v.vec2_t, v.vec_add.  An importer
 * of shapes loads lib.vec too, but names it only after its own import. */
module shapes;

import lib.vec as v;

export public {
  typedef struct rect { v.vec2_t lo, hi; } rect_t;
  rect_t rect_make(int x0, int y0, int x1, int y1);
  int rect_area(rect_t r);
  rect_t rect_move(rect_t r, v.vec2_t by);
  /* No symbol: the body goes to importers (and into the C header). */
  static inline int rect_width(rect_t r) { return r.hi.x - r.lo.x; }
}

rect_t rect_make(int x0, int y0, int x1, int y1)
{
  rect_t r = {{x0, y0}, {x1, y1}};
  return r;
}

int rect_area(rect_t r)
{
  v.vec2_t d = v.vec_add(r.hi, v.vec_scale(r.lo, -1));
  return d.x * d.y;
}

rect_t rect_move(rect_t r, v.vec2_t by)
{
  rect_t m = {v.vec_add(r.lo, by), v.vec_add(r.hi, by)};
  return m;
}

