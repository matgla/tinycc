/* Inline asm on the x87 stack (callee side): "t" is st(0), "u" st(1); inputs
 * pushed st(1) first, outputs popped st(0) first, an input the asm leaves
 * on the stack (not in the clobbers) popped after it, one in a clobbered
 * slot consumed by the asm. */
long double x_atan2(long double y, long double x)
{
  long double v;
  __asm__ __volatile__("fpatan" : "=t"(v) : "0"(x), "u"(y) : "st(1)");
  return v;
}
double x_sqrt(double x)
{
  double r;
  __asm__("fsqrt" : "=t"(r) : "0"(x));
  return r;
}
float x_sqrtf(float x)
{
  float r = x;
  __asm__("fsqrt" : "+t"(r));
  return r;
}
double x_store(long double v)
{
  double out;
  /* st(0) stays: the compiler pops it */
  __asm__("fstl %0" : "=m"(out) : "t"(v));
  return out;
}
double x_pop(long double v)
{
  double out;
  /* the asm pops st(0) itself: clobbered */
  __asm__("fstpl %0" : "=m"(out) : "t"(v) : "st");
  return out;
}
long double x_swap(long double a, long double b, long double *other)
{
  long double t, u;
  __asm__("fxch %%st(1)" : "=t"(t), "=u"(u) : "0"(a), "1"(b));
  *other = u;
  return t;
}
long double x_scale(long double m, int e)
{
  long double r, dummy;
  long double fe = e;
  __asm__("fscale" : "=t"(r), "=u"(dummy) : "0"(m), "1"(fe));
  return r;
}
