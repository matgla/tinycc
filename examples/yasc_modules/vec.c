/* lib.vec: 2-D integer vectors -- a yasc module (see README.md).
 *
 * `module` names the module; its interface goes to lib/vec.ymi next to the
 * object.  Only what its export block declares is visible to importers;
 * everything below it is private (internal linkage, as if static).  The
 * functions the block declares are defined below it, and stay exported. */
module lib.vec export public {
  typedef struct vec2 { int x, y; } vec2_t;
  enum axis { AXIS_X, AXIS_Y };
  /* an exported object: importers see `extern int vec_ops;` */
  int vec_ops = 0;
  vec2_t vec_add(vec2_t a, vec2_t b);
  vec2_t vec_scale(vec2_t v, int k);
  int vec_get(vec2_t v, enum axis a);
  /* importers get the body and inline it; C callers call the module's copy */
  inline int vec_dot(vec2_t a, vec2_t b) { return a.x * b.x + a.y * b.y; }
}

/* Private: no importer can call it, and no other module's `count` clashes. */
void count(void) { vec_ops++; }

vec2_t vec_add(vec2_t a, vec2_t b)
{
  vec2_t r = {a.x + b.x, a.y + b.y};
  count();
  return r;
}

vec2_t vec_scale(vec2_t v, int k)
{
  vec2_t r = {v.x * k, v.y * k};
  count();
  return r;
}

int vec_get(vec2_t v, enum axis a) { return a == AXIS_X ? v.x : v.y; }
