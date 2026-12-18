/*
 *  TCC SSA opt - strength reduction (MUL/UDIV/UMOD by powers of two)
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
#include "ssa_opt.h"
#include "opt_dsl.h"
#include "opt/ssa/strength.h"
#include "opt/ssa/ssa_opt_helpers.h"
#include "opt_inst_combine.h"

/* Single-instruction strength reductions, expressed via source/opt/framework:
 *   MUL  x, 2^n  -> SHL x, n
 *   UDIV x, 2^n  -> SHR x, n
 *   UMOD x, 2^n  -> AND x, 2^n - 1
 * Multi-instruction patterns (2^n+-1) stay in the pre-SSA pass.
 * is_imm32 / is_power_of_2_shift come from ssa_opt_helpers.h. */

/* The IMM32 of a 64-bit operation is sign-extended: 0x80000000 there is
 * -2^31, not a power of two (LP64 `x * (-0x7fffffffL - 1)` became x << 31,
 * gcc divconst-2).  ARM's 64-bit operations are never single ops here. */
static int sr_imm_ok(IROperand imm, IROperand other)
{
  const int wide = irop_get_btype(imm) == IROP_BTYPE_INT64 || irop_get_btype(other) == IROP_BTYPE_INT64;
  return !(wide && (int32_t)imm.u.imm32 < 0);
}

static int mul_pick_imm(IROperand src1, IROperand src2,
                        IROperand *val, IROperand *imm)
{
  if (is_imm32(src2)) { *imm = src2; *val = src1; return 1; }
  if (is_imm32(src1)) { *imm = src1; *val = src2; return 1; }
  return 0;
}

OPT_GEN_SSA(sr_mul, TCCIR_OP_MUL) {
  int shift = 0;
  IROperand val_op = IROP_NONE, imm_op = IROP_NONE;
  MATCH();
  BIND(src1);
  BIND(src2);
  GUARD(
    when(mul_pick_imm(src1, src2, &val_op, &imm_op));
    and(sr_imm_ok(imm_op, val_op));
    and(is_power_of_2_shift((uint32_t)imm_op.u.imm32, &shift)));
  REWRITE(set_op(TCCIR_OP_SHL), set_src1_ref(val_op), set_src2_imm(shift, IROP_BTYPE_INT32));
}

OPT_GEN_SSA(sr_udiv, TCCIR_OP_UDIV) {
  int shift = 0;
  MATCH();
  BIND(src2);
  GUARD(
    when(is_imm32(src2));
    and(sr_imm_ok(src2, src2));
    and(is_power_of_2_shift((uint32_t)src2.u.imm32, &shift)));
  REWRITE(set_op(TCCIR_OP_SHR), set_src2_imm(shift, IROP_BTYPE_INT32));
}

OPT_GEN_SSA(sr_umod, TCCIR_OP_UMOD) {
  int shift = 0;
  MATCH();
  BIND(src2);
  GUARD(
    when(is_imm32(src2));
    and(sr_imm_ok(src2, src2));
    and(is_power_of_2_shift((uint32_t)src2.u.imm32, &shift)));
  REWRITE(set_op(TCCIR_OP_AND), set_src2_imm((uint32_t)src2.u.imm32 - 1u, IROP_BTYPE_INT32));
}

int ssa_opt_strength(IRSSAOptCtx *ctx)
{
  OPT_SSA_SWITCH_WALK(ctx, i, op,
    case TCCIR_OP_MUL:  _comb_changes += opt_dsl_dispatch_sr_mul(ctx, i); break;
    case TCCIR_OP_UDIV: _comb_changes += opt_dsl_dispatch_sr_udiv(ctx, i); break;
    case TCCIR_OP_UMOD: _comb_changes += opt_dsl_dispatch_sr_umod(ctx, i); break;
  );
}
