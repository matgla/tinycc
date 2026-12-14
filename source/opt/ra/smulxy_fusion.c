/*
 *  TCC IR - SMUL<x><y> / SMLA<x><y> selection
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#define USING_GLOBALS
#include "ir.h"
#include "regalloc.h"

/* A 16x16 -> 32 signed multiply, `(int32_t)(int16_t)a * (int16_t)b`, reaches
 * here as a MUL (or, with an addend, an MLA) of two sign-extended halfwords:
 *
 *   T1 <-- a SBFX #(lsb 0, width 16)      bottom half of a   (SXTH)
 *   T2 <-- b SAR #16                      top half of b      (ASR)
 *   T3 <-- T1 MUL T2                      [MLA T2 + c]
 *
 * The DSP extension multiplies the halves in place: SMULBT a, b (SMLABT a, b,
 * c), and the extensions go.  A SBFX of bits 16..31 is the top half too, and
 * a source that is itself a signed 16-bit value (an int16_t parameter or
 * local) is the bottom half of its register.  Only a single-use extension
 * whose source still holds the same value at the multiply is taken, so every
 * rewrite removes an instruction or the SXTH the backend would put on a
 * 16-bit operand.  An extension read by several multiplies (the four
 * products of a complex q15 multiply share two) goes once none is left
 * reading it.  Last IR rewrite before the register allocator, like
 * ra:umaal: no earlier pass knows the SMUL ops. */

typedef struct SmulCtx
{
  TCCIRState *ir;
  int n;
  int ntemp;
  int *mentions;  /* per TEMP position: operand slots naming it (defs and uses) */
  int *def_idx;   /* per TEMP position: the (last) instruction defining it */
  uint8_t *ndefs; /* per TEMP position: definitions, saturating at 2 */
} SmulCtx;

static int smul_nops(const IRQuadCompact *q)
{
  int n = irop_config[q->op].has_dest + irop_config[q->op].has_src1 + irop_config[q->op].has_src2;
  if (tcc_ir_op_is_mac(q->op) || q->op == TCCIR_OP_LOAD_INDEXED || q->op == TCCIR_OP_STORE_INDEXED ||
      q->op == TCCIR_OP_SELECT)
    n++;
  return n;
}

static int smul_temp_pos(IROperand op)
{
  if (op.is_lval || !irop_has_vreg(op))
    return -1;
  int32_t vr = irop_get_vreg(op);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return -1;
  return TCCIR_DECODE_VREG_POSITION(vr);
}

static void smul_census(SmulCtx *c)
{
  TCCIRState *ir = c->ir;
  memset(c->mentions, 0, sizeof(int) * (size_t)c->ntemp);
  memset(c->ndefs, 0, (size_t)c->ntemp);
  for (int p = 0; p < c->ntemp; p++)
    c->def_idx[p] = -1;
  for (int i = 0; i < c->n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    int nops = smul_nops(q);
    for (int k = 0; k < nops; k++)
    {
      int32_t vr = irop_get_vreg(ir->iroperand_pool[q->operand_base + k]);
      if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP && TCCIR_DECODE_VREG_POSITION(vr) < c->ntemp)
        c->mentions[TCCIR_DECODE_VREG_POSITION(vr)]++;
    }
    if (irop_config[q->op].has_dest)
    {
      int p = smul_temp_pos(tcc_ir_op_get_dest(ir, q));
      if (p >= 0 && p < c->ntemp)
      {
        c->def_idx[p] = i;
        if (c->ndefs[p] < 2)
          c->ndefs[p]++;
      }
    }
  }
}

/* A 32-bit register value: a vreg read, not memory, not a constant. */
static int smul_word_value(IROperand v)
{
  return irop_is_vreg_value(v) && !v.is_lval && !v.is_complex && irop_get_btype(v) == IROP_BTYPE_INT32;
}

/* No label in (from, to] and no redefinition of `v` in (from, to). */
static int smul_value_stable(TCCIRState *ir, IROperand v, int from, int to)
{
  int32_t vr = irop_get_vreg(v);
  for (int k = from + 1; k <= to; k++)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->is_jump_target)
      return 0;
    if (q->op == TCCIR_OP_NOP || k == to)
      continue;
    if (irop_config[q->op].has_dest && !tcc_ir_op_dest_is_lval(ir, q) && tcc_ir_op_dest_has_vreg(ir, q) &&
        tcc_ir_op_dest_vreg(ir, q) == vr)
      return 0;
  }
  return 1;
}

/* Operand `op` of the multiply at `use` as a halfword of a register: *src the
 * register, return 0 for its bottom half, 1 for its top half, -1 if neither.
 * *ext is the extension the multiply stops reading, or -1. */
