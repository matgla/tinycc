/* docs/bugs/divsc3-scaling-overflow-nan.md: __divsc3 (lib/fp/soft/divc3.c)
 * turned finite or recoverable quotients into inf/NaN.  The float Smith
 * algorithm scaled a and b by 2^23 when the denominator was tiny (overflowing
 * them), reassociated b/d or a/c into inf before multiplying by a zero or
 * tiny factor, and let (b * ratio) + a overflow for large a and b with a
 * denominator of 1 + 1i.  The first four cases are the report's reproducers;
 * the rest are neighbours that were already correct (ordinary division, a
 * quotient that genuinely overflows to inf, subnormal numerator and
 * denominator, nonzero/zero, finite/infinite, and a NaN numerator). */
#include <stdio.h>
#include <string.h>
#include <float.h>
#include <math.h>

__attribute__((noinline)) float _Complex dv(float a, float b, float c, float d)
{
  float _Complex x = __builtin_complex(a, b), y = __builtin_complex(c, d);
  return x / y;
}

static unsigned bits(float f)
{
  unsigned u;
  memcpy(&u, &f, 4);
  if ((u & 0x7fffffffu) > 0x7f800000u)
    u = 0x7fc00000u;
  return u;
}

static void t(float a, float b, float c, float d)
{
  float _Complex r = dv(a, b, c, d);
  printf("%08x %08x\n", bits(__real__ r), bits(__imag__ r));
}

int main(void)
{
  volatile float finf = 1.0f / 0.0f;
  volatile float fnan = 0.0f / 0.0f;

  /* report reproducers */
  t(FLT_MAX, FLT_MAX, 1, 1);                 /* FLT_MAX + 0i */
  t(FLT_MAX, FLT_MAX, FLT_MIN, FLT_MIN);     /* +inf + 0i */
  t(0, 1, 0x1p-140f, 0);                     /* 0 + inf i */
  t(0, FLT_MAX, 0, 0x1p-140f);               /* inf + 0i */
  /* report example from t1..t4 */
  t(0x1p-149f, 0x1p126f, 0x1p-149f, 0x1p-23f); /* +inf + 0x1p-129 i */

  /* neighbours that were already correct */
  t(1, 2, 3, 4);
  t(0, 0, 1, 1);
  t(FLT_MAX, 0, 1, 1);
  t(1, 2, 0x1p-140f, 0);          /* quotient genuinely overflows: inf + inf i */
  t(0x1p-149f, 0, 1, 0);          /* subnormal numerator */
  t(1, 0, 0x1p-149f, 0);          /* quotient genuinely overflows: +inf */
  t(1, -2, 0, 0);                 /* nonzero / zero: +inf - inf i */
  t(1, 1, finf, finf);            /* finite / infinite: 0 + 0i */
  t(fnan, 1, 1, 1);               /* NaN numerator: NaN + NaN i */
  return 0;
}
