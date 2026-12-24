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

/*
 * Complex division - __divsc3 (float) and __divdc3 (double)
 *
 * (a_real + i a_imag) / (b_real + i b_imag) with C11 Annex G's infinities and
 * NaNs: what the compiler calls for `/` on _Complex operands (the backend,
 * arm-thumb-fp.c, emits the call; the names and signatures are libgcc's).
 * Part of every FP runtime variant (soft, vfpv4-sp, vfpv5-dp, rp2350, static
 * and shared), because the arithmetic inside is the variant's own: built with
 * -mfloat-abi=soft its float and double operations are calls into the same
 * archive, so it links wherever the archive does.  It used to be the libc's
 * (math_runtime.c), which left programs not linked with that libc -- and the
 * libc depending on a compiler's runtime contract -- to find it elsewhere.
 *
 * Base-PCS only, like the rest of these libraries: a -mfloat-abi=hard program
 * links no FP runtime (tccelf_get_fp_lib_name) and takes libgcc's, whose
 * arguments arrive in s0-s3 / d0-d3.
 *
 * Smith's algorithm is only accurate while the intermediate ratio and
 * denominator stay inside the exponent range.  Where they do not, the naive
 * form silently underflows a whole component to zero -- for
 * (0x1.0b1600p-133 + 0x1.5e1c28p+54i) / (-0x1.cdec8cp-119 + 0x1.1e72ccp+32i)
 * the ratio is 2^-151, below the smallest subnormal float, so the imaginary
 * part came out 0 instead of -0x1.f89220p-129.  gcc.c-torture's cdivchk{f,d,ld}
 * exist to catch exactly that.
 *
 * The scaling below is libgcc2.c's: pre-scale the operands away from the ends
 * of the range, and when the ratio itself is subnormal, reassociate so the
 * division happens before the multiplication instead of after.  The NaN
 * recovery afterwards restores the infinities and zeros that the scaled form
 * computes as NaN+iNaN (nonzero/zero, infinite/finite, finite/infinite).
 *
 * __divsc3 does not run that algorithm in float: the scale-up by 2^23 for a
 * tiny denominator, the reassociated b/d or a/c, and (b * ratio) + a for
 * large a and b all overflow float before the final division, turning
 * finite quotients into inf or NaN.  Double has roughly 900 binary orders
 * of headroom over the whole float range, so the float version widens its
 * operands, calls __divdc3, and narrows the result: every intermediate
 * stays finite whenever the quotient is, and __divdc3's own scaling never
 * fires for a float input except the harmless scale-up of a denominator
 * below DBL_EPSILON (a float numerator scaled by 2^52 still fits double).
 */

#include <float.h>

float _Complex __divsc3(float a_real, float a_imag, float b_real, float b_imag);
double _Complex __divdc3(double a_real, double a_imag, double b_real, double b_imag);

/* Built here rather than taken from <math.h>: the runtime has no libc. */
#define INFINITY_D (1.0 / 0.0)

typedef union
{
  double value;
  unsigned long long bits;
} double_bits;

typedef union
{
  float _Complex value;
  struct
  {
    float real;
    float imag;
  } parts;
} float_complex_parts;

typedef union
{
  double _Complex value;
  struct
  {
    double real;
    double imag;
  } parts;
} double_complex_parts;

float _Complex __divsc3(float a_real, float a_imag, float b_real, float b_imag)
{
  double_complex_parts q;
  float_complex_parts result;

  q.value = __divdc3((double)a_real, (double)a_imag, (double)b_real, (double)b_imag);
  result.parts.real = (float)q.parts.real;
  result.parts.imag = (float)q.parts.imag;
  return result.value;
}

/* Smith's algorithm with the scaling described above; __divsc3 widens to
   double and calls this, so the float version never evaluates it in float. */
#define RBIG_D (DBL_MAX / 2)
#define RMIN_D DBL_MIN
#define RMIN2_D DBL_EPSILON
#define RMINSCAL_D (1 / DBL_EPSILON)
#define RMAX2_D (RBIG_D * RMIN2_D)

static double fabs_d(double value)
{
  return value < 0.0 ? -value : value;
}

static int isnan_d(double value)
{
  return value != value;
}

static int isinf_d(double value)
{
  double_bits repr;

  repr.value = value;
  return (repr.bits & 0x7fffffffffffffffull) == 0x7ff0000000000000ull;
}

static int isfinite_d(double value)
{
  double_bits repr;

  repr.value = value;
  return (repr.bits & 0x7ff0000000000000ull) != 0x7ff0000000000000ull;
}