static int smul_half(SmulCtx *c, IROperand op, int use, IROperand *src, int *kill)
{
  TCCIRState *ir = c->ir;
  *kill = -1;
  if (op.is_lval || op.is_complex || !irop_is_vreg_value(op))
    return -1;
  int p = smul_temp_pos(op);
  if (p >= 0 && p < c->ntemp && c->mentions[p] >= 2 && c->ndefs[p] == 1)
  {
    int d = c->def_idx[p];
    if (d >= 0 && d < use)
    {
      IRQuadCompact *dq = &ir->compact_instructions[d];
      int half = -1;
      if (!tcc_ir_barrel_shift_at(ir, dq) && !tcc_ir_op_dest_is_lval(ir, dq) &&
          tcc_ir_op_dest_btype(ir, dq) == IROP_BTYPE_INT32 && tcc_ir_op_src2_is_imm(ir, dq))
      {
        const int64_t k = tcc_ir_op_src2_imm(ir, dq);
        if (dq->op == TCCIR_OP_SBFX && !(k & UBFX_HI_HALF) && ((k >> 5) & 31) == 16 && ((k & 31) == 0 || (k & 31) == 16))
          half = (k & 31) == 16;
        else if (dq->op == TCCIR_OP_SAR && k == 16)
          half = 1;
      }
      IROperand s = tcc_ir_op_get_src1(ir, dq);
      if (half >= 0 && smul_word_value(s) && smul_value_stable(ir, s, d, use))
      {
        *src = s;
        *kill = d;
        return half;
      }
    }
  }
  /* An int16_t value: the bottom half of its register, whatever the top
   * holds -- the backend would have sign-extended it for the MUL. */
  if (irop_get_btype(op) == IROP_BTYPE_INT16 && !op.is_unsigned)
  {
    *src = op;
    return 0;
  }
  return -1;
}

static void smul_set_ops(TCCIRState *ir, IRQuadCompact *q, const IROperand *ops, int n)
{
  int base = ir->iroperand_pool_count;
  tcc_ir_pool_ensure(ir, n);
  for (int k = 0; k < n; k++)
    tcc_ir_pool_add(ir, ops[k]);
  q->operand_base = base;
}

static int smul_try(SmulCtx *c, int i)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  if ((q->op != TCCIR_OP_MUL && q->op != TCCIR_OP_MLA) || tcc_ir_barrel_shift_at(ir, q) ||
      tcc_ir_op_dest_is_lval(ir, q) || tcc_ir_op_dest_btype(ir, q) != IROP_BTYPE_INT32)
    return 0;
  IROperand a, b;
  int ka, kb;
  int ha = smul_half(c, tcc_ir_op_get_src1(ir, q), i, &a, &ka);
  if (ha < 0)
    return 0;
  int hb = smul_half(c, tcc_ir_op_get_src2(ir, q), i, &b, &kb);
  if (hb < 0)
    return 0;
  const int mla = q->op == TCCIR_OP_MLA;
  IROperand ops[4] = {tcc_ir_op_get_dest(ir, q), a, b, mla ? tcc_ir_op_get_accum(ir, q) : IROP_NONE};
  q->op = (mla ? TCCIR_OP_SMLABB : TCCIR_OP_SMULBB) + (ha << 1) + hb;
  smul_set_ops(ir, q, ops, mla ? 4 : 3);
  /* One mention fewer of each extension's result: once only its def is
   * left, the extension goes.  The sources a / b keep their census -- the
   * multiply reads them where the extension did. */
  const int kills[2] = {ka, kb};
  for (int k = 0; k < 2; k++)
  {
    if (kills[k] < 0)
      continue;
    IRQuadCompact *dq = &ir->compact_instructions[kills[k]];
    int p = smul_temp_pos(tcc_ir_op_get_dest(ir, dq));
    if (p >= 0 && p < c->ntemp && --c->mentions[p] == 1)
      dq->op = TCCIR_OP_NOP;
  }
  return 1;
}

int ra_fuse_smulxy(TCCIRState *ir)
{
  if (!tcc_machine_has_smulxy() || ir->next_instruction_index < 2)
    return 0;
  SmulCtx c = {.ir = ir, .n = ir->next_instruction_index};
  c.ntemp = ir->next_temporary_variable > 0 ? ir->next_temporary_variable : 1;

  /* Cheap prefilter: a MUL or MLA at all. */
  int any = 0;
  for (int i = 0; i < c.n && !any; i++)
    any = ir->compact_instructions[i].op == TCCIR_OP_MUL || ir->compact_instructions[i].op == TCCIR_OP_MLA;
  if (!any)
    return 0;

  c.mentions = tcc_mallocz(sizeof(int) * (size_t)c.ntemp);
  c.def_idx = tcc_malloc(sizeof(int) * (size_t)c.ntemp);
  c.ndefs = tcc_mallocz((size_t)c.ntemp);
  smul_census(&c);

  int changes = 0;
  for (int i = 0; i < c.n; i++)
    changes += smul_try(&c, i);

  tcc_free(c.mentions);
  tcc_free(c.def_idx);
  tcc_free(c.ndefs);
  return changes;
}
