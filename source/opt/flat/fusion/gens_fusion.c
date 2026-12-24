/*
 *  TCC IR - Fusion generator table (pre-SSA engine)
 *
 *  Copyright (c) 2025 Mateusz Stadnik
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
#include "opt_du.h"
#include "opt_xform.h"
#include "opt_range.h"
#include "opt_gens_fusion.h"

/* The ROR replacing `(v << a) | (v >> b)` reads v once, at the OR.  A TEMP
 * is that value wherever it is read; a VAR or PARAM is only when nothing
 * writes it from the first shift to the OR, and an lvalue read of one is its
 * own slot (not a deref) whose address must not escape. */
static int rot_source_stable(TCCIRState *ir, IROperand v, int from, int to)
{
  int32_t vr = irop_get_vreg(v);
  int kind = TCCIR_DECODE_VREG_TYPE(vr);
  if (kind != TCCIR_VREG_TYPE_VAR && kind != TCCIR_VREG_TYPE_PARAM)
    return !v.is_lval;
  IRLiveInterval *li = tcc_ir_get_live_interval(ir, vr);
  if (v.is_lval) {
    if (!irop_is_local(v) || irop_is_llocal(v))
      return 0;
    if (!li || li->addrtaken || li->is_volatile)
      return 0;
  } else if (li && (li->addrtaken || li->is_volatile)) {
    return 0;
  }
  for (int k = from; k < to; k++) {
    IRQuadCompact *kq = &ir->compact_instructions[k];
    if (kq->op != TCCIR_OP_NOP && irop_config[kq->op].has_dest && tcc_ir_op_dest_vreg(ir, kq) == vr)
      return 0;
  }
  return 1;
}

static int ir_gen_rotate_fusion(IROptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  const IROptDU *du = &ctx->du;
  IRQuadCompact *q = &ir->compact_instructions[i];


  if (!tcc_ir_op_src1_has_vreg(ir, q) || !tcc_ir_op_src2_has_vreg(ir, q))
    return 0;
  if (!irop_is_vreg_value(tcc_ir_op_get_src1(ir, q)) ||
      !irop_is_vreg_value(tcc_ir_op_get_src2(ir, q)))
    return 0;

  int32_t vr1 = tcc_ir_op_src1_vreg(ir, q);
  int32_t vr2 = tcc_ir_op_src2_vreg(ir, q);

  int idx1 = ir_opt_du_def(du, vr1, i);
  int idx2 = ir_opt_du_def(du, vr2, i);
  if (idx1 < 0 || idx2 < 0)
    return 0;

  IRQuadCompact *q1 = &ir->compact_instructions[idx1];
  IRQuadCompact *q2 = &ir->compact_instructions[idx2];

  IRQuadCompact *shl_q, *shr_q;
  int shl_idx, shr_idx;
  int32_t shl_vr, shr_vr;

  if (q1->op == TCCIR_OP_SHL && q2->op == TCCIR_OP_SHR) {
    shl_q = q1; shr_q = q2;
    shl_idx = idx1; shr_idx = idx2;
    shl_vr = vr1; shr_vr = vr2;
  } else if (q1->op == TCCIR_OP_SHR && q2->op == TCCIR_OP_SHL) {
    shr_q = q1; shl_q = q2;
    shr_idx = idx1; shl_idx = idx2;
    shr_vr = vr1; shl_vr = vr2;
  } else {
    return 0;
  }

  if (ir_opt_du_uses(du, shl_vr) != 1 || ir_opt_du_uses(du, shr_vr) != 1)
    return 0;

  IROperand shr_src1 = tcc_ir_op_get_src1(ir, shr_q);
  IROperand shr_src2 = tcc_ir_op_get_src2(ir, shr_q);

  if (!tcc_ir_op_src2_is_imm(ir, shl_q) || !irop_is_immediate(shr_src2))
    return 0;

  int64_t shl_amt = tcc_ir_op_src2_imm(ir, shl_q);
  int64_t shr_amt = irop_get_imm64_ex(ir, shr_src2);

  if (shl_amt <= 0 || shl_amt >= 32 || shr_amt <= 0 || shr_amt >= 32)
    return 0;
  if (shl_amt + shr_amt != 32)
    return 0;

  if (!tcc_ir_op_src1_has_vreg(ir, shl_q) || !irop_has_vreg(shr_src1))
    return 0;
  if (tcc_ir_op_src1_vreg(ir, shl_q) != irop_get_vreg(shr_src1))
    return 0;
  /* a + b == 32 is a rotate only for 32-bit values, and only if both shifts
   * read the same value (not one a deref of it). */
  IROperand shl_src1 = tcc_ir_op_get_src1(ir, shl_q);
  if (shl_src1.is_lval != shr_src1.is_lval || irop_is_local(shl_src1) != irop_is_local(shr_src1) ||
      irop_is_llocal(shl_src1) != irop_is_llocal(shr_src1))
    return 0;
  int min_idx = shl_idx < shr_idx ? shl_idx : shr_idx;
  if (!rot_source_stable(ir, shl_src1, min_idx, i))
    return 0;
  {
    IROperand or_d = tcc_ir_op_get_dest(ir, q);
    IROperand shl_d = tcc_ir_op_get_dest(ir, shl_q);
    IROperand shr_d = tcc_ir_op_get_dest(ir, shr_q);
    if (irop_is_64bit(or_d) || irop_is_64bit(shl_d) || irop_is_64bit(shr_d) || irop_is_64bit(shl_src1) ||
        irop_is_64bit(shr_src1))
      return 0;
  }

  if (!ir_xform_same_block(ir, min_idx, i) ||
      !ir_range_safe(ir, min_idx, i, IR_HZ_JOIN | IR_HZ_JOIN_END))
    return 0;

  IROperand or_dest = tcc_ir_op_get_dest(ir, q);
  IROperand ror_imm = irop_make_imm32(0, (int32_t)shr_amt, shr_src2.btype);

  q->op = TCCIR_OP_ROR;
  tcc_ir_set_dest(ir, i, or_dest);
  tcc_ir_set_src1(ir, i, shr_src1);
  tcc_ir_set_src2(ir, i, ror_imm);

  shl_q->op = TCCIR_OP_NOP;
  shr_q->op = TCCIR_OP_NOP;

  LOG_IR_GEN("OPTIMIZE: Rotate fusion SHL(%lld)+SHR(%lld)+OR → ROR(%lld) at i=%d",
             (long long)shl_amt, (long long)shr_amt, (long long)shr_amt, i);
  return 1;
}