static double copysign_d(double magnitude, double sign)
{
  double_bits m;
  double_bits s;

  m.value = magnitude;
  s.value = sign;
  m.bits = (m.bits & 0x7fffffffffffffffull) | (s.bits & 0x8000000000000000ull);
  return m.value;
}

double _Complex __divdc3(double a_real, double a_imag, double b_real, double b_imag)
{
  double a = a_real;
  double b = a_imag;
  double c = b_real;
  double d = b_imag;
  double ratio;
  double denom;
  double x;
  double y;
  double_complex_parts result;

  if (fabs_d(c) < fabs_d(d))
  {
    if (fabs_d(d) >= RBIG_D)
    {
      a = a / 2;
      b = b / 2;
      c = c / 2;
      d = d / 2;
    }
    if (fabs_d(d) < RMIN2_D)
    {
      a = a * RMINSCAL_D;
      b = b * RMINSCAL_D;
      c = c * RMINSCAL_D;
      d = d * RMINSCAL_D;
    }
    else if (((fabs_d(a) < RMIN_D) && (fabs_d(b) < RMAX2_D) && (fabs_d(d) < RMAX2_D)) ||
             ((fabs_d(b) < RMIN_D) && (fabs_d(a) < RMAX2_D) && (fabs_d(d) < RMAX2_D)))
    {
      a = a * RMINSCAL_D;
      b = b * RMINSCAL_D;
      c = c * RMINSCAL_D;
      d = d * RMINSCAL_D;
    }
    ratio = c / d;
    denom = (c * ratio) + d;
    if (fabs_d(ratio) > RMIN_D)
    {
      x = ((a * ratio) + b) / denom;
      y = ((b * ratio) - a) / denom;
    }
    else
    {
      x = ((c * (a / d)) + b) / denom;
      y = ((c * (b / d)) - a) / denom;
    }
  }
  else
  {
    if (fabs_d(c) >= RBIG_D)
    {
      a = a / 2;
      b = b / 2;
      c = c / 2;
      d = d / 2;
    }
    if (fabs_d(c) < RMIN2_D)
    {
      a = a * RMINSCAL_D;
      b = b * RMINSCAL_D;
      c = c * RMINSCAL_D;
      d = d * RMINSCAL_D;
    }
    else if (((fabs_d(a) < RMIN_D) && (fabs_d(b) < RMAX2_D) && (fabs_d(c) < RMAX2_D)) ||
             ((fabs_d(b) < RMIN_D) && (fabs_d(a) < RMAX2_D) && (fabs_d(c) < RMAX2_D)))
    {
      a = a * RMINSCAL_D;
      b = b * RMINSCAL_D;
      c = c * RMINSCAL_D;
      d = d * RMINSCAL_D;
    }
    ratio = d / c;
    denom = (d * ratio) + c;
    if (fabs_d(ratio) > RMIN_D)
    {
      x = ((b * ratio) + a) / denom;
      y = (b - (a * ratio)) / denom;
    }
    else
    {
      x = (a + (d * (b / c))) / denom;
      y = (b - (d * (a / c))) / denom;
    }
  }

  /* One NaN part is enough: the scaled form also computes inf+iNaN or
     NaN+iinf for an infinite numerator or a zero denominator, and those
     recover the same way as NaN+iNaN.  The branches below still check
     the operands, so a NaN that no branch explains is returned as-is. */
  if (isnan_d(x) || isnan_d(y))
  {
    if (c == 0.0 && d == 0.0 && (!isnan_d(a) || !isnan_d(b)))
    {
      x = copysign_d(INFINITY_D, c) * a;
      y = copysign_d(INFINITY_D, c) * b;
    }
    else if ((isinf_d(a) || isinf_d(b)) && isfinite_d(c) && isfinite_d(d))
    {
      a = copysign_d(isinf_d(a) ? 1.0 : 0.0, a);
      b = copysign_d(isinf_d(b) ? 1.0 : 0.0, b);
      x = INFINITY_D * (a * c + b * d);
      y = INFINITY_D * (b * c - a * d);
    }
    else if ((isinf_d(c) || isinf_d(d)) && isfinite_d(a) && isfinite_d(b))
    {
      c = copysign_d(isinf_d(c) ? 1.0 : 0.0, c);
      d = copysign_d(isinf_d(d) ? 1.0 : 0.0, d);
      x = 0.0 * (a * c + b * d);
      y = 0.0 * (b * c - a * d);
    }
  }

  result.parts.real = x;
  result.parts.imag = y;
  return result.value;
}
