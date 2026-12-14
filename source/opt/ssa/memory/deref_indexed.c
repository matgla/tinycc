/*
 *  TCC IR - SSA indexed addressing for dereferenced operands (ssa:deref_indexed)
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

/* A load the frontend folded into an arithmetic operand -- `x + S[i]` is
 * `T <- base ADD (i SHL 2); D <- x ADD T***DEREF***` -- keeps its address
 * arithmetic: `lsl`, `add`, then `ldr [T]` at codegen.  The flat pipeline's
 * deref_indexed_fusion folds the address into the load's addressing mode, but
 * only while the base is a plain register: a base that is a local VARIABLE
 * then (`const u32 *S = key->S;`) is a stack lvalue until SSA promotes it,
 * and once it is a temp nothing looks again.  Blowfish's round function reads
 * all of its S-box entries this way: four instructions per entry where one
 * `ldr r, [base, idx, lsl #2]` does.
 *
 * Here, on SSA form:
 *
 *   S <- i SHL #s                 (s 1..3)               (dead unless read elsewhere)
 *   T <- base ADD S               (single use)        ->  L <- base LOAD_INDEXED i, #s
 *   D <- x OP T***DEREF***                                D <- x OP L
 *
 * and the displacement form `T <- base ADD #k` -> `L <- base LOAD_INDEXED #k`,
 * and the register form `T <- a ADD b` -> `L <- a LOAD_INDEXED b, #0`.
 *
 * The load moves from the consumer up to the ADD, so nothing between them may
 * write memory, branch, or join (ir_range_safe), and the ADD's operands must
 * still hold their values there.  Target independent: the indexed forms are
 * LDR [Rn, Rm, LSL #s] / [Rn, #imm] on ARM and (base,index,scale) / disp(base)
 * on x86_64. */

#define USING_GLOBALS

#include "ir.h"
#include "ssa_opt.h"
#include "opt_range.h"

/* The arithmetic consumers a deref operand is folded into. */
static int di_consumer_op(int op)
{
  switch (op) {
  case TCCIR_OP_ADD:
  case TCCIR_OP_SUB:
  case TCCIR_OP_MUL:
  case TCCIR_OP_AND:
  case TCCIR_OP_OR:
  case TCCIR_OP_XOR:
  case TCCIR_OP_SHL:
  case TCCIR_OP_SAR:
  case TCCIR_OP_SHR:
  case TCCIR_OP_CMP:
    return 1;
  default:
    return 0;
  }
}

/* A value read of a register (no dereference, no frame slot). */
static int di_plain_reg(IROperand o)
{
  return irop_get_tag(o) == IROP_TAG_VREG && irop_has_vreg(o) && !o.is_lval && !irop_is_local(o) &&
         !irop_is_llocal(o) && !irop_is_const(o);
}

/* A base the indexed forms take: a register value or a global's address. */
static int di_base_ok(IROperand o)
{
  if (o.is_lval || irop_is_local(o) || irop_is_llocal(o))
    return 0;
  if (irop_get_tag(o) == IROP_TAG_SYMREF)
    return 1;
  return di_plain_reg(o);
}

/* The only definition of TEMP `vr`, an instruction with a single use, or -1. */
static int di_single_def_single_use(IRSSAOptCtx *ctx, int32_t vr)
{
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return -1;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
  if (!vi || ssa_opt_def_total(vi) != 1 || vi->def_instr < 0 || vi->use_count != 1 ||
      vi->uses[0].kind != SSA_USE_INSTR)
    return -1;
  return vi->def_instr;
}

/* Is `op` read-stable anywhere: no vreg, or a TEMP with one definition. */
static int di_single_def(IRSSAOptCtx *ctx, IROperand op)
{
  int32_t vr = irop_has_vreg(op) ? irop_get_vreg(op) : -1;
  if (vr < 0)
    return 1;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr); /* TEMPs only */
  return vi && ssa_opt_def_total(vi) <= 1;
}

/* Does an instruction in (lo, hi) write vreg `vr` itself (not through it)? */
static int di_redefined(TCCIRState *ir, int lo, int hi, int32_t vr)
{
  if (vr < 0)
    return 0;
  for (int j = lo + 1; j < hi; j++) {
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (!irop_config[q->op].has_dest)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (!d.is_lval && irop_has_vreg(d) && irop_get_vreg(d) == vr)
      return 1;
  }
  return 0;
}

/* May the load read `o` at `at` instead of where it was read, at `from`? */
static int di_holds(IRSSAOptCtx *ctx, IROperand o, int from, int at)
{
  if (di_single_def(ctx, o))
    return 1;
  return !di_redefined(ctx->ir, from, at, irop_has_vreg(o) ? irop_get_vreg(o) : -1);
}