static int ir_gen_is_mla_mul_op(TccIrOp op)
{
  return op == TCCIR_OP_MUL || op == TCCIR_OP_UMULL || op == TCCIR_OP_SMULL;
}

static int ir_gen_is_long_mla_mul_op(TccIrOp op)
{
  return op == TCCIR_OP_UMULL || op == TCCIR_OP_SMULL;
}

static int ir_gen_operand_aliases_accum_low(IROptCtx *ctx, IROperand op, IROperand accum_op, int use_idx, int depth)
{
  TCCIRState *ir = ctx->ir;
  const IROptDU *du = &ctx->du;

  if (depth > 6)
    return 0;
  if (irop_get_vreg(op) == irop_get_vreg(accum_op))
    return 1;
  if (!irop_has_vreg(op))
    return 0;

  int def_idx = ir_opt_du_def(du, irop_get_vreg(op), use_idx);
  if (def_idx < 0)
    return 0;

  IRQuadCompact *dq = &ir->compact_instructions[def_idx];
  if (dq->op != TCCIR_OP_ASSIGN && dq->op != TCCIR_OP_LOAD)
    return 0;

  return ir_gen_operand_aliases_accum_low(ctx, tcc_ir_op_get_src1(ir, dq), accum_op, def_idx, depth + 1);
}

static int ir_gen_operand_derived_from_memory(IROptCtx *ctx, IROperand op, int use_idx, int depth)
{
  TCCIRState *ir = ctx->ir;
  const IROptDU *du = &ctx->du;

  if (depth > 8)
    return 1;
  if (ir_xform_operand_reads_memory(op))
    return 1;
  if (!irop_has_vreg(op))
    return 0;

  int def_idx = ir_opt_du_def(du, irop_get_vreg(op), use_idx);
  if (def_idx < 0)
    return 0;

  IRQuadCompact *dq = &ir->compact_instructions[def_idx];
  if (dq->op == TCCIR_OP_LOAD || dq->op == TCCIR_OP_LOAD_INDEXED ||
      dq->op == TCCIR_OP_LOAD_POSTINC)
    return 1;

  if (irop_config[dq->op].has_src1 &&
      ir_gen_operand_derived_from_memory(ctx, tcc_ir_op_get_src1(ir, dq), def_idx, depth + 1))
    return 1;
  if (irop_config[dq->op].has_src2 &&
      ir_gen_operand_derived_from_memory(ctx, tcc_ir_op_get_src2(ir, dq), def_idx, depth + 1))
    return 1;
  if (dq->op == TCCIR_OP_MLA &&
      ir_gen_operand_derived_from_memory(ctx, tcc_ir_op_get_accum(ir, dq), def_idx, depth + 1))
    return 1;

  return 0;
}

/* The MLA moves the sum up to the MUL at FROM.  Between there and LAST (the
 * ADD, or the store back of a long one) every run must fall through once: no
 * join, no asm or call that may leave; nothing may name the result's vreg DEST,
 * which is now written early, nor redefine the accumulator ACCUM. */
static int mla_gap_clear(TCCIRState *ir, int from, int add, int last, int32_t dest, int32_t accum)
{
  for (int k = from + 1; k <= last; k++)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->is_jump_target)
      return 0;
    if (k == add || k == last || q->op == TCCIR_OP_NOP)
      continue;
    if (q->op == TCCIR_OP_INLINE_ASM || q->op == TCCIR_OP_ASM_INPUT || q->op == TCCIR_OP_ASM_OUTPUT ||
        q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID)
      return 0;
    if (irop_config[q->op].has_dest && accum >= 0 && tcc_ir_op_dest_vreg(ir, q) == accum)
      return 0;
    if (dest >= 0 && ((irop_config[q->op].has_dest && tcc_ir_op_dest_vreg(ir, q) == dest) ||
                      (irop_config[q->op].has_src1 && tcc_ir_op_src1_vreg(ir, q) == dest) ||
                      (irop_config[q->op].has_src2 && tcc_ir_op_src2_vreg(ir, q) == dest) ||
                      (q->op == TCCIR_OP_MLA && tcc_ir_op_accum_vreg(ir, q) == dest)))
      return 0;
  }
  return 1;
}

