#include <stdarg.h>
#include <stdio.h>
/* named: 2 GPR + 2 xmm, then varargs */
double named_mix(int a, double x, long b, double y, ...) {
  va_list ap; va_start(ap, y);
  double s = a + x + b + y;
  int n = va_arg(ap, int);
  for (int i = 0; i < n; i++) s += va_arg(ap, double) * va_arg(ap, int);
  va_end(ap); return s;
}
/* named params exhaust the GPRs: varargs start on the stack */
long many(long a, long b, long c, long d, long e, long f, long g, ...) {
  va_list ap; va_start(ap, g);
  long s = a + b + c + d + e + f + g;
  for (long v; (v = va_arg(ap, long)) != 0;) s = s * 3 + v;
  va_end(ap); return s;
}
static int take(va_list ap) { return va_arg(ap, int) * 100 + va_arg(ap, int); }
int via_param(int n, ...) { va_list ap; va_start(ap, n); int r = take(ap); r += va_arg(ap, int); va_end(ap); return r; }
