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
 * BFloat16 Conversions - __bf16
 * Implements the libgcc entry points the compiler calls for bfloat16, the top
 * 16 bits of an IEEE 754 binary32 (8-bit exponent, 7-bit mantissa, 2 bytes):
 * __extendbfsf2 bfloat16 -> binary32 (exact: the bits are the top half),
 * __truncsfbf2 binary32 -> bfloat16,
 * __truncdfbf2 binary64 -> bfloat16.
 * Pure bit manipulation: converting a bf16 is a rounding, never arithmetic, so
 * this file needs no FPU and no other part of the FP runtime.
 */

#include "../fp_abi.h"
#include "soft_common.h"

#ifdef __x86_64__ /* libgcc's have the half in an xmm: x86_64_libgcc.c */
#define __truncsfbf2 __tcc_truncsfbf2
#define __extendbfsf2 __tcc_extendbfsf2
#define __truncdfbf2 __tcc_truncdfbf2
#define __floatundibf __tcc_floatundibf
#define __floatdibf __tcc_floatdibf
#endif

/* binary32 -> bfloat16: round to nearest, ties to even, on bit 16. */
unsigned short __truncsfbf2(float f)
{
  union
  {
    float f;
    uint32_t u;
  } v;
  uint32_t bits, mant;
  unsigned short sign;

  v.f = f;
  bits = v.u;
  sign = (unsigned short)((bits >> 16) & 0x8000);
  mant = bits & 0x7FFFFF;

  if (((bits >> 23) & 0xFF) == 0xFF)
    return sign | 0x7F80 | (mant ? 0x40 : 0); /* inf, and a quiet NaN */

  /* bf16 is the top 16 bits of a float -- same exponent width and bias -- so
     the conversion is the low 16 bits rounded away: add half an ulp plus the
     kept bit's parity, then drop the low half.  A carry out of the mantissa
     carries into the exponent (and at the top to infinity), which is exactly
     the overflow behaviour; a float subnormal has the same exponent field (0)
     as a bf16 subnormal, so the truncation is the rounding there too. */
  bits += 0x7FFF + ((bits >> 16) & 1);
  return (unsigned short)(bits >> 16);
}

/* bfloat16 -> binary32: every bf16 value is a binary32 value, the subnormals
   and the NaN encodings included -- the bits are the top half of the float. */
float __extendbfsf2(unsigned short b)
{
  union
  {
    float f;
    uint32_t u;
  } v;
  v.u = (uint32_t)b << 16;
  return v.f;
}

/* binary64 -> bfloat16, the same rounding as above from a 52-bit mantissa.
   The exponent widths differ (11 against 8), so this rounds explicitly and
   renormalizes a double that lands in the bf16 subnormal range. */
unsigned short __truncdfbf2(double d)
{
  union
  {
    double d;
    uint64_t u;
  } v;
  uint64_t bits, mant, kept, rest, rem, halfway;
  unsigned short sign;
  uint32_t exp;
  int e, shift;

  v.d = d;
  bits = v.u;
  sign = (unsigned short)((bits >> 48) & 0x8000);
  mant = bits & 0x000FFFFFFFFFFFFFULL;
  exp = (uint32_t)((bits >> 52) & 0x7FF);

  if (exp == 0x7FF)
    return sign | 0x7F80 | (mant ? 0x40 : 0); /* inf, and a quiet NaN */
  if (exp == 0)
    return sign; /* a binary64 subnormal is below half of the smallest bf16 */

  e = (int)exp - DOUBLE_EXPONENT_BIAS + 127; /* the bf16's biased exponent */
  if (e >= 255)
    return sign | 0x7F80; /* 2^128 and above: past the largest bf16 */

  if (e > 0)
  {
    /* a normal bf16: round the 52 mantissa bits to 7.  A carry out of the
       mantissa is added into the exponent field -- the next power of two --
       and at e == 254 that sum is the 0x7F80 infinity encoding. */
    kept = mant >> 45;
    rem = mant & ((1ULL << 45) - 1);
    halfway = 1ULL << 44;
    if (rem > halfway || (rem == halfway && (kept & 1)))
      kept++;
    return (unsigned short)(sign | (((uint32_t)e << 7) + kept));
  }

  if (e < -7)
    return sign; /* below half of the smallest bf16 subnormal: zero, signed */

  /* a normal binary64 in the bf16 subnormal range: 53 bits with the hidden
     one, shifted onto the 2^-133 grid so that a rounded-up 0x80 is the
     smallest normal */
  rest = mant | (1ULL << 52);
  shift = 46 - e; /* 46..53 */
  kept = rest >> shift;
  rem = rest & ((1ULL << shift) - 1);
  halfway = 1ULL << (shift - 1);
  if (rem > halfway || (rem == halfway && (kept & 1)))
    kept++;
  return (unsigned short)(sign | kept);
}

/* uint64 -> bfloat16 with a single round-to-nearest, ties-to-even. */
unsigned short __floatundibf(uint64_t u)
{
  uint64_t kept, rem, halfway, tmp;
  int msb, e, shift;

  if (!u)
    return 0;
  msb = 0;
  tmp = u;
  if (tmp >> 32)
    msb += 32, tmp >>= 32;
  if (tmp >> 16)
    msb += 16, tmp >>= 16;
  if (tmp >> 8)
    msb += 8, tmp >>= 8;
  if (tmp >> 4)
    msb += 4, tmp >>= 4;
  if (tmp >> 2)
    msb += 2, tmp >>= 2;
  if (tmp >> 1)
    msb += 1;

  e = msb + 127;
  if (msb <= 7)
    return (unsigned short)(((uint32_t)e << 7) | ((u << (7 - msb)) & 0x7Fu));

  shift = msb - 7;
  kept = u >> shift; /* 0x80..0xff */
  rem = u & ((1ULL << shift) - 1);
  halfway = 1ULL << (shift - 1);
  if (rem > halfway || (rem == halfway && (kept & 1)))
    kept++;
  return (unsigned short)(((uint32_t)(e - 1) << 7) + kept);
}

/* int64 -> bfloat16 with a single round-to-nearest, ties-to-even. */
unsigned short __floatdibf(int64_t s)
{
  if (s >= 0)
    return __floatundibf((uint64_t)s);
  return (unsigned short)(0x8000u | __floatundibf((uint64_t)(-(s + 1)) + 1ULL));
}
