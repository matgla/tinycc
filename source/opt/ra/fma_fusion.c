/*
 *  TCC IR - fused float multiply-add (VFMA / VFMS / VFNMS.F32)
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
#include "opt_xform.h"
#include "regalloc.h"

/* A float product whose only use is an add or subtract becomes one fused
 * instruction, rounded once:
 *
 *   T <- a FMUL b ; D <- c FADD T   ->   D <- FMA  a * b + c     vfma.f32  c += a*b
 *   T <- a FMUL b ; D <- c FSUB T   ->   D <- FMS  a * b from c  vfms.f32  c -= a*b
 *   T <- a FMUL b ; D <- T FSUB c   ->   D <- FNMS a * b - c     vfnms.f32 c = a*b - c
 *
 * The result can differ from the two roundings in the last bit, so the source
 * has to allow it: under -ffp-contract=on (the default) only an add the
 * frontend marked (tcc_ir_fp_contract_at) -- the product is a temporary of
 * the same expression (ir/gen/float.c) and #pragma STDC FP_CONTRACT is not
 * OFF; under
 * -ffp-contract=fast any; under off none.
 *
 * Single precision only: double arithmetic is a library call or the RP2350's
 * DCP on every FPU this backend drives, and neither has a fused form.
 *
 * Runs after ra:umaal, the last IR rewrites: the passes before it never see
 * these ops; the allocator and codegen read the accumulator through
 * tcc_ir_op_is_mac like MLA's. */

typedef struct FmaCtx
{
  TCCIRState *ir;
  int n;
  int ntemp;
  int *mentions;  /* per TEMP position: operand slots naming it (defs and uses) */
  int *def_idx;   /* per TEMP position: the (last) instruction defining it */
  uint8_t *ndefs; /* per TEMP position: definitions, saturating at 2 */
} FmaCtx;

static int fma_nops(const IRQuadCompact *q)
{
  int n = irop_config[q->op].has_dest + irop_config[q->op].has_src1 + irop_config[q->op].has_src2;
  if (tcc_ir_op_is_mac(q->op) || q->op == TCCIR_OP_LOAD_INDEXED || q->op == TCCIR_OP_STORE_INDEXED ||
      q->op == TCCIR_OP_SELECT)
    n++;
  return n;
}

static int fma_temp_pos(IROperand op)
{
  if (op.is_lval || !irop_has_vreg(op))
    return -1;
  int32_t vr = irop_get_vreg(op);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return -1;
  return TCCIR_DECODE_VREG_POSITION(vr);
}

static void fma_census(FmaCtx *c)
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
    int nops = fma_nops(q);
    for (int k = 0; k < nops; k++)
    {
      int32_t vr = irop_get_vreg(ir->iroperand_pool[q->operand_base + k]);
      if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP && TCCIR_DECODE_VREG_POSITION(vr) < c->ntemp)
        c->mentions[TCCIR_DECODE_VREG_POSITION(vr)]++;
    }
    if (irop_config[q->op].has_dest)
    {
      int p = fma_temp_pos(tcc_ir_op_get_dest(ir, q));
      if (p >= 0 && p < c->ntemp)
      {
        c->def_idx[p] = i;
        if (c->ndefs[p] < 2)
          c->ndefs[p]++;
      }
    }
  }
}

/* A plain single-precision value: no complex pair, no double. */
static int fma_is_f32(IROperand op)
{
  return irop_get_btype(op) == IROP_BTYPE_FLOAT32 && !op.is_complex;
}

/* The FMUL defining `op` when `op` is a TEMP with exactly one def and this one
 * use, the def before `use`; else -1. */
static int fma_product_def(FmaCtx *c, IROperand op, int use)
{
  if (!fma_is_f32(op))
    return -1;
  int p = fma_temp_pos(op);
  if (p < 0 || p >= c->ntemp || c->mentions[p] != 2 || c->ndefs[p] != 1)
    return -1;
  int d = c->def_idx[p];
  if (d < 0 || d >= use)
    return -1;
  IRQuadCompact *dq = &c->ir->compact_instructions[d];
  if (dq->op != TCCIR_OP_FMUL || !fma_is_f32(tcc_ir_op_get_dest(c->ir, dq)) ||
      !fma_is_f32(tcc_ir_op_get_src1(c->ir, dq)) || !fma_is_f32(tcc_ir_op_get_src2(c->ir, dq)))
    return -1;
  return d;
}

/* The multiply's operands are read at `use` instead of at `def`: they must
 * still hold the same values there.  Straight-line code with no label in
 * (def, use], no redefinition of a register operand, and no store when an
 * operand is read from memory. */
