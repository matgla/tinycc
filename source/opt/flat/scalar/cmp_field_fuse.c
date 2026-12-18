/*
 *  TCC IR - Aggregate field-compare fusion (flat, pre-SSA)
 *
 *  Collapses `a.f1 != b.f1 || a.f2 != b.f2 || ...` (a run of >=2 bitfield-extract
 *  CMPs all branching "!=" to one label) into `t = A^B; t &= union_mask; CMP t,#0`.
 *  Sound signed and unsigned since != is bit-pattern inequality over disjoint field
 *  masks. Runs before the fusion group folds a side's final shift into the CMP.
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

#include "tcc.h"
#include "tccir.h"
#include "tccir_operand.h"
#include "ir.h"
#include "opt.h"
#include "opt_utils.h"
#include "opt_engine.h"
#include "log.h"

#ifndef LOG_CMPFUSE
#ifdef TCC_LOG_CMPFUSE
#define LOG_CMPFUSE(...) fprintf(stderr, "[CMPFUSE] " __VA_ARGS__), fprintf(stderr, "\n")
#else
#define LOG_CMPFUSE(...) ((void)0)
#endif
#endif

/* Two operands denote the same base word: same TEMP/PARAM vreg, or the same
 * memory lvalue (same symbol + addend, same width/deref). */
static int cmpf_same_base(TCCIRState *ir, IROperand a, IROperand b)
{
  if (a.is_lval != b.is_lval)
    return 0;
  if (irop_get_btype(a) != irop_get_btype(b))
    return 0;
  int32_t va = irop_get_vreg(a), vb = irop_get_vreg(b);
  if (va >= 0 || vb >= 0)
    return va >= 0 && va == vb;
  if (a.tag != b.tag)
    return 0;
  if (a.tag == IROP_TAG_SYMREF)
  {
    IRPoolSymref *ra = irop_get_symref_ex(ir, a);
    IRPoolSymref *rb = irop_get_symref_ex(ir, b);
    return ra && rb && ra->sym == rb->sym && ra->addend == rb->addend;
  }
  return a.u.imm32 == b.u.imm32;
}

/* Trace a CMP operand back through one bitfield-extract chain to its base word,
 * accumulating the field mask and right-shift count: AND #m (shift 0);
 * (x SHL a) SHR b (shift b-a); x SHR s (shift s).  Unrecognised -> whole-word
 * (base = operand, mask = 0xffffffff, shift = 0). */
static int cmpf_trace(TCCIRState *ir, IROperand op, int before_idx, IROperand *base,
                      uint32_t *mask, int *shift)
{
  *base = op;
  *mask = 0xffffffffu;
  *shift = 0;

  if (op.is_lval)
    return 1; /* memory operand used directly: whole word */
  int32_t vr = irop_get_vreg(op);
  if (vr < 0)
    return 1; /* immediate: whole value */
  int d = tcc_ir_find_defining_instruction(ir, vr, before_idx);
  if (d < 0)
    return 1;
  IRQuadCompact *dq = &ir->compact_instructions[d];
  if (tcc_ir_op_dest_btype(ir, dq) != IROP_BTYPE_INT32)
    return 1;
  IROperand s1 = tcc_ir_op_get_src1(ir, dq);

  if (dq->op == TCCIR_OP_AND && tcc_ir_op_src2_is_imm(ir, dq) && !tcc_ir_op_src2_is_sym(ir, dq))
  {
    *base = s1;
    *mask = (uint32_t)tcc_ir_op_src2_imm(ir, dq);
    *shift = 0;
    return 1;
  }
  if (dq->op == TCCIR_OP_SHR && tcc_ir_op_src2_is_imm(ir, dq) && !tcc_ir_op_src2_is_sym(ir, dq))
  {
    int s = (int)tcc_ir_op_src2_imm(ir, dq);
    if (s < 0 || s > 31)
      return 1;
    /* Look for a feeding SHL (mid/high field extract). */
    if (!s1.is_lval)
    {
      int32_t v1 = irop_get_vreg(s1);
      if (v1 >= 0)
      {
        int d2 = tcc_ir_find_defining_instruction(ir, v1, d);
        if (d2 >= 0)
        {
          IRQuadCompact *dq2 = &ir->compact_instructions[d2];
          IROperand s2b = tcc_ir_op_get_src2(ir, dq2);
          if (dq2->op == TCCIR_OP_SHL && irop_is_immediate(s2b) && !irop_is_sym(s2b) &&
              tcc_ir_op_dest_btype(ir, dq2) == IROP_BTYPE_INT32)
          {
            int a = (int)irop_get_imm64_ex(ir, s2b);
            if (a >= 0 && a <= s)
            {
              int width = 32 - s;
              uint32_t m = (width >= 32) ? 0xffffffffu : ((1u << width) - 1u);
              *base = tcc_ir_op_get_src1(ir, dq2);
              *mask = m << (s - a);
              *shift = s - a;
              return 1;
            }
          }
        }
      }
    }
    *base = s1;
    *mask = 0xffffffffu << s;
    *shift = s;
    return 1;
  }
  return 1; /* unrecognised: whole-word */
}

