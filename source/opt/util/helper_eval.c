/*
 *  TCC IR - compile-time evaluation of runtime helper calls
 *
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


#define USING_GLOBALS

#include "ir.h"
#include "opt_utils.h"
#include <math.h>

typedef enum
{
  HE_CMP3,     /* signed 64-bit three-way compare */
  HE_CMP3_U,
  HE_DIV,
  HE_DIV_U,
  HE_MOD,
  HE_MOD_U,
  HE_MUL,
  HE_SHL,
  HE_SHR,
  HE_SAR,
  HE_BSWAP32,
  HE_BSWAP64,
  /* From here on the arguments are the bit patterns of float or double values. */
  HE_FADD,
  HE_FSUB,
  HE_FMUL,
  HE_FDIV,
  HE_COPYSIGN,
  HE_FCMP3,
  HE_ISINF,
  HE_ISNAN,
  HE_FINITE,
  HE_F2I,
  HE_F2U,
  HE_WIDEN,
  HE_NARROW,
  HE_I2F,
  HE_U2F
} HelperKind;

#define HE_D 1 /* operates on doubles */

static const struct HelperOp
{
  const char *name;
  uint8_t kind, flags, nargs, result;
} helper_ops[] = {
    {"__aeabi_lcmp", HE_CMP3, 0, 2, IR_HELPER_I32},
    {"__aeabi_ulcmp", HE_CMP3_U, 0, 2, IR_HELPER_I32},
    {"__aeabi_ldivmod", HE_DIV, 0, 2, IR_HELPER_I64},
    {"__aeabi_uldivmod", HE_DIV_U, 0, 2, IR_HELPER_I64},
    {"__aeabi_lmod", HE_MOD, 0, 2, IR_HELPER_I64},
    {"__aeabi_ulmod", HE_MOD_U, 0, 2, IR_HELPER_I64},
    {"__aeabi_lmul", HE_MUL, 0, 2, IR_HELPER_I64},
    {"__aeabi_llsl", HE_SHL, 0, 2, IR_HELPER_I64},
    {"__aeabi_llsr", HE_SHR, 0, 2, IR_HELPER_I64},
    {"__aeabi_lasr", HE_SAR, 0, 2, IR_HELPER_I64},
    {"__bswapsi2", HE_BSWAP32, 0, 1, IR_HELPER_I32},
    {"__bswapdi3", HE_BSWAP64, 0, 1, IR_HELPER_I64},
    {"__aeabi_fadd", HE_FADD, 0, 2, IR_HELPER_F32},
    {"__aeabi_fsub", HE_FSUB, 0, 2, IR_HELPER_F32},
    {"__aeabi_fmul", HE_FMUL, 0, 2, IR_HELPER_F32},
    {"__aeabi_fdiv", HE_FDIV, 0, 2, IR_HELPER_F32},
    {"__aeabi_dadd", HE_FADD, HE_D, 2, IR_HELPER_F64},
    {"__aeabi_dsub", HE_FSUB, HE_D, 2, IR_HELPER_F64},
    {"__aeabi_dmul", HE_FMUL, HE_D, 2, IR_HELPER_F64},
    {"__aeabi_ddiv", HE_FDIV, HE_D, 2, IR_HELPER_F64},
    {"copysignf", HE_COPYSIGN, 0, 2, IR_HELPER_F32},
    {"__copysignf", HE_COPYSIGN, 0, 2, IR_HELPER_F32},
    {"copysign", HE_COPYSIGN, HE_D, 2, IR_HELPER_F64},
    {"__copysign", HE_COPYSIGN, HE_D, 2, IR_HELPER_F64},
    {"__aeabi_cfcmple", HE_FCMP3, 0, 2, IR_HELPER_I32},
    {"__aeabi_cfcmpeq", HE_FCMP3, 0, 2, IR_HELPER_I32},
    {"__aeabi_cdcmple", HE_FCMP3, HE_D, 2, IR_HELPER_I32},
    {"__aeabi_cdcmpeq", HE_FCMP3, HE_D, 2, IR_HELPER_I32},
    {"isinff", HE_ISINF, 0, 1, IR_HELPER_I32},
    {"__isinff", HE_ISINF, 0, 1, IR_HELPER_I32},
    {"isinf", HE_ISINF, HE_D, 1, IR_HELPER_I32},
    {"__isinf", HE_ISINF, HE_D, 1, IR_HELPER_I32},
    {"__isinfd", HE_ISINF, HE_D, 1, IR_HELPER_I32},
    {"isnanf", HE_ISNAN, 0, 1, IR_HELPER_I32},
    {"__isnanf", HE_ISNAN, 0, 1, IR_HELPER_I32},
    {"isnan", HE_ISNAN, HE_D, 1, IR_HELPER_I32},
    {"__isnan", HE_ISNAN, HE_D, 1, IR_HELPER_I32},
    {"__isnand", HE_ISNAN, HE_D, 1, IR_HELPER_I32},
    {"finitef", HE_FINITE, 0, 1, IR_HELPER_I32},
    {"__finitef", HE_FINITE, 0, 1, IR_HELPER_I32},
    {"finite", HE_FINITE, HE_D, 1, IR_HELPER_I32},
    {"__finite", HE_FINITE, HE_D, 1, IR_HELPER_I32},
    {"__aeabi_f2iz", HE_F2I, 0, 1, IR_HELPER_I32},
    {"__aeabi_f2uiz", HE_F2U, 0, 1, IR_HELPER_I32},
    {"__aeabi_d2iz", HE_F2I, HE_D, 1, IR_HELPER_I32},
    {"__aeabi_d2uiz", HE_F2U, HE_D, 1, IR_HELPER_I32},
    {"__aeabi_f2d", HE_WIDEN, 0, 1, IR_HELPER_F64},
    {"__aeabi_d2f", HE_NARROW, HE_D, 1, IR_HELPER_F32},
    {"__aeabi_i2f", HE_I2F, 0, 1, IR_HELPER_F32},
    {"__aeabi_ui2f", HE_U2F, 0, 1, IR_HELPER_F32},
    {"__aeabi_i2d", HE_I2F, HE_D, 1, IR_HELPER_F64},
    {"__aeabi_ui2d", HE_U2F, HE_D, 1, IR_HELPER_F64},
};