static int fma_operands_stable(TCCIRState *ir, int def, int use)
{
  IRQuadCompact *dq = &ir->compact_instructions[def];
  IROperand ops[2] = {tcc_ir_op_get_src1(ir, dq), tcc_ir_op_get_src2(ir, dq)};
  if (!ir_xform_same_block(ir, def, use))
    return 0;
  for (int k = def + 1; k <= use; k++)
    if (ir->compact_instructions[k].is_jump_target)
      return 0;
  for (int j = 0; j < 2; j++)
  {
    if (ir_xform_operand_reads_memory(ops[j]) && !ir_xform_range_preserves_memory(ir, def, use))
      return 0;
    if (!irop_has_vreg(ops[j]))
      continue;
    int32_t vr = irop_get_vreg(ops[j]);
    if (vr < 0)
      continue;
    for (int k = def + 1; k < use; k++)
    {
      IRQuadCompact *q = &ir->compact_instructions[k];
      if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
        continue;
      if (tcc_ir_op_dest_has_vreg(ir, q) && tcc_ir_op_dest_vreg(ir, q) == vr)
        return 0;
    }
  }
  return 1;
}

static int fma_try(FmaCtx *c, int i, int fast)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  if ((q->op != TCCIR_OP_FADD && q->op != TCCIR_OP_FSUB) || (!fast && !tcc_ir_fp_contract_at(ir, q)))
    return 0;
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  IROperand s1 = tcc_ir_op_get_src1(ir, q);
  IROperand s2 = tcc_ir_op_get_src2(ir, q);
  if (!fma_is_f32(dest) || !fma_is_f32(s1) || !fma_is_f32(s2))
    return 0;

  /* The product as src2 first: `c - a*b` is VFMS, and in `a*b + c*d` the
   * later product fuses, the earlier one is ready as the accumulator. */
  int d = fma_product_def(c, s2, i);
  int prod_is_src1 = 0;
  if (d < 0 || !fma_operands_stable(ir, d, i))
  {
    d = fma_product_def(c, s1, i);
    prod_is_src1 = 1;
    if (d < 0 || !fma_operands_stable(ir, d, i))
      return 0;
  }
  IROperand accum = prod_is_src1 ? s2 : s1;
  TccIrOp op = q->op == TCCIR_OP_FADD ? TCCIR_OP_FMA : prod_is_src1 ? TCCIR_OP_FNMS : TCCIR_OP_FMS;

  IRQuadCompact *mq = &ir->compact_instructions[d];
  IROperand a = tcc_ir_op_get_src1(ir, mq);
  IROperand b = tcc_ir_op_get_src2(ir, mq);

  /* Four operands where the add had three: a fresh pool region, as MLA. */
  int new_base = ir->iroperand_pool_count;
  tcc_ir_pool_ensure(ir, 4);
  tcc_ir_pool_add(ir, dest);
  tcc_ir_pool_add(ir, a);
  tcc_ir_pool_add(ir, b);
  tcc_ir_pool_add(ir, accum);
  q->operand_base = new_base;
  q->op = op;
  ir_xform_nop(ir, d);
  return 1;
}

int ra_fuse_fma(TCCIRState *ir)
{
  const int mode = tcc_state->fp_contract;
  if (mode == 0 || !tcc_machine_has_ffma() || ir->next_instruction_index < 2)
    return 0;
  const int fast = mode == 2;

  /* Cheap prefilter: an add that may contract, and a multiply. */
  int any_add = 0, any_mul = 0;
  for (int i = 0; i < ir->next_instruction_index && !(any_add && any_mul); i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    any_mul |= q->op == TCCIR_OP_FMUL;
    any_add |= (q->op == TCCIR_OP_FADD || q->op == TCCIR_OP_FSUB) && (fast || tcc_ir_fp_contract_at(ir, q));
  }
  if (!any_add || !any_mul)
    return 0;

  FmaCtx c = {.ir = ir, .n = ir->next_instruction_index};
  c.ntemp = ir->next_temporary_variable > 0 ? ir->next_temporary_variable : 1;
  c.mentions = tcc_malloc(sizeof(int) * (size_t)c.ntemp);
  c.def_idx = tcc_malloc(sizeof(int) * (size_t)c.ntemp);
  c.ndefs = tcc_malloc((size_t)c.ntemp);
  fma_census(&c);

  /* A fusion reads the product's operands later and deletes the product's
   * temp: neither changes another candidate's census, since each product has
   * one use and the operands moved are not temps defined in between. */
  int changes = 0;
  for (int i = 0; i < c.n; i++)
    changes += fma_try(&c, i, fast);

  tcc_free(c.mentions);
  tcc_free(c.def_idx);
  tcc_free(c.ndefs);
  return changes;
}
