/*
 *  TCC IR - Signed division by a power of two, without SDIV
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
#include "opt_engine.h"
#include "opt_utils.h"
#include "opt_loop_utils.h"

/* `x / 2` and friends compiled to `movs rN,#2` + `sdiv` -- an instruction to
 * park a constant the divide cannot encode, then a divide that costs 2-12
 * cycles on a Cortex-M33 depending on the operand magnitudes.  The unsigned
 * form has been a plain shift for a long time (ssa:strength sr_udiv); the
 * signed form could not follow, because C truncates toward zero while an
 * arithmetic right shift floors: -7 / 2 is -3, but -7 >> 1 is -4.
 *
 * Biasing the dividend by 2^n - 1 when, and only when, it is negative fixes
 * exactly that off-by-one:
 *
 *     x / 2^n  ==  (x + ((x >> 31) >>u (32 - n))) >> n
 *
 * with an arithmetic outer shift.  `x >> 31` is all-ones for a negative x and
 * zero otherwise, so the logical shift yields 2^n - 1 or 0.  It is exact at
 * INT_MIN too, where nothing overflows: INT_MIN + (2^n - 1) stays negative.
 *
 * n == 1 needs one instruction fewer, since `(x >> 31) >>u 31` is just
 * `x >>u 31`.  The remaining `>>u` folds into the ADD as a barrel shift
 * post-RA, so the emitted code is
 *
 *     add.w t, x, x, lsr #31        asr  t, x, #31
 *     asr   d, t, #1          and   add.w t, x, t, lsr #(32-n)
 *                                   asr  d, t, #n
 *
 * -- two or three single-cycle ALU ops in place of `movs` + `sdiv`.  This is
 * the sequence gcc emits for the same source.
 *
 * Running here, in the flat pipeline, rather than in codegen is what buys the
 * barrel-shift fold and lets the later value passes const-fold or CSE the
 * pieces; a constant dividend is left alone for fold_const_eval, which turns
 * the whole divide into one immediate.
 */

/* insert_instr_at, not a hand-rolled splice: it is what stamps a FRESH
 * orig_index on the new instruction.  orig_index keys the side tables
 * (barrel_shifts, shift64_dead_half, zero_half64), all sized max_orig_index+1,
 * so a synthesized instruction left at index 0 silently inherits instruction
 * 0's annotations -- here that fused a neighbour's shift into the bias ADD and
 * dropped both `asr`s, turning x/4 into a mov. */

/* The same bias gives the remainder (C's sign follows the dividend):
 *
 *     x % 2^n  ==  x - ((x + bias) & -2^n)
 *
 * and a negative power of two divides the same way, negated: x / -2^n is
 * -(x / 2^n), x % -2^n is x % 2^n.  64-bit values take the same sequence
 * with 63 for 31 -- on x86_64 an idiv less, on ARM a __aeabi_ldivmod call
 * less (the pair shifts and adds are inline). */