/* Is instruction k a pure bitfield-extract feeder (safe to sit between fused
 * compare units / safe to NOP)? */
static int cmpf_is_extract_op(TccIrOp op)
{
  return op == TCCIR_OP_AND || op == TCCIR_OP_SHL || op == TCCIR_OP_SHR ||
         op == TCCIR_OP_NOP || op == TCCIR_OP_ASSIGN;
}

int tcc_ir_opt_cmp_field_fuse(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  int changes = 0;

  for (int i = 0; i + 1 < n; i++)
  {
    IRQuadCompact *cq = &ir->compact_instructions[i];
    if (cq->op != TCCIR_OP_CMP)
      continue;
    IRQuadCompact *jq = &ir->compact_instructions[i + 1];
    if (jq->op != TCCIR_OP_JUMPIF)
      continue;
    if (!tcc_ir_op_src1_is_imm(ir, jq) || (int)tcc_ir_op_src1_imm(ir, jq) != TOK_NE)
      continue;
    int target = tcc_ir_op_dest_u_imm32(ir, jq);

    /* Trace the first unit's two sides to their base words + field masks. */
    IROperand baseA, baseB;
    uint32_t mA, mB;
    int shA, shB;
    cmpf_trace(ir, tcc_ir_op_get_src1(ir, cq), i, &baseA, &mA, &shA);
    cmpf_trace(ir, tcc_ir_op_get_src2(ir, cq), i, &baseB, &mB, &shB);
    if (mA != mB || shA != shB || mA == 0)
      continue; /* asymmetric extract — not a clean field compare */

    /* Walk forward collecting further units with the same bases + target. */
    uint32_t union_mask = mA;
    int last_cmp = i, last_jmp = i + 1;
    int units = 1;
    int scan = i + 2;
    while (scan + 1 < n)
    {
      /* Skip extract feeders between units; bail on anything else / labels. */
      int k = scan;
      while (k < n && ir->compact_instructions[k].op != TCCIR_OP_CMP)
      {
        if (ir->compact_instructions[k].is_jump_target)
          break;
        if (!cmpf_is_extract_op(ir->compact_instructions[k].op))
          break;
        k++;
      }
      if (k + 1 >= n || ir->compact_instructions[k].op != TCCIR_OP_CMP)
        break;
      if (ir->compact_instructions[k].is_jump_target)
        break;
      IRQuadCompact *ck = &ir->compact_instructions[k];
      IRQuadCompact *jk = &ir->compact_instructions[k + 1];
      if (jk->op != TCCIR_OP_JUMPIF || ck->is_jump_target || jk->is_jump_target)
        break;
      if (!tcc_ir_op_src1_is_imm(ir, jk) || (int)tcc_ir_op_src1_imm(ir, jk) != TOK_NE)
        break;
      if (tcc_ir_op_dest_u_imm32(ir, jk) != target)
        break;
      IROperand bA, bB;
      uint32_t kmA, kmB;
      int kshA, kshB;
      cmpf_trace(ir, tcc_ir_op_get_src1(ir, ck), k, &bA, &kmA, &kshA);
      cmpf_trace(ir, tcc_ir_op_get_src2(ir, ck), k, &bB, &kmB, &kshB);
      if (kmA != kmB || kshA != kshB || kmA == 0)
        break;
      if (!cmpf_same_base(ir, bA, baseA) || !cmpf_same_base(ir, bB, baseB))
        break;
      union_mask |= kmA;
      last_cmp = k;
      last_jmp = k + 1;
      units++;
      scan = k + 2;
    }

    if (units < 2)
      continue;

    /* Need two free slots immediately before last_cmp for XOR (+ AND). */
    int need_and = (union_mask != 0xffffffffu);
    int xor_slot = last_cmp - (need_and ? 2 : 1);
    if (xor_slot <= i) /* must stay within the fused span */
      continue;

    /* JUMPIF/CMP own only 2 pool slots while XOR and AND need 3; allocate fresh
     * pool slots up front so we never overwrite the adjacent instruction's ops. */
    int slots_needed = need_and ? 6 : 3;
    tcc_ir_pool_ensure(ir, slots_needed);
    if (ir->iroperand_pool_count + slots_needed > ir->iroperand_pool_capacity)
      continue;

    int32_t tx = tcc_ir_get_vreg_temp(ir);
    IROperand txv = irop_make_vreg(tx, IROP_BTYPE_INT32);

    uint32_t xor_base = ir->iroperand_pool_count;
    tcc_ir_pool_add(ir, txv);
    tcc_ir_pool_add(ir, baseA);
    tcc_ir_pool_add(ir, baseB);

    uint32_t and_base = 0;
    IROperand cmp_lhs = txv;
    if (need_and)
    {
      int32_t tm = tcc_ir_get_vreg_temp(ir);
      IROperand tmv = irop_make_vreg(tm, IROP_BTYPE_INT32);
      and_base = ir->iroperand_pool_count;
      tcc_ir_pool_add(ir, tmv);
      tcc_ir_pool_add(ir, txv);
      tcc_ir_pool_add(ir, irop_make_imm32(-1, (int32_t)union_mask, IROP_BTYPE_INT32));
      cmp_lhs = tmv;
    }

    /* NOP the whole span [i .. last_cmp-1]; we rebuild into the tail slots. */
    for (int z = i; z < last_cmp; z++)
      ir->compact_instructions[z].op = TCCIR_OP_NOP;

    /* xor = baseA ^ baseB */
    ir->compact_instructions[xor_slot].op = TCCIR_OP_XOR;
    ir->compact_instructions[xor_slot].operand_base = xor_base;

    if (need_and)
    {
      ir->compact_instructions[xor_slot + 1].op = TCCIR_OP_AND;
      ir->compact_instructions[xor_slot + 1].operand_base = and_base;
    }

    /* last CMP -> CMP cmp_lhs, #0 ; keep the last JUMPIF (!= -> target). */
    ir->compact_instructions[last_cmp].op = TCCIR_OP_CMP;
    tcc_ir_set_src1(ir, last_cmp, cmp_lhs);
    tcc_ir_set_src2_imm32(ir, last_cmp, 0, IROP_BTYPE_INT32);

    LOG_CMPFUSE("fused %d field compares @%d..%d -> XOR&%#x at @%d (target %d)",
                units, i, last_jmp, union_mask, xor_slot, target);
    changes++;
    i = last_jmp; /* continue after the fused run */
  }

  return changes;
}
