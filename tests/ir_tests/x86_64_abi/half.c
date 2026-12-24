#include "half.h"
float add(h x, h y) { return (float)x * 2 + (float)y; }
h conv(float x) { return (h)x; }
float mix(int i, h x, double d, h y, long l, float f, b z) { return i + (float)x * 2 + d * 3 + (float)y * 5 + l * 7 + f * 11 + (float)z * 13; }
float many(h a, h b1, h c, h d, h e, h f, h g, h i, h j, int k, h l)
{
  return (float)a + 2 * (float)b1 + 3 * (float)c + 4 * (float)d + 5 * (float)e + 6 * (float)f + 7 * (float)g + 8 * (float)i +
         9 * (float)j + 10 * k + 11 * (float)l;
}
b bconv(float x) { return (b)x; }
float bval(b x) { return (float)x; }
H1 h1(H1 v, h k) { v.x += k; return v; }
H3 h3(H3 v, h k) { v.x += k; v.y -= k; v.z *= k; return v; }
HS hs(HS v, h k) { v.x += k; v.s++; return v; }
DH dh(DH v, h k) { v.d += (float)k; v.x += k; return v; }
IFH ifh(IFH v, h k) { v.i++; v.f += (float)k; v.x += k; return v; }
_Complex _Float16 cx(_Complex _Float16 v, h k) { __real__ v += k; __imag__ v -= k; return v; }
float va(int n, ...)
{
  va_list ap;
  float s = 0;
  va_start(ap, n);
  while (n--)
  {
    s = s * 2 + (float)va_arg(ap, _Float16);
    s += va_arg(ap, int);
    s += va_arg(ap, double);
  }
  va_end(ap);
  return s;
}
h ind(h (*f)(h, int), h x) { return f(x, 3) + 1; }
h half_const(void) { return 1.5f16; }
h *half_ptr(h *p, h v) { *p = v; return p; }
