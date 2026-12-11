#include <stdarg.h>
typedef struct { int a, b, c; } I3;
typedef struct { double x, y; } D2;
typedef struct { long l; double d; } LD;
typedef struct { float f; float g; float h; } F3;
typedef struct { long a, b, c; } BIG;
double vsum(int n, ...) {
  va_list ap; va_start(ap, n); double s = 0;
  for (int i = 0; i < n; i++) {
    int k = va_arg(ap, int);
    if (k == 0) { I3 v = va_arg(ap, I3); s += v.a + 2 * v.b + 3 * v.c; }
    else if (k == 1) { D2 v = va_arg(ap, D2); s += v.x * 5 + v.y; }
    else if (k == 2) { LD v = va_arg(ap, LD); s += v.l * 7 + v.d; }
    else if (k == 3) { F3 v = va_arg(ap, F3); s += v.f + v.g * 11 + v.h; }
    else if (k == 4) { BIG v = va_arg(ap, BIG); s += v.a + v.b * 13 + v.c; }
    else s += va_arg(ap, double) * 17;
    s *= 1.25;
  }
  va_end(ap); return s;
}
