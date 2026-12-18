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
 * Soft-float Addition - Single Precision
 * Implements __aeabi_fadd and __aeabi_fsub for ARM EABI
 * Pure software IEEE 754 implementation - no FPU required
 */

#include "../fp_abi.h"
#include "soft_common.h"

/* Add two single-precision floats in software */
float __aeabi_fadd(float a, float b)
{
  union
  {
    float f;
    uint32_t u;
  } ua = {.f = a}, ub = {.f = b}, ur;
  uint32_t a_bits = ua.u, b_bits = ub.u;

  int a_sign = float_sign(a_bits);
  int b_sign = float_sign(b_bits);
  int a_exp = float_exp(a_bits);
  int b_exp = float_exp(b_bits);
  uint32_t a_mant = float_mant(a_bits);
  uint32_t b_mant = float_mant(b_bits);

  /* Handle NaN */
  if (is_nan_f(a_bits))
  {
    ur.u = a_bits;
    return ur.f;
  }
  if (is_nan_f(b_bits))
  {
    ur.u = b_bits;
    return ur.f;
  }

  /* Handle infinity */
  if (is_inf_f(a_bits))
  {
    if (is_inf_f(b_bits) && (a_sign != b_sign))
    {
      ur.u = 0x7FC00000U; /* NaN */
      return ur.f;
    }
    ur.u = a_bits;
    return ur.f;
  }
  if (is_inf_f(b_bits))
  {
    ur.u = b_bits;
    return ur.f;
  }

  /* Handle zero.
   * IEEE 754 §6.3: when both operands are zero, the result is +0 unless
   * both are negative (round-to-nearest mode). */
  if (is_zero_f(a_bits) && is_zero_f(b_bits))
  {
    ur.u = (a_sign && b_sign) ? FLOAT_SIGN_BIT : 0;
    return ur.f;
  }
  if (is_zero_f(a_bits))
  {
    ur.u = b_bits;
    return ur.f;
  }
  if (is_zero_f(b_bits))
  {
    ur.u = a_bits;
    return ur.f;
  }

  /* Add the implicit bit for normals.  A subnormal has a stored exponent of 0
   * but an *effective* exponent of 1 (it is 0.mant x 2^-126, not 0.mant x
   * 2^-127); using the stored 0 here misaligns every subnormal by one binade. */
  if (a_exp != 0)
    a_mant |= FLOAT_IMPLICIT_BIT;
  else
    a_exp = 1;
  if (b_exp != 0)
    b_mant |= FLOAT_IMPLICIT_BIT;
  else
    b_exp = 1;

  /* Carry SFP_GRS guard bits so the alignment shift below cannot silently
   * discard the information the final rounding depends on. */
  a_mant <<= SFP_GRS;
  b_mant <<= SFP_GRS;

  /* Align exponents, accumulating everything shifted out into the sticky bit. */
  int exp_diff = a_exp - b_exp;
  int result_exp;
  uint32_t result_mant;
  int result_sign;

  if (exp_diff > 0)
  {
    b_mant = sfp_shr_sticky32(b_mant, exp_diff);
    result_exp = a_exp;
  }
  else if (exp_diff < 0)
  {
    a_mant = sfp_shr_sticky32(a_mant, -exp_diff);
    result_exp = b_exp;
  }
  else
  {
    result_exp = a_exp;
  }

  /* Add or subtract mantissas.  Normalization, gradual underflow, rounding and
   * overflow are all handled by sfp_round_pack_float(). */
  if (a_sign == b_sign)
  {
    result_mant = a_mant + b_mant;
    result_sign = a_sign;
  }
  else
  {
    if (a_mant >= b_mant)
    {
      result_mant = a_mant - b_mant;
      result_sign = a_sign;
    }
    else
    {
      result_mant = b_mant - a_mant;
      result_sign = b_sign;
    }
    /* Exact cancellation is +0 in round-to-nearest, regardless of operand
     * signs (IEEE 754 section 6.3). */
    if (result_mant == 0)
    {
      ur.u = 0;
      return ur.f;
    }
  }

  ur.u = sfp_round_pack_float(result_sign, result_exp, result_mant);
  return ur.f;
}

/* Subtract two single-precision floats */
float __aeabi_fsub(float a, float b)
{
  union
  {
    float f;
    uint32_t u;
  } ub = {.f = b};
  ub.u ^= FLOAT_SIGN_BIT;
  return __aeabi_fadd(a, ub.f);
}
