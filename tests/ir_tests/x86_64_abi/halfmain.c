#include "half.h"
static h twice(h x, int n) { return x * n; }
int main(void)
{
  volatile float v = 2.25f;
  h q = (h)v, r = 0.5f16, w;
  h (*fp)(float) = conv;
  printf("%f %f %f\n", add(q, r), add(1.5f16, q), (float)conv(v));
  printf("%f\n", mix(1, q, 2.5, r, 3, 4.5f, (b)v));
  printf("%f\n", many(q, r, q, r, q, r, q, r, q, 5, r));
  printf("%f %f\n", (float)bconv(3.1f), bval((b)v));
  H1 a = {q};
  a = h1(a, r);
  H3 c = {q, r, q};
  c = h3(c, r);
  HS d = {q, 7};
  d = hs(d, r);
  DH e = {1.25, q};
  e = dh(e, r);
  IFH f = {3, 1.5f, q};
  f = ifh(f, r);
  printf("%f %f %f %f %f %d\n", (float)a.x, (float)c.x, (float)c.y, (float)c.z, (float)d.x, d.s);
  printf("%f %f %d %f %f\n", e.d, (float)e.x, f.i, f.f, (float)f.x);
  _Complex _Float16 z;
  __real__ z = q;
  __imag__ z = r;
  z = cx(z, r);
  printf("%f %f\n", (float)__real__ z, (float)__imag__ z);
  printf("%f\n", va(3, q, 1, 2.0, r, 3, 4.0, (h)v, 5, 6.0));
  printf("%f %f %f\n", (float)ind(twice, q), (float)fp(v), (float)half_const());
  printf("%f\n", (float)*half_ptr(&w, conv(add(conv(v), r))));
  return 0;
}
