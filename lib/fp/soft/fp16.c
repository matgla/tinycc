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
 * Binary16 Conversions - _Float16 / __fp16
 * Implements the libgcc entry points the compiler calls for IEEE 754 binary16:
 * __gnu_h2f_ieee (__extendhfsf2) binary16 -> binary32,
 * __gnu_f2h_ieee (__truncsfhf2) binary32 -> binary16,
 * __truncdfhf2 binary64 -> binary16.
 * Pure bit manipulation: converting a half is a rounding, never arithmetic, so
 * this file needs no FPU and no other part of the FP runtime.
 */

#include "../fp_abi.h"
#include "soft_common.h"

#ifdef __x86_64__ /* libgcc's have the half in an xmm: x86_64_libgcc.c */
#define __extendhfsf2 __tcc_extendhfsf2
#define __truncsfhf2 __tcc_truncsfhf2
#define __truncdfhf2 __tcc_truncdfhf2
#endif

/* binary16: 1 sign bit, 5 exponent bits (bias 15), 10 mantissa bits.
 * The subnormal range reaches 2^-24, which is also the finest grid step the
 * rounding of a wider value has to respect. */
#define HALF_SIGN_BIT 0x8000
#define HALF_INF 0x7C00
#define HALF_MAX_BIASED_EXP 31 /* the biased exponent that means inf or NaN */

/* binary16 -> binary32: every binary16 value is a binary32 value, the
 * subnormals included. */
float __gnu_h2f_ieee(unsigned short h)
{
  union
  {
    float f;
    uint32_t u;
  } v;
  uint32_t sign = (uint32_t)(h & HALF_SIGN_BIT) << 16;
  uint32_t exp = (uint32_t)((h >> 10) & 0x1F);
  uint32_t mant = (uint32_t)(h & 0x3FF);

  if (exp == 0)
  {
    /* mant * 2^-24, exact in binary32 */
    v.f = (float)mant * 5.9604644775390625e-8f;
    if (sign)
      v.f = -v.f;
    return v.f;
  }
  if (exp == 0x1F)
  {
    v.u = sign | 0x7F800000u | (mant << 13); /* inf, NaN */
    return v.f;
  }
  v.u = sign | ((exp - 15u + FLOAT_EXPONENT_BIAS) << 23) | (mant << 13);
  return v.f;
}

float __extendhfsf2(unsigned short h)
{
  return __gnu_h2f_ieee(h);
}

/* binary32 -> binary16: round to nearest, ties to even, including the
 * subnormal range and the overflow to infinity that binary16 has and binary32
 * does not. */
unsigned short __gnu_f2h_ieee(float f)
{
  union
  {
    float f;
    uint32_t u;
  } v;
  uint32_t bits, mant, kept, rest, rem, halfway;
  unsigned short sign;
  int exp, shift;

  v.f = f;
  bits = v.u;
  sign = (unsigned short)((bits >> 16) & HALF_SIGN_BIT);
  mant = bits & 0x7FFFFF;

  if (((bits >> 23) & 0xFF) == 0xFF)
    return sign | HALF_INF | (mant ? 0x200 : 0); /* inf, and a quiet NaN */
  if (((bits >> 23) & 0xFF) == 0)
    return sign; /* a binary32 subnormal is below half of the smallest half */

  exp = (int)(bits >> 23 & 0xFF) - FLOAT_EXPONENT_BIAS + 15;
  if (exp >= HALF_MAX_BIASED_EXP)
    return sign | HALF_INF; /* 2^16 and above: past the largest half */

  if (exp > 0)
  {
    /* a normal binary16: round the 23 mantissa bits to 10 */
    kept = mant >> 13;
    rem = mant & 0x1FFF;
    halfway = 0x1000;
    if (rem > halfway || (rem == halfway && (kept & 1)))
      kept++;
    /* added, not or-ed: a carry out of the mantissa (kept == 0x400) bumps the
       exponent, and from the largest one it makes 0x7c00, the infinity */
    return sign | (unsigned short)((exp << 10) + kept);
  }

  if (exp < -10)
    return sign; /* below half of the smallest subnormal: zero, signed */

  /* a normal binary32 in the subnormal range of a binary16: 24 bits with the
     hidden one, shifted so that a rounded-up 0x400 is the smallest normal */
  rest = mant | 0x800000;
  shift = 14 - exp; /* 4..24 */
  kept = rest >> shift;
  rem = rest & ((1u << shift) - 1);
  halfway = 1u << (shift - 1);
  if (rem > halfway || (rem == halfway && (kept & 1)))
    kept++;
  return sign | (unsigned short)kept;
}

unsigned short __truncsfhf2(float f)
{
  return __gnu_f2h_ieee(f);
}

/* binary64 -> binary16, the same rounding as above from a 52-bit mantissa. */
unsigned short __truncdfhf2(double d)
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
  sign = (unsigned short)((bits >> 48) & HALF_SIGN_BIT);
  mant = bits & 0x000FFFFFFFFFFFFFULL;
  exp = (uint32_t)((bits >> 52) & 0x7FF);

  if (exp == 0x7FF)
    return sign | HALF_INF | (mant ? 0x200 : 0);
  if (exp == 0)
    return sign; /* a binary64 subnormal is below half of the smallest half */

  e = (int)exp - DOUBLE_EXPONENT_BIAS + 15;
  if (e >= HALF_MAX_BIASED_EXP)
    return sign | HALF_INF;

  if (e > 0)
  {
    kept = mant >> 42;
    rem = mant & ((1ULL << 42) - 1);
    halfway = 1ULL << 41;
    if (rem > halfway || (rem == halfway && (kept & 1)))
      kept++;
    return sign | (unsigned short)((e << 10) + kept);
  }

  if (e < -10)
    return sign;

  /* 53 bits with the hidden one, shifted to the binary16 grid (2^-24) */
  rest = mant | (1ULL << 52);
  shift = 43 - e; /* 43..53 */
  kept = rest >> shift;
  rem = rest & ((1ULL << shift) - 1);
  halfway = 1ULL << (shift - 1);
  if (rem > halfway || (rem == halfway && (kept & 1)))
    kept++;
  return sign | (unsigned short)kept;
}
