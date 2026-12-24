/*
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

/* libgcc's bit helpers, for x86_64-tcc, which links no libgcc.
 *
 * __builtin_clz / ctz / popcount / parity call these while the code generator
 * emits no bit instructions (tcc_machine_has_bit_ops), so they are loops --
 * calling the builtins here would recurse (docs/plans/x86_64_target.md). */

int __clzsi2(unsigned int x)
{
  int n = 0;
  if (!x)
    return 32;
  while (!(x & 0x80000000u))
    x <<= 1, n++;
  return n;
}

int __clzdi2(unsigned long long x)
{
  return (x >> 32) ? __clzsi2((unsigned int)(x >> 32)) : 32 + __clzsi2((unsigned int)x);
}

int __ctzdi2(unsigned long long x)
{
  int n = 0;
  if (!x)
    return 64;
  while (!(x & 1))
    x >>= 1, n++;
  return n;
}

int __popcountdi2(unsigned long long x)
{
  int n = 0;
  for (; x; x &= x - 1)
    n++;
  return n;
}

int __paritysi2(unsigned int x)
{
  x ^= x >> 16;
  x ^= x >> 8;
  x ^= x >> 4;
  x ^= x >> 2;
  x ^= x >> 1;
  return (int)(x & 1);
}

int __paritydi2(unsigned long long x)
{
  return __paritysi2((unsigned int)x ^ (unsigned int)(x >> 32));
}

unsigned long long __bswapdi2(unsigned long long x)
{
  return ((x & 0xffull) << 56) | ((x & 0xff00ull) << 40) | ((x & 0xff0000ull) << 24) | ((x & 0xff000000ull) << 8) |
         ((x >> 8) & 0xff000000ull) | ((x >> 24) & 0xff0000ull) | ((x >> 40) & 0xff00ull) | (x >> 56);
}

/* Complex division, libgcc's __divsc3 / __divdc3: Smith's algorithm, then
 * C99 Annex G's recovery of infinities and zeros from a NaN result.  The
 * code generator calls these for (a+bi)/(c+di) with a complex divisor.  A
 * struct of two floats / two doubles comes back exactly as the _Complex
 * would (xmm0 packed / xmm0 and xmm1).  No libm: the classification is on
 * the bits. */
typedef struct
{
  float re, im;
} tcc_cx_float;
typedef struct
{
  double re, im;
} tcc_cx_double;

static double cx_fabs(double x)
{
  union { double d; unsigned long long u; } v = {x};
  v.u &= 0x7FFFFFFFFFFFFFFFull;
  return v.d;
}

static double cx_copysign(double x, double s)
{
  union { double d; unsigned long long u; } v = {x}, w = {s};
  v.u = (v.u & 0x7FFFFFFFFFFFFFFFull) | (w.u & 0x8000000000000000ull);
  return v.d;
}

static int cx_isnan(double x) { return x != x; }
static int cx_isinf(double x) { return cx_fabs(x) == 1.0 / 0.0; }
static int cx_isfinite(double x) { return !cx_isnan(x) && !cx_isinf(x); }

/* The quotient in double; the float version rounds it, as wide arithmetic
 * for the single-precision case is what libgcc does on x86 too.  The
 * scaling is libgcc's (gcc 12+): halve near the top of the range, scale
 * tiny operands up by 1/DBL_EPSILON, and take another order when the ratio
 * is subnormal -- gcc.c-torture ieee/cdivchkd checks results near DBL_MIN
 * to a few bits. */