int tcc_ir_opt_sdiv_pow2(TCCIRState *ir)
{
  int changes = 0;

  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const int mod = q->op == TCCIR_OP_IMOD;
    if (q->op != TCCIR_OP_DIV && !mod)
      continue;

    IROperand dest = tcc_ir_op_get_dest(ir, q);
    IROperand src1 = tcc_ir_op_get_src1(ir, q);
    IROperand src2 = tcc_ir_op_get_src2(ir, q);

    /* 32 or 64 bits, all three alike */
    const int w64 = irop_is_64bit(dest);
    if (irop_is_64bit(src1) != w64)
      continue;
    const int bits = w64 ? 64 : 32;
    /* An unsigned dividend reaching a signed DIV would make `x >> 31` a
     * sign test on a value that has no sign; leave it to the divide. */
    if (src1.is_unsigned || dest.is_unsigned)
      continue;
    /* The dividend is read three times, so it must be a plain register value:
     * a deref would turn one load into three, and a stack lvalue names memory
     * an intervening pass may still rewrite. */
    if (!irop_has_vreg(src1) || src1.is_lval || irop_is_local(src1) || irop_is_llocal(src1))
      continue;
    if (tcc_ir_barrel_shift_at(ir, q))
      continue;
    if (!irop_is_immediate(src2) || src2.is_lval)
      continue;

    /* +-2^n.  The immediate is signed: the type's minimum (-2^31 / -2^63)
     * has no positive counterpart and stays a divide. */
    int64_t divisor = irop_get_imm64_ex(ir, src2);
    if (!w64)
      divisor = (int32_t)divisor;
    const int neg = divisor < 0;
    if (neg && divisor == (w64 ? INT64_MIN : INT32_MIN))
      continue;
    const int64_t mag = neg ? -divisor : divisor;
    if (mag < 2)
      continue;
    int n = is_power_of_2(mag);
    if (n < 1 || n > bits - 2)
      continue;

    int btype = irop_get_btype(dest);
    IROperand x = src1;
    x.is_lval = 0;

    const int need_sign = n > 1, need_tail = mod || neg;
    int32_t t_bias = tcc_ir_vreg_alloc_temp(ir);
    int32_t t_sum = tcc_ir_vreg_alloc_temp(ir);
    int32_t t_sign = need_sign ? tcc_ir_vreg_alloc_temp(ir) : 0;
    int32_t t_res = need_tail ? tcc_ir_vreg_alloc_temp(ir) : 0;
    if (t_bias < 0 || t_sum < 0 || t_sign < 0 || t_res < 0)
      continue;
    if (w64)
    {
      tcc_ir_set_llong_type(ir, t_bias);
      tcc_ir_set_llong_type(ir, t_sum);
      if (need_sign)
        tcc_ir_set_llong_type(ir, t_sign);
      if (need_tail)
        tcc_ir_set_llong_type(ir, t_res);
    }
    IROperand bias = irop_make_vreg(t_bias, btype);
    IROperand sum = irop_make_vreg(t_sum, btype);
    /* the quotient / masked sum, before the final negate / subtract */
    IROperand res = need_tail ? irop_make_vreg(t_res, btype) : dest;

    /* The DIVIDE's own slot becomes the FIRST instruction of the sequence and
     * the rest are appended after it -- never inserted before it.  Inserting
     * ahead of the divide would keep every branch that targeted it pointing at
     * the same instruction, which is now the LAST of the sequence: control
     * would jump straight past the bias computation and read an undefined
     * temporary.  981001-1's `else` arm starts with `n / 2 + 1` and is exactly
     * that shape.  Rewriting in place keeps the branch landing on the block's
     * real first instruction, and the appended ops shift only what follows. */
    int at = i;
    if (n == 1)
    {
      /* bias = x >>u (bits - 1) */
      tcc_ir_set_src2(ir, at, irop_make_imm32(0, bits - 1, btype));
      tcc_ir_set_src1(ir, at, x);
      tcc_ir_set_dest(ir, at, bias);
      ir->compact_instructions[at].op = TCCIR_OP_SHR;
    }
    else
    {
      /* sign = x >> (bits - 1) (arithmetic), then bias = sign >>u (bits - n) */
      IROperand sign = irop_make_vreg(t_sign, btype);
      tcc_ir_set_src2(ir, at, irop_make_imm32(0, bits - 1, btype));
      tcc_ir_set_src1(ir, at, x);
      tcc_ir_set_dest(ir, at, sign);
      ir->compact_instructions[at].op = TCCIR_OP_SAR;
      if (insert_instr_at(ir, ++at, TCCIR_OP_SHR, bias, sign, irop_make_imm32(0, bits - n, btype)) < 0)
        continue;
    }

    if (insert_instr_at(ir, ++at, TCCIR_OP_ADD, sum, x, bias) < 0)
      continue;
    if (mod)
    {
      /* x - ((x + bias) & -2^n) */
      /* (a 64-bit mask from the pool: how a backend widens a 32-bit
       * immediate in a 64-bit AND is not this pass's business) */
      const int64_t m = -((int64_t)1 << n);
      const IROperand mask = w64 ? irop_make_i64(-1, tcc_ir_pool_add_i64(ir, m), btype)
                                 : irop_make_imm32(0, (int32_t)m, btype);
      if (insert_instr_at(ir, ++at, TCCIR_OP_AND, res, sum, mask) < 0)
        continue;
      if (insert_instr_at(ir, ++at, TCCIR_OP_SUB, dest, x, res) < 0)
        continue;
    }
    else
    {
      if (insert_instr_at(ir, ++at, TCCIR_OP_SAR, res, sum, irop_make_imm32(0, n, btype)) < 0)
        continue;
      if (neg && insert_instr_at(ir, ++at, TCCIR_OP_SUB, dest, irop_make_imm32(0, 0, btype), res) < 0)
        continue;
    }

    i = at;
    changes++;
  }

  LOG_IR_GEN("=== SDIV POW2: %d divides lowered ===", changes);
  return changes;
}