const struct HelperOp *ir_opt_helper_op(const char *name)
{
  for (unsigned i = 0; name && i < sizeof(helper_ops) / sizeof(helper_ops[0]); i++)
    if (!strcmp(name, helper_ops[i].name))
      return &helper_ops[i];
  return NULL;
}

int ir_opt_helper_op_nargs(const struct HelperOp *op)
{
  return op->nargs;
}

int ir_opt_helper_op_result(const struct HelperOp *op)
{
  return op->result;
}

#define HE_ARITH(a, b)                                                                                                 \
  (op->kind == HE_FADD ? (a) + (b) : op->kind == HE_FSUB ? (a) - (b) : op->kind == HE_FMUL ? (a) * (b) : (a) / (b))

int ir_opt_helper_op_eval(const struct HelperOp *op, int64_t a0, int64_t a1, int64_t *out)
{
  const int dbl = op->flags & HE_D;
  const uint64_t u0 = (uint64_t)a0, u1 = (uint64_t)a1;

  switch (op->kind)
  {
  case HE_CMP3: *out = (a0 > a1) - (a0 < a1); return 1;
  case HE_CMP3_U: *out = (u0 > u1) - (u0 < u1); return 1;
  case HE_DIV:
  case HE_MOD:
    /* INT64_MIN / -1 is undefined and would trap here. */
    if (!a1 || (a0 == INT64_MIN && a1 == -1))
      return 0;
    *out = op->kind == HE_DIV ? a0 / a1 : a0 % a1;
    return 1;
  case HE_DIV_U:
  case HE_MOD_U:
    if (!u1)
      return 0;
    *out = (int64_t)(op->kind == HE_DIV_U ? u0 / u1 : u0 % u1);
    return 1;
  case HE_MUL: *out = (int64_t)(u0 * u1); return 1;
  case HE_SHL:
  case HE_SHR:
  case HE_SAR:
    if (u1 > 63)
      return 0;
    *out = op->kind == HE_SHL ? (int64_t)(u0 << u1) : op->kind == HE_SHR ? (int64_t)(u0 >> u1) : a0 >> u1;
    return 1;
  case HE_BSWAP32: *out = (int32_t)__builtin_bswap32((uint32_t)u0); return 1;
  case HE_BSWAP64: *out = (int64_t)__builtin_bswap64(u0); return 1;

  case HE_FADD:
  case HE_FSUB:
  case HE_FMUL:
  case HE_FDIV:
    if (op->kind == HE_FDIV && (dbl ? u1 : (uint32_t)u1) == 0)
      return 0;
    if (dbl)
      *out = ir_d_to_bits(HE_ARITH(ir_bits_to_d(a0), ir_bits_to_d(a1)));
    else
      *out = ir_f_to_bits(HE_ARITH(ir_bits_to_f(a0), ir_bits_to_f(a1)));
    return 1;
  case HE_COPYSIGN:
    if (dbl)
      *out = ir_d_to_bits(copysign(ir_bits_to_d(a0), ir_bits_to_d(a1)));
    else
      *out = ir_f_to_bits(copysignf(ir_bits_to_f(a0), ir_bits_to_f(a1)));
    return 1;
  case HE_FCMP3: {
    /* Unordered has no three-way result: the call stays. */
    int is_nan;
    *out = ir_softfp_cmp3(dbl, a0, a1, &is_nan);
    return !is_nan;
  }
  case HE_I2F: *out = dbl ? ir_d_to_bits((double)(int32_t)a0) : ir_f_to_bits((float)(int32_t)a0); return 1;
  case HE_U2F: *out = dbl ? ir_d_to_bits((double)(uint32_t)a0) : ir_f_to_bits((float)(uint32_t)a0); return 1;
  default: break;
  }

  const double v = dbl ? ir_bits_to_d(a0) : (double)ir_bits_to_f(a0);
  switch (op->kind)
  {
  case HE_ISINF:
    /* lib/builtin.c answers 1 for either sign, glibc -1 for -inf. */
    if (PTR_SIZE == 8 && isinf(v) && signbit(v))
      return 0;
    *out = isinf(v) ? 1 : 0;
    return 1;
  case HE_ISNAN: *out = isnan(v) ? 1 : 0; return 1;
  case HE_FINITE: *out = isfinite(v) ? 1 : 0; return 1;
  /* Out of range is undefined in C and saturates in the helper: the call stays. */
  case HE_F2I:
    if (!(v > -2147483649.0 && v < 2147483648.0))
      return 0;
    *out = (int32_t)v;
    return 1;
  case HE_F2U:
    if (!(v > -1.0 && v < 4294967296.0))
      return 0;
    *out = (int64_t)(uint32_t)v;
    return 1;
  case HE_WIDEN:
  case HE_NARROW:
    /* Float narrowing matches these calls: they stay until it has run. */
    if (!tcc_state->ir_post_float_narrow)
      return 0;
    *out = op->kind == HE_WIDEN ? ir_d_to_bits(v) : ir_f_to_bits((float)v);
    return 1;
  default: return 0;
  }
}

#undef HE_ARITH

IROperand ir_opt_helper_op_imm(struct TCCIRState *ir, const struct HelperOp *op, int64_t value)
{
  if (op->result == IR_HELPER_F64)
    return irop_make_f64(-1, tcc_ir_pool_add_f64(ir, (uint64_t)value));
  if (op->result == IR_HELPER_I64)
  {
    if (value == (int32_t)value)
      return irop_make_imm32(-1, (int32_t)value, IROP_BTYPE_INT64);
    return irop_make_i64(-1, tcc_ir_pool_add_i64(ir, value), IROP_BTYPE_INT64);
  }
  return irop_make_imm32(-1, (int32_t)value, IROP_BTYPE_INT32);
}