#define CX_RBIG (1.7976931348623157e308 / 2)
#define CX_RMIN 2.2250738585072014e-308
#define CX_RMIN2 2.220446049250313e-16
#define CX_RMINSCAL (1 / CX_RMIN2)
#define CX_RMAX2 (CX_RBIG * CX_RMIN2)
static void cx_div(double a, double b, double c, double d, double *pre, double *pim, double huge)
{
  double denom, ratio, x, y;
  if (cx_fabs(c) < cx_fabs(d))
  {
    if (cx_fabs(d) >= CX_RBIG)
      a /= 2, b /= 2, c /= 2, d /= 2;
    if (cx_fabs(d) < CX_RMIN2 ||
        (cx_fabs(a) < CX_RMIN && cx_fabs(b) < CX_RMAX2 && cx_fabs(d) < CX_RMAX2) ||
        (cx_fabs(b) < CX_RMIN && cx_fabs(a) < CX_RMAX2 && cx_fabs(d) < CX_RMAX2))
      a *= CX_RMINSCAL, b *= CX_RMINSCAL, c *= CX_RMINSCAL, d *= CX_RMINSCAL;
    ratio = c / d;
    denom = c * ratio + d;
    if (cx_fabs(ratio) > CX_RMIN)
    {
      x = (a * ratio + b) / denom;
      y = (b * ratio - a) / denom;
    }
    else
    {
      x = (c * (a / d) + b) / denom;
      y = (c * (b / d) - a) / denom;
    }
  }
  else
  {
    if (cx_fabs(c) >= CX_RBIG)
      a /= 2, b /= 2, c /= 2, d /= 2;
    if (cx_fabs(c) < CX_RMIN2 ||
        (cx_fabs(a) < CX_RMIN && cx_fabs(b) < CX_RMAX2 && cx_fabs(c) < CX_RMAX2) ||
        (cx_fabs(b) < CX_RMIN && cx_fabs(a) < CX_RMAX2 && cx_fabs(c) < CX_RMAX2))
      a *= CX_RMINSCAL, b *= CX_RMINSCAL, c *= CX_RMINSCAL, d *= CX_RMINSCAL;
    ratio = d / c;
    denom = d * ratio + c;
    if (cx_fabs(ratio) > CX_RMIN)
    {
      x = (b * ratio + a) / denom;
      y = (b - a * ratio) / denom;
    }
    else
    {
      x = (a + d * (b / c)) / denom;
      y = (b - d * (a / c)) / denom;
    }
  }
  if (cx_isnan(x) && cx_isnan(y))
  {
    if (c == 0.0 && d == 0.0 && (!cx_isnan(a) || !cx_isnan(b)))
    {
      x = cx_copysign(huge, c) * a;
      y = cx_copysign(huge, c) * b;
    }
    else if ((cx_isinf(a) || cx_isinf(b)) && cx_isfinite(c) && cx_isfinite(d))
    {
      a = cx_copysign(cx_isinf(a) ? 1.0 : 0.0, a);
      b = cx_copysign(cx_isinf(b) ? 1.0 : 0.0, b);
      x = huge * (a * c + b * d);
      y = huge * (b * c - a * d);
    }
    else if ((cx_isinf(c) || cx_isinf(d)) && cx_isfinite(a) && cx_isfinite(b))
    {
      c = cx_copysign(cx_isinf(c) ? 1.0 : 0.0, c);
      d = cx_copysign(cx_isinf(d) ? 1.0 : 0.0, d);
      x = 0.0 * (a * c + b * d);
      y = 0.0 * (b * c - a * d);
    }
  }
  *pre = x;
  *pim = y;
}

tcc_cx_double __divdc3(double a, double b, double c, double d)
{
  tcc_cx_double r;
  cx_div(a, b, c, d, &r.re, &r.im, 1.0 / 0.0);
  return r;
}

tcc_cx_float __divsc3(float a, float b, float c, float d)
{
  double re, im;
  tcc_cx_float r;
  cx_div(a, b, c, d, &re, &im, 1.0 / 0.0);
  r.re = (float)re;
  r.im = (float)im;
  return r;
}

/* The same for _Complex long double, libgcc's __divxc3: x87 80-bit, scaled
 * with long double's range and epsilon.  The _Complex return is the
 * COMPLEX_X87 class (st(0) real, st(1) imaginary); a struct of two long
 * doubles would go to memory. */
static long double cx_fabsl(long double x) { return x < 0 ? -x : x == 0 ? 0.0L : x; }

static long double cx_copysignl(long double x, long double s)
{
  union { long double l; struct { unsigned long long m; unsigned short se; } p; } v, w;
  v.l = x;
  w.l = s;
  v.p.se = (unsigned short)((v.p.se & 0x7FFF) | (w.p.se & 0x8000));
  return v.l;
}

static int cx_isnanl(long double x) { return x != x; }
static int cx_isinfl(long double x) { return !cx_isnanl(x) && cx_fabsl(x) == 1.0L / 0.0L; }
static int cx_isfinitel(long double x) { return !cx_isnanl(x) && !cx_isinfl(x); }

#define CX_RBIGL (1.18973149535723176502e+4932L / 2)
#define CX_RMINL 3.36210314311209350626e-4932L
#define CX_RMIN2L 1.08420217248550443401e-19L
#define CX_RMINSCALL (1 / CX_RMIN2L)
#define CX_RMAX2L (CX_RBIGL * CX_RMIN2L)