static int di_try(IRSSAOptCtx *ctx, int i, int side)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand deref = tcc_ir_op_get_src1_or_2(ir, q, side != 0);

  if (!deref.is_lval || irop_get_tag(deref) != IROP_TAG_VREG || !irop_has_vreg(deref) || irop_is_local(deref) ||
      irop_is_llocal(deref) || deref.is_complex || irop_is_ldouble(deref))
    return 0;
  if (deref.btype != IROP_BTYPE_INT8 && deref.btype != IROP_BTYPE_INT16 && deref.btype != IROP_BTYPE_INT32)
    return 0;

  int32_t avr = irop_get_vreg(deref);
  int add_idx = di_single_def_single_use(ctx, avr);
  if (add_idx < 0 || add_idx >= i)
    return 0;
  IRQuadCompact *aq = &ir->compact_instructions[add_idx];
  if (aq->op != TCCIR_OP_ADD || ctx->cfg->instr_to_block[add_idx] != ctx->cfg->instr_to_block[i])
    return 0;
  /* A shift fused into this ADD's barrel shifter (`base + (i << 4)`) lives in
   * a side table, not in the operands: the indexed form would drop it. */
  if (tcc_ir_barrel_shift_at(ir, aq))
    return 0;
  IROperand a1 = tcc_ir_op_get_src1(ir, aq), a2 = tcc_ir_op_get_src2(ir, aq);

  IROperand base = IROP_NONE, index = IROP_NONE;
  int scale = 0, shl_idx = -1;
  for (int s = 0; s < 2 && shl_idx < 0; s++) {
    IROperand o = s ? a1 : a2, other = s ? a2 : a1;
    if (!di_plain_reg(o) || !di_base_ok(other))
      continue;
    /* The shift may have other readers (GVN shares `i << 1` between `s[i]`
     * and `us[i]`): it stays for them, and dies with its last one. */
    IRSSAVregInfo *svi = ssa_opt_vinfo(ctx, irop_get_vreg(o));
    int d = svi && ssa_opt_def_total(svi) == 1 ? svi->def_instr : -1;
    if (d < 0 || d >= add_idx || ir->compact_instructions[d].op != TCCIR_OP_SHL)
      continue;
    IRQuadCompact *sq = &ir->compact_instructions[d];
    IROperand amt = tcc_ir_op_get_src2(ir, sq), idx = tcc_ir_op_get_src1(ir, sq);
    if (amt.tag != IROP_TAG_IMM32 || !di_plain_reg(idx))
      continue;
    int32_t k = (int32_t)irop_get_imm64_ex(ir, amt);
    if (k < 1 || k > 3 || !di_holds(ctx, idx, d, add_idx))
      continue;
    shl_idx = d;
    scale = k;
    base = other;
    index = idx;
  }
  if (shl_idx < 0) {
    /* x86_64 ALU instructions read `disp(base)` themselves (`lea; xor (r)`
     * and `mov disp(r); xor` cost the same) and the split value needs a
     * register of its own: rijndael's round +1.3% there. */
    if (PTR_SIZE == 8)
      return 0;
    if (a2.tag == IROP_TAG_IMM32 && di_base_ok(a1)) {
      int32_t k = (int32_t)irop_get_imm64_ex(ir, a2);
      /* Within every target's immediate offset (Thumb-2: +4095 / -255). */
      if (k < -255 || k > 4095)
        return 0;
      base = a1;
      index = irop_make_imm32(0, k, IROP_BTYPE_INT32);
    } else if (di_plain_reg(a1) && di_plain_reg(a2)) {
      base = a1;
      index = a2;
    } else {
      return 0;
    }
  }

  /* The load now happens at the ADD: nothing in between may store, call,
   * branch, join, or touch volatile memory; reading memory is fine. */
  if (!ir_range_safe(ir, add_idx, i, IR_HZ_ALL & ~(IR_HZ_MEM_READ | IR_HZ_SRC_LVAL | IR_HZ_FLAGS_SET | IR_HZ_FLAGS_READ)))
    return 0;

  int32_t lvr = tcc_ir_vreg_alloc_temp(ir);
  if (lvr < 0)
    return 0;
  IROperand dest = irop_make_vreg(lvr, IROP_BTYPE_INT32);
  dest.is_unsigned = deref.is_unsigned;
  if (!irop_indexed_load_dest(&dest, deref))
    return 0;

  tcc_ir_pool_ensure(ir, 4);
  int pb = ir->iroperand_pool_count;
  for (int k = 0; k < 4; k++)
    tcc_ir_pool_add(ir, IROP_NONE);
  aq = &ir->compact_instructions[add_idx];
  base.is_lval = 0;
  irop_carry_access_marks(&base, deref);
  ir->iroperand_pool[pb + 0] = dest;
  ir->iroperand_pool[pb + 1] = base;
  ir->iroperand_pool[pb + 2] = index;
  ir->iroperand_pool[pb + 3] = irop_make_imm32(0, scale, IROP_BTYPE_INT32);
  aq->op = TCCIR_OP_LOAD_INDEXED;
  aq->operand_base = pb;

  q = &ir->compact_instructions[i];
  if (side)
    tcc_ir_op_set_src2(ir, q, dest);
  else
    tcc_ir_op_set_src1(ir, q, dest);
  return 1;
}

int ssa_opt_deref_indexed(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  if (!ctx->cfg || !TCC_OPT(tcc_state, opt_indexed_memory))
    return 0;
  int n = ir->next_instruction_index;
  int changes = 0;
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (!di_consumer_op(q->op) || tcc_ir_barrel_shift_at(ir, q))
      continue;
    /* Both sides may be derefs: the second one's ADD sits between the first
     * one's and the consumer, and is a plain read once rewritten. */
    for (int side = 0; side < 2; side++)
      changes += di_try(ctx, i, side);
  }
  if (changes)
    tcc_ir_ssa_opt_rebuild(ctx);
  return changes;
}