static int ir_gen_mla_fusion(IROptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  const IROptDU *du = &ctx->du;

  if (!TCC_OPT(tcc_state, opt_mla_fusion))
    return 0;

  IRQuadCompact *q = &ir->compact_instructions[i];

  IROperand add_src1 = tcc_ir_op_get_src1(ir, q);
  IROperand add_src2 = tcc_ir_op_get_src2(ir, q);
  IROperand add_dest = tcc_ir_op_get_dest(ir, q);

  int32_t mul_result_vr = -1;
  IROperand accum_op;
  int mul_idx = -1;
  IRQuadCompact *mul_q = NULL;

  if (irop_has_vreg(add_src2)) {
    int32_t vr = irop_get_vreg(add_src2);
    int idx = ir_opt_du_def(du, vr, i);
    if (idx >= 0 && ir_gen_is_mla_mul_op(ir->compact_instructions[idx].op)) {
      mul_result_vr = vr;
      accum_op = add_src1;
      mul_idx = idx;
      mul_q = &ir->compact_instructions[mul_idx];
    }
  }
  if (!mul_q && irop_has_vreg(add_src1)) {
    int32_t vr = irop_get_vreg(add_src1);
    int idx = ir_opt_du_def(du, vr, i);
    if (idx >= 0 && ir_gen_is_mla_mul_op(ir->compact_instructions[idx].op)) {
      mul_result_vr = vr;
      accum_op = add_src2;
      mul_idx = idx;
      mul_q = &ir->compact_instructions[mul_idx];
    }
  }

  /* ir_opt_du_def() gives only the last def: a vreg with a second definition
   * (the other arm of an if/else, say) must not be fused, or that arm's value
   * is lost at the join. */
  if (!mul_q || !ir_opt_du_is_single_def(du, mul_result_vr))
    return 0;

  if (irop_get_tag(accum_op) == IROP_TAG_SYMREF || irop_get_tag(add_dest) == IROP_TAG_SYMREF ||
      irop_get_tag(add_src1) == IROP_TAG_SYMREF || irop_get_tag(add_src2) == IROP_TAG_SYMREF)
    return 0;
  if (irop_get_tag(accum_op) == IROP_TAG_STACKOFF && !accum_op.is_lval)
    return 0;

  TccIrOp old_mul_op = mul_q->op;
  IROperand ms1 = tcc_ir_op_get_src1(ir, mul_q);
  IROperand ms2 = tcc_ir_op_get_src2(ir, mul_q);
  const int long_mla = ir_gen_is_long_mla_mul_op(old_mul_op);

  int dup_mul = 0;
  if (!long_mla && !ms1.is_lval && !ms2.is_lval && !irop_is_immediate(ms1) && !irop_is_immediate(ms2)) {
    int32_t ms1_vr = irop_get_vreg(ms1);
    int32_t ms2_vr = irop_get_vreg(ms2);
    if (ms1_vr >= 0 && ms2_vr >= 0) {
      int n = ir->next_instruction_index;
      for (int k = 0; k < n && !dup_mul; k++) {
        if (k == mul_idx)
          continue;
        IRQuadCompact *kq = &ir->compact_instructions[k];
        if (kq->op != TCCIR_OP_MUL)
          continue;
        IROperand ks2 = tcc_ir_op_get_src2(ir, kq);
        if (((tcc_ir_op_src1_vreg(ir, kq) == ms1_vr && irop_get_vreg(ks2) == ms2_vr) ||
             (tcc_ir_op_src1_vreg(ir, kq) == ms2_vr && irop_get_vreg(ks2) == ms1_vr)) &&
            !tcc_ir_op_src1_is_lval(ir, kq) && !ks2.is_lval)
          dup_mul = 1;
      }
    }
  }

  if ((ms1.is_lval && !irop_is_local(ms1) && !irop_is_llocal(ms1)) || (ms2.is_lval && !irop_is_local(ms2) && !irop_is_llocal(ms2)) ||
      (!long_mla && (irop_is_immediate(ms1) || irop_is_immediate(ms2))) || dup_mul ||
      ir_opt_du_uses(du, mul_result_vr) != 1)
    return 0;

  if (!ir_xform_same_block(ir, mul_idx, i))
    return 0;

  /* Memory-derived inputs create stale-value paths after copy/const prop once
   * the three-source expression is hidden behind one MLA; leave those as
   * separate MUL+ADD. */
  if (ir_gen_operand_derived_from_memory(ctx, ms1, mul_idx, 0) ||
      ir_gen_operand_derived_from_memory(ctx, ms2, mul_idx, 0) ||
      ir_gen_operand_derived_from_memory(ctx, accum_op, i, 0))
    return 0;

  int32_t accum_vr = irop_get_vreg(accum_op);
  if (accum_vr >= 0) {
    int adef = ir_opt_du_def(du, accum_vr, i);
    if (adef >= 0 && adef >= mul_idx)
      return 0;
  }

  /* A lvalue operand of the ADD is a load through the product, not the
   * product; an address-taken accumulator changes through memory too. */
  IROperand mul_use = irop_get_vreg(add_src1) == mul_result_vr ? add_src1 : add_src2;
  if (mul_use.is_lval || irop_is_llocal(mul_use))
    return 0;
  if (accum_vr >= 0 && tcc_ir_vreg_flag_addrtaken_get(ir, accum_vr) &&
      !ir_xform_range_preserves_memory(ir, mul_idx, i))
    return 0;

  /* The MLA lands at the MUL's position, hoisting the accumulator read up to
   * it: a memory-read accumulator must not skip stores between the MUL and the
   * ADD. */
  if (ir_xform_operand_reads_memory(accum_op) &&
      (q->is_jump_target || !ir_xform_range_preserves_memory(ir, mul_idx, i)))
    return 0;

  IROperand final_dest = add_dest;
  int store_idx = -1;
  if (long_mla && irop_has_vreg(add_dest) && ir_opt_du_uses(du, irop_get_vreg(add_dest)) == 1) {
    int next = i + 1;
    while (next < ir->next_instruction_index && ir->compact_instructions[next].op == TCCIR_OP_NOP)
      next++;
    if (next < ir->next_instruction_index && ir->compact_instructions[next].op == TCCIR_OP_STORE &&
        !ir->compact_instructions[next].is_jump_target && ir_xform_same_block(ir, i, next)) {
      IRQuadCompact *sq = &ir->compact_instructions[next];
      IROperand st_dest = tcc_ir_op_get_dest(ir, sq);
      if (tcc_ir_op_src1_vreg(ir, sq) == irop_get_vreg(add_dest) && accum_vr >= 0 && irop_get_vreg(st_dest) == accum_vr) {
        final_dest = st_dest;
        store_idx = next;
      }
    }
  }
  /* 64-bit MLA lowers only to SMLAL/UMLAL, which accumulate in place: the dest
   * pair must equal the accumulator pair, reached only when the result stores
   * straight back to the accumulator's slot (store_idx >= 0).  Otherwise
   * final_dest is a fresh temp that cannot be lowered; leave as SMULL/UMULL +
   * 64-bit ADD. */
  if (long_mla && store_idx < 0)
    return 0;
  if (!mla_gap_clear(ir, mul_idx, i, store_idx >= 0 ? store_idx : i, irop_get_vreg(final_dest), accum_vr))
    return 0;

  if (long_mla)
    final_dest.is_unsigned = (old_mul_op == TCCIR_OP_UMULL);

  if (long_mla) {
    if (ir_gen_operand_aliases_accum_low(ctx, ms1, accum_op, mul_idx, 0))
      tcc_ir_set_src1(ir, mul_idx, accum_op);
    if (ir_gen_operand_aliases_accum_low(ctx, ms2, accum_op, mul_idx, 0))
      tcc_ir_set_src2(ir, mul_idx, accum_op);
  }

  mul_q->op = TCCIR_OP_MLA;

  /* MLA needs four operands but the MUL allocated three; growing in place would
   * overwrite neighbouring operand blocks, so move to a fresh 4-slot region. */
  {
    int new_base = ir->iroperand_pool_count;
    tcc_ir_pool_ensure(ir, 4);
    tcc_ir_pool_add(ir, final_dest);
    tcc_ir_pool_add(ir, tcc_ir_op_get_src1(ir, mul_q));
    tcc_ir_pool_add(ir, tcc_ir_op_get_src2(ir, mul_q));
    tcc_ir_pool_add(ir, accum_op);
    mul_q->operand_base = new_base;
  }

  q->op = TCCIR_OP_NOP;
  if (store_idx >= 0)
    ir->compact_instructions[store_idx].op = TCCIR_OP_NOP;
  return 1;
}