_Complex long double __divxc3(long double a, long double b, long double c, long double d)
{
  long double denom, ratio, x, y, huge = 1.0L / 0.0L;
  union { _Complex long double z; long double p[2]; } r;
  if (cx_fabsl(c) < cx_fabsl(d))
  {
    if (cx_fabsl(d) >= CX_RBIGL)
      a /= 2, b /= 2, c /= 2, d /= 2;
    if (cx_fabsl(d) < CX_RMIN2L ||
        (cx_fabsl(a) < CX_RMINL && cx_fabsl(b) < CX_RMAX2L && cx_fabsl(d) < CX_RMAX2L) ||
        (cx_fabsl(b) < CX_RMINL && cx_fabsl(a) < CX_RMAX2L && cx_fabsl(d) < CX_RMAX2L))
      a *= CX_RMINSCALL, b *= CX_RMINSCALL, c *= CX_RMINSCALL, d *= CX_RMINSCALL;
    ratio = c / d;
    denom = c * ratio + d;
    if (cx_fabsl(ratio) > CX_RMINL)
    {
      x = (a * ratio + b) / denom;
      y = (b * ratio - a) / denom;
    }
    else
    {
      x = (c * (a / d) + b) / denom;
      y = (c * (b / d) - a) / denom;
    }
  }
  else
  {
    if (cx_fabsl(c) >= CX_RBIGL)
      a /= 2, b /= 2, c /= 2, d /= 2;
    if (cx_fabsl(c) < CX_RMIN2L ||
        (cx_fabsl(a) < CX_RMINL && cx_fabsl(b) < CX_RMAX2L && cx_fabsl(c) < CX_RMAX2L) ||
        (cx_fabsl(b) < CX_RMINL && cx_fabsl(a) < CX_RMAX2L && cx_fabsl(c) < CX_RMAX2L))
      a *= CX_RMINSCALL, b *= CX_RMINSCALL, c *= CX_RMINSCALL, d *= CX_RMINSCALL;
    ratio = d / c;
    denom = d * ratio + c;
    if (cx_fabsl(ratio) > CX_RMINL)
    {
      x = (b * ratio + a) / denom;
      y = (b - a * ratio) / denom;
    }
    else
    {
      x = (a + d * (b / c)) / denom;
      y = (b - d * (a / c)) / denom;
    }
  }
  if (cx_isnanl(x) && cx_isnanl(y))
  {
    if (c == 0.0L && d == 0.0L && (!cx_isnanl(a) || !cx_isnanl(b)))
    {
      x = cx_copysignl(huge, c) * a;
      y = cx_copysignl(huge, c) * b;
    }
    else if ((cx_isinfl(a) || cx_isinfl(b)) && cx_isfinitel(c) && cx_isfinitel(d))
    {
      a = cx_copysignl(cx_isinfl(a) ? 1.0L : 0.0L, a);
      b = cx_copysignl(cx_isinfl(b) ? 1.0L : 0.0L, b);
      x = huge * (a * c + b * d);
      y = huge * (b * c - a * d);
    }
    else if ((cx_isinfl(c) || cx_isinfl(d)) && cx_isfinitel(a) && cx_isfinitel(b))
    {
      c = cx_copysignl(cx_isinfl(c) ? 1.0L : 0.0L, c);
      d = cx_copysignl(cx_isinfl(d) ? 1.0L : 0.0L, d);
      x = 0.0L * (a * c + b * d);
      y = 0.0L * (b * c - a * d);
    }
  }
  r.p[0] = x;
  r.p[1] = y;
  return r.z;
}

/* binary16 / bfloat16, for objects gcc made: a half in an xmm, as a
 * conversion of the compiler's own passes and returns it (its helpers,
 * lib/fp/soft/fp16.c and bf16.c, have other names here). */
float __extendhfsf2(_Float16 h) { return h; }
_Float16 __truncsfhf2(float f) { return f; }
_Float16 __truncdfhf2(double d) { return d; }
float __extendbfsf2(__bf16 b) { return b; }
__bf16 __truncsfbf2(float f) { return f; }
__bf16 __truncdfbf2(double d) { return d; }
__bf16 __floatdibf(long long s) { return s; }
__bf16 __floatundibf(unsigned long long u) { return u; }