static int ir_gen_indexed_memory_fusion(IROptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  const IROptDU *du = &ctx->du;

  if (!TCC_OPT(tcc_state, opt_indexed_memory))
    return 0;

  IRQuadCompact *q = &ir->compact_instructions[i];

  int is_store = (q->op == TCCIR_OP_STORE);
  IROperand addr_op = tcc_ir_op_get_dest_or_src1(ir, q, !is_store);

  if (!irop_has_vreg(addr_op))
    return 0;

  /* A _Complex access is two halves; the indexed forms carry one register. */
  if (addr_op.is_complex)
    return 0;

  int32_t addr_vr = irop_get_vreg(addr_op);
  if (!is_store && TCCIR_DECODE_VREG_TYPE(addr_vr) == TCCIR_VREG_TYPE_VAR)
    return 0;
  /* a write to the vreg's own slot, not through it (see disp.c) */
  if (irop_is_local(addr_op) || irop_is_llocal(addr_op))
    return 0;
  if (!ir_opt_du_is_single_def(du, addr_vr))
    return 0;

  int add_idx = ir_opt_du_def(du, addr_vr, i);
  if (add_idx < 0)
    return 0;

  IRQuadCompact *add_q = &ir->compact_instructions[add_idx];
  if (add_q->op != TCCIR_OP_ADD)
    return 0;

  if (ir_opt_du_uses(du, addr_vr) != 1)
    return 0;

  IROperand add_src1 = tcc_ir_op_get_src1(ir, add_q);
  IROperand add_src2 = tcc_ir_op_get_src2(ir, add_q);
  int32_t offset_vr = -1;
  IROperand base_op = IROP_NONE;
  IROperand index_op = IROP_NONE;
  int shl_idx = -1;
  IRQuadCompact *shl_q = NULL;
  int shift_amount = 0;

  if (irop_has_vreg(add_src1)) {
    int32_t vr1 = irop_get_vreg(add_src1);
    int idx1 = ir_opt_du_def(du, vr1, add_idx);
    if (idx1 >= 0 && ir->compact_instructions[idx1].op == TCCIR_OP_SHL) {
      offset_vr = vr1;
      base_op = add_src2;
      shl_idx = idx1;
      shl_q = &ir->compact_instructions[shl_idx];
    }
  }
  if (shl_idx < 0 && irop_has_vreg(add_src2)) {
    int32_t vr2 = irop_get_vreg(add_src2);
    int idx2 = ir_opt_du_def(du, vr2, add_idx);
    if (idx2 >= 0 && ir->compact_instructions[idx2].op == TCCIR_OP_SHL) {
      offset_vr = vr2;
      base_op = add_src1;
      shl_idx = idx2;
      shl_q = &ir->compact_instructions[shl_idx];
    }
  }

  if (shl_idx >= 0) {
    /* Scaled index: base + (index << scale), scale in 1..3 (int/short/long). */
    if (!ir_opt_du_is_single_def(du, offset_vr) || ir_opt_du_uses(du, offset_vr) != 1)
      return 0;

    IROperand shl_src2 = tcc_ir_op_get_src2(ir, shl_q);
    /* An IMM32 with is_lval is a read of memory at that address, not the
     * shift amount itself (`i << *(int *)ADDR`). */
    if (!irop_is_const(shl_src2) || shl_src2.is_lval)
      return 0;

    shift_amount = shl_src2.u.imm32;
    if (shift_amount < 1 || shift_amount > 3)
      return 0;

    index_op = tcc_ir_op_get_src1(ir, shl_q);
    if (irop_is_local(index_op) || irop_is_llocal(index_op))
      return 0;
    if (irop_is_llocal(base_op) || base_op.is_lval)
      return 0;

    /* The fused access reads index at the SHL and base+index at the ADD..mem
     * window: neither may be redefined over the span it must travel. */
    int32_t sbase_vr = irop_has_vreg(base_op) ? irop_get_vreg(base_op) : -1;
    int32_t sindex_vr = irop_has_vreg(index_op) ? irop_get_vreg(index_op) : -1;
    if (!ir_xform_indexed_operands_hold(ir, shl_idx, add_idx, -1, sindex_vr) ||
        !ir_xform_indexed_operands_hold(ir, add_idx, i, sbase_vr, sindex_vr))
      return 0;
  } else {
    /* Unscaled register index: base + index (scale 0), folded into
     * LDR/STR Rt,[Rn,Rm].  Operands are either two plain registers or a
     * global address plus a register — the scaled path already admits a
     * SYMREF base and the backend materializes it, so the byte/short case
     * must not be stricter (it was, which kept `for (i) s += gv[i]` over a
     * global as ADD+DEREF and thereby blocked loop rotation's indirect-lvalue
     * guard).  A constant operand is the displacement case handled
     * elsewhere. */
    if (add_idx >= i)
      return 0;
    int src1_sym = irop_get_tag(add_src1) == IROP_TAG_SYMREF;
    int src2_sym = irop_get_tag(add_src2) == IROP_TAG_SYMREF;
    if (src1_sym && src2_sym)
      return 0;
    if (src1_sym || src2_sym) {
      base_op = src1_sym ? add_src1 : add_src2;
      index_op = src1_sym ? add_src2 : add_src1;
      if (!irop_has_vreg(index_op) || irop_is_const(index_op))
        return 0;
    } else {
      if (!irop_has_vreg(add_src1) || !irop_has_vreg(add_src2))
        return 0;
      if (irop_is_const(add_src1) || irop_is_const(add_src2))
        return 0;
      base_op = add_src1;
      index_op = add_src2;
    }
    shift_amount = 0;

    /* Index may be a plain register or a stack-local lvalue.  Reject
     * double-indirection (is_llocal) and bare pointer lvalues (is_lval without
     * is_local), which need an extra dereference the index slot cannot express;
     * base must be a plain pointer register. */
    if (irop_is_llocal(index_op) || (index_op.is_lval && !irop_is_local(index_op)))
      return 0;
    if (irop_is_local(base_op) || irop_is_llocal(base_op) || base_op.is_lval)
      return 0;

    /* The ADD must reach the memory op with no intervening control flow and
     * no redefinition of either address component, so the fused load/store
     * recomputes the same effective address.  A SYMREF base is a constant
     * address — only the register components can be redefined. */
    int32_t base_vr = irop_has_vreg(base_op) ? irop_get_vreg(base_op) : -1;
    int32_t index_vr = irop_get_vreg(index_op);
    if (!ir_xform_indexed_operands_hold(ir, add_idx, i, base_vr, index_vr))
      return 0;
  }

  IROperand orig_dest = tcc_ir_op_get_dest(ir, q);
  IROperand orig_src1 = tcc_ir_op_get_src1(ir, q);
  /* LOAD_INDEXED takes its width from the dest; a LOAD's is its deref's. */
  if (!is_store && q->op == TCCIR_OP_LOAD && !irop_indexed_load_dest(&orig_dest, orig_src1))
    return 0;

  q->op = is_store ? TCCIR_OP_STORE_INDEXED : TCCIR_OP_LOAD_INDEXED;

  tcc_ir_pool_ensure(ir, 4);
  int new_base_idx = ir->iroperand_pool_count;
  if (new_base_idx + 4 > ir->iroperand_pool_capacity) {
    q->op = is_store ? TCCIR_OP_STORE : TCCIR_OP_LOAD;
    return 0;
  }

  tcc_ir_pool_add(ir, IROP_NONE);
  tcc_ir_pool_add(ir, IROP_NONE);
  tcc_ir_pool_add(ir, IROP_NONE);
  tcc_ir_pool_add(ir, IROP_NONE);
  q->operand_base = new_base_idx;

  IROperand base_op_clean = base_op;
  IROperand index_op_clean = index_op;
  base_op_clean.is_lval = 0;
  /* Transfer the access marks from the deref operand being replaced (LOAD:
   * src1, STORE: dest) onto the base: the backend's 64-bit indexed lowering
   * uses LDRD/STRD, which fault on the unaligned addresses a packed member
   * chain can produce, and the load/store CSE passes need the volatility. */
  irop_carry_access_marks(&base_op_clean, is_store ? orig_dest : orig_src1);
  IROperand scale_imm = irop_make_imm32(0, shift_amount, IROP_BTYPE_INT32);

  if (is_store) {
    irop_indexed_store_val(&orig_src1, orig_dest);
    ir->iroperand_pool[new_base_idx + 0] = base_op_clean;
    ir->iroperand_pool[new_base_idx + 1] = orig_src1;
    ir->iroperand_pool[new_base_idx + 2] = index_op_clean;
    ir->iroperand_pool[new_base_idx + 3] = scale_imm;
  } else {
    ir->iroperand_pool[new_base_idx + 0] = orig_dest;
    ir->iroperand_pool[new_base_idx + 1] = base_op_clean;
    ir->iroperand_pool[new_base_idx + 2] = index_op_clean;
    ir->iroperand_pool[new_base_idx + 3] = scale_imm;
  }

  if (shl_idx >= 0)
    shl_q->op = TCCIR_OP_NOP;
  add_q->op = TCCIR_OP_NOP;
  return 1;
}

const IROptGen fusion_gens[] = {
    {TCCIR_OP_OR, ir_gen_rotate_fusion, "rotate_fusion", 1},
    {TCCIR_OP_ADD, ir_gen_mla_fusion, "mla_fusion", 1},
    {TCCIR_OP_LOAD, ir_gen_indexed_memory_fusion, "indexed_load_fusion", 1},
    {TCCIR_OP_STORE, ir_gen_indexed_memory_fusion, "indexed_store_fusion", 1},
};

const int fusion_gens_count = sizeof(fusion_gens) / sizeof(fusion_gens[0]);

static int ir_gen_deref_indexed_fusion(IROptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  const IROptDU *du = &ctx->du;

  if (!TCC_OPT(tcc_state, opt_indexed_memory))
    return 0;

  IRQuadCompact *q = &ir->compact_instructions[i];

  /* CMP is IN scope.  It used to be excluded because the rewrite turns the read
   * into a LOAD_INDEXED that DSE/alias was said to miss as a use, deleting the
   * producing stores (gcc-torture loop-11).  That no longer holds: the DSE and
   * static-store passes walk operand slots via irop_config[] rather than
   * switching on the opcode, so a LOAD_INDEXED base reads like any other use.
   * loop-11 -- whose `if (a[i] != i)` is exactly the excluded shape -- passes
   * with the fold and drops 1982 -> 1599 cycles.  A compare is where a deref
   * survives as an operand most often (a LOAD gets its own fusion), so the
   * exclusion was costing `lsl`+`add` on every compared array element. */
  /* An inline-asm ASM_INPUT/ASM_OUTPUT marker consumes the OBJECT, not a value:
   * the fold would rewrite its lvalue operand to the load's RESULT -- the
   * object's value -- and ssa:slot_const/sra then forward that value, so no address
   * is left to rebuild the "m" operand from (an "m" operand's address is built
   * with an arithmetic step: a member of a nested local struct, a member read
   * through a pointer to a local struct; the marker then names a plain value
   * vreg and codegen lowers the saved SValue, reading through a register nobody
   * set: docs/bugs/asm-memory-operand-read-forwarded-to-a-value.md). */
  if (q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_LOAD_INDEXED ||
      q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_LOAD_POSTINC || q->op == TCCIR_OP_STORE_POSTINC ||
      q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF ||
      q->op == TCCIR_OP_FUNCCALLVOID || q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_RETURNVALUE ||
      q->op == TCCIR_OP_RETURNVOID || q->op == TCCIR_OP_ASM_INPUT || q->op == TCCIR_OP_ASM_OUTPUT)
    return 0;

  int operand_positions[2] = {0, 0};
  int num_deref = 0;

  /* Only a genuine pointer dereference (address in a register/temp) can be
   * folded into a load's addressing mode.  An is_local/is_llocal lvalue reads a
   * stack variable's value, not an address, so folding would corrupt it. */
  if (irop_config[q->op].has_src1) {
    IROperand s1 = tcc_ir_op_get_src1(ir, q);
    if (s1.is_lval && !irop_is_local(s1) && !irop_is_llocal(s1) && irop_has_vreg(s1))
      operand_positions[num_deref++] = 1;
  }
  if (irop_config[q->op].has_src2) {
    IROperand s2 = tcc_ir_op_get_src2(ir, q);
    if (s2.is_lval && !irop_is_local(s2) && !irop_is_llocal(s2) && irop_has_vreg(s2))
      operand_positions[num_deref++] = 2;
  }

  if (num_deref == 0)
    return 0;

  int total_changes = 0;
  for (int d = 0; d < num_deref; d++) {
    int src_pos = operand_positions[d];
    IROperand deref_op = tcc_ir_op_get_src1_or_2(ir, q, src_pos != 1);

    /* A STRUCT lvalue (a by-value PARAM) means "the struct at this address":
     * its address must reach the consumer, and no single load yields it.
     * Nor does one load yield a _Complex value's two halves. */
    if (deref_op.btype == IROP_BTYPE_STRUCT || deref_op.is_complex)
      continue;

    int32_t addr_vr = irop_get_vreg(deref_op);
    if (addr_vr < 0)
      continue;
    if (!ir_opt_du_is_single_def(du, addr_vr))
      continue;
    if (ir_opt_du_uses(du, addr_vr) != 1)
      continue;

    int add_idx = ir_opt_du_def(du, addr_vr, i);
    if (add_idx < 0)
      continue;

    IRQuadCompact *add_q = &ir->compact_instructions[add_idx];
    if (add_q->op != TCCIR_OP_ADD)
      continue;

    IROperand add_src1 = tcc_ir_op_get_src1(ir, add_q);
    IROperand add_src2 = tcc_ir_op_get_src2(ir, add_q);
    int32_t offset_vr = -1;
    IROperand base_op = IROP_NONE;
    int shl_idx = -1;
    IRQuadCompact *shl_q = NULL;

    if (irop_has_vreg(add_src1)) {
      int32_t vr1 = irop_get_vreg(add_src1);
      int idx1 = ir_opt_du_def(du, vr1, add_idx);
      if (idx1 >= 0 && ir->compact_instructions[idx1].op == TCCIR_OP_SHL) {
        offset_vr = vr1; base_op = add_src2; shl_idx = idx1;
        shl_q = &ir->compact_instructions[shl_idx];
      }
    }
    if (shl_idx < 0 && irop_has_vreg(add_src2)) {
      int32_t vr2 = irop_get_vreg(add_src2);
      int idx2 = ir_opt_du_def(du, vr2, add_idx);
      if (idx2 >= 0 && ir->compact_instructions[idx2].op == TCCIR_OP_SHL) {
        offset_vr = vr2; base_op = add_src1; shl_idx = idx2;
        shl_q = &ir->compact_instructions[shl_idx];
      }
    }
    IROperand index_op;
    int scale_amount;

    if (shl_idx >= 0) {
      /* Scaled register index: base + (index << scale), scale 1..3. */
      if (!ir_opt_du_is_single_def(du, offset_vr) || ir_opt_du_uses(du, offset_vr) != 1)
        continue;

      IROperand shl_src2 = tcc_ir_op_get_src2(ir, shl_q);
      /* An IMM32 with is_lval is a read of memory at that address, not the
       * shift amount itself (`i << *(int *)ADDR`). */
      if (!irop_is_const(shl_src2) || shl_src2.is_lval)
        continue;
      scale_amount = shl_src2.u.imm32;
      if (scale_amount < 1 || scale_amount > 3)
        continue;

      index_op = tcc_ir_op_get_src1(ir, shl_q);
      if (irop_is_llocal(index_op))
        continue;
      if (irop_is_llocal(base_op) || base_op.is_lval)
        continue;

      if (add_idx >= i)
        continue;
      int32_t index_vr = irop_has_vreg(index_op) ? irop_get_vreg(index_op) : -1;
      /* The indexed load reads `index` at the ADD, not at the SHL.
       * ir_xform_indexed_operands_hold only scans linearly between them and
       * ir_xform_same_block ignores jump targets, so a redefinition of
       * `index` after the ADD (e.g. `i++` in a loop body) reaches the ADD
       * again by the back edge, bypassing the SHL, and the load reads the
       * new index.  Require the SHL and ADD in the same block when `index`
       * can change after the SHL: a direct definition after the SHL, or an
       * address-taken index a store through its address can change.  Every
       * entry to the block then re-executes the SHL before the ADD. */
      int bad_block = 0;
      if (index_vr >= 0) {
        int redefined_after_shl = 0;
        for (int j = shl_idx + 1; j < ir->next_instruction_index; j++) {
          IRQuadCompact *dq = &ir->compact_instructions[j];
          /* A STORE_INDEXED/POSTINC dest is an address use, not a write to
           * the named vreg, and an lval dest naming a TEMP writes through
           * that pointer; a non-lval dest, or an lval dest naming a
           * PARAM/VAR slot, writes `index` itself (a parameter is
           * redefined by `P <-- ... [STORE]`, its entry value being no
           * instruction at all).  A definition at or before the SHL is the
           * value the SHL read; any later one can reach the ADD by the
           * back edge. */
          if (irop_config[dq->op].has_dest && dq->op != TCCIR_OP_STORE_INDEXED &&
              dq->op != TCCIR_OP_STORE_POSTINC) {
            IROperand dd = tcc_ir_op_get_dest(ir, dq);
            if (irop_has_vreg(dd) && irop_get_vreg(dd) == index_vr &&
                (!dd.is_lval || TCCIR_DECODE_VREG_TYPE(index_vr) != TCCIR_VREG_TYPE_TEMP)) {
              redefined_after_shl = 1;
              break;
            }
          }
        }
        /* An address-taken index can also change through its address,
         * with no instruction naming it as dest. */
        if (tcc_ir_vreg_flag_addrtaken_get(ir, index_vr) || redefined_after_shl) {
          for (int j = shl_idx + 1; j <= add_idx; j++) {
            if (ir->compact_instructions[j].is_jump_target) {
              bad_block = 1;
              break;
            }
          }
        }
      }
      if (bad_block ||
          !ir_xform_indexed_operands_hold(ir, shl_idx, add_idx, -1, index_vr) ||
          !ir_xform_range_preserves_memory(ir, add_idx, i) ||
          ir_xform_range_writes_addrtaken(ir, add_idx, i))
        continue;
    } else {
      /* Constant displacement: base + #imm -> LOAD_INDEXED [base, #imm].  Here
       * the load is a deref embedded as an arithmetic operand (e.g. `*(p+4) & 1`),
       * so no explicit LOAD op exists for the standalone disp-fusion pass. */
      if (!TCC_OPT(tcc_state, opt_disp_fusion))
        continue;

      int imm_disp;
      /* An IMM32 with is_lval is a read of memory at that address, not a
       * constant displacement (`p + *(int *)ADDR`). */
      if (irop_get_tag(add_src2) == IROP_TAG_IMM32 && !add_src2.is_lval &&
          irop_get_tag(add_src1) == IROP_TAG_VREG && irop_has_vreg(add_src1)) {
        base_op = add_src1;
        imm_disp = (int)add_src2.u.imm32;
      } else if (irop_get_tag(add_src1) == IROP_TAG_IMM32 && !add_src1.is_lval &&
                 irop_get_tag(add_src2) == IROP_TAG_VREG && irop_has_vreg(add_src2)) {
        base_op = add_src2;
        imm_disp = (int)add_src1.u.imm32;
      } else {
        continue;
      }

      /* Thumb-2 ldr/str displacement range (positive imm12 / negative imm8). */
      if (imm_disp > 4095 || imm_disp < -255)
        continue;
      if (irop_is_local(base_op) || irop_is_llocal(base_op) || base_op.is_lval)
        continue;

      {
        int access_btype = deref_op.btype;
        if (access_btype == IROP_BTYPE_INT64 || access_btype == IROP_BTYPE_FLOAT64)
          continue;
      }

      if (add_idx >= i)
        continue;

      /* LOAD_INDEXED sits at add_idx so base_op is still read there; only
       * memory stability across (add_idx, i) is needed for hoisting the load --
       * and no write to an address-taken local the pointer may name. */
      if (!ir_xform_same_block(ir, add_idx, i) ||
          !ir_xform_range_preserves_memory(ir, add_idx, i) ||
          ir_xform_range_writes_addrtaken(ir, add_idx, i))
        continue;

      index_op = irop_make_imm32(0, imm_disp, IROP_BTYPE_INT32);
      scale_amount = 0;
    }

    int32_t loaded_vr = tcc_ir_vreg_alloc_temp(ir);
    if (loaded_vr < 0)
      continue;
    /* Grow the pool rather than bail when full, so large unrolled code doesn't
     * leave later derefs unfolded once capacity is hit. */
    tcc_ir_pool_ensure(ir, 4);

    int new_base_idx = ir->iroperand_pool_count;
    tcc_ir_pool_add(ir, IROP_NONE);
    tcc_ir_pool_add(ir, IROP_NONE);
    tcc_ir_pool_add(ir, IROP_NONE);
    tcc_ir_pool_add(ir, IROP_NONE);

    IROperand loaded_op = irop_make_vreg(loaded_vr, deref_op.btype ? deref_op.btype : IROP_BTYPE_INT32);
    loaded_op.is_unsigned = deref_op.is_unsigned;
    IROperand base_clean = base_op;
    base_clean.is_lval = 0;
    /* Same access-mark transfer as in ir_gen_indexed_memory_fusion. */
    irop_carry_access_marks(&base_clean, deref_op);
    IROperand scale_imm = irop_make_imm32(0, scale_amount, IROP_BTYPE_INT32);

    ir->iroperand_pool[new_base_idx + 0] = loaded_op;
    ir->iroperand_pool[new_base_idx + 1] = base_clean;
    ir->iroperand_pool[new_base_idx + 2] = index_op;
    ir->iroperand_pool[new_base_idx + 3] = scale_imm;

    add_q->op = TCCIR_OP_LOAD_INDEXED;
    add_q->operand_base = new_base_idx;
    if (shl_q)
      shl_q->op = TCCIR_OP_NOP;

    IROperand clean_op = loaded_op;
    q = &ir->compact_instructions[i];
    if (src_pos == 1)
      tcc_ir_op_set_src1(ir, q, clean_op);
    else
      tcc_ir_op_set_src2(ir, q, clean_op);

    total_changes++;
  }
  return total_changes;
}

const IROptGen fusion_deref_indexed_gens[] = {
    {-1, ir_gen_deref_indexed_fusion, "deref_indexed_fusion", 1},
};

const int fusion_deref_indexed_gens_count = 1;
