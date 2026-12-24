/*
 *  TCC IR - stack-address sequence CSE (flat, pre-SSA)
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
#include "opt.h"
#include "opt_utils.h"



#define STACK_CSE_MAX_ENTRIES 32

typedef struct StackAddrSeq
{
  int32_t stack_offset;
  int64_t add_constant;
  int32_t result_vreg;
  int assign_idx;
  int add_idx; /* -1 when there is no ADD */
  int eliminated;
} StackAddrSeq;

int tcc_ir_opt_stack_addr_cse(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  int changes = 0;
  StackAddrSeq seqs[STACK_CSE_MAX_ENTRIES];
  int seq_count = 0;
  int i, j, k;

  if (n == 0)
    return 0;

  LOG_IR_GEN("=== STACK ADDRESS CSE START (n=%d) ===", n);

  for (i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_ASSIGN)
      continue;

    IROperand src1 = tcc_ir_op_get_src1(ir, q);
    if (irop_get_tag(src1) != IROP_TAG_STACKOFF || src1.is_lval)
      continue;

    int32_t vreg = tcc_ir_op_dest_vreg(ir, q);
    int32_t stack_off = src1.u.imm32;
    int64_t add_const = 0;
    int add_idx = -1;
    int32_t final_vreg = vreg;

    if (i + 1 < n)
    {
      IRQuadCompact *qnext = &ir->compact_instructions[i + 1];
      if (qnext->op == TCCIR_OP_ADD)
      {
        int32_t nd_vr = tcc_ir_op_dest_vreg(ir, qnext);
        int32_t ns1_vr = tcc_ir_op_src1_vreg(ir, qnext);

        if (nd_vr == vreg && ns1_vr == vreg && tcc_ir_op_src2_is_imm(ir, qnext))
        {
          add_const = tcc_ir_op_src2_imm(ir, qnext);
          add_idx = i + 1;
          final_vreg = nd_vr;
        }
      }
    }

    /* Bare stack-address ASSIGNs feed too many unrelated uses to merge safely. */
    if (add_idx < 0)
      continue;

    if (seq_count < STACK_CSE_MAX_ENTRIES)
    {
      seqs[seq_count].stack_offset = stack_off;
      seqs[seq_count].add_constant = add_const;
      seqs[seq_count].result_vreg = final_vreg;
      seqs[seq_count].assign_idx = i;
      seqs[seq_count].add_idx = add_idx;
      seqs[seq_count].eliminated = 0;
      seq_count++;
    }
  }

  /* Folding the pair lets the backend emit one ADD Rd, SP, #combined. */
  for (i = 0; i < seq_count; i++)
  {
    IRQuadCompact *q_assign = &ir->compact_instructions[seqs[i].assign_idx];
    IRQuadCompact *q_add = &ir->compact_instructions[seqs[i].add_idx];
    IROperand src1 = tcc_ir_op_get_src1(ir, q_assign);
    int32_t combined = seqs[i].stack_offset + (int32_t)seqs[i].add_constant;

    IROperand new_src = src1;
    new_src.u.imm32 = combined;
    tcc_ir_op_set_src1(ir, q_assign, new_src);

    q_add->op = TCCIR_OP_NOP;
    seqs[i].stack_offset = combined;
    seqs[i].add_constant = 0;
    seqs[i].add_idx = -1;
    changes++;

    LOG_IR_GEN("  FOLD: ASSIGN StackLoc[%d] + ADD #%lld → ASSIGN StackLoc[%d] at idx %d", (int)src1.u.imm32,
               (long long)seqs[i].add_constant, combined, seqs[i].assign_idx);
  }

  if (seq_count < 2)
  {
    LOG_IR_GEN("=== STACK ADDRESS CSE END: %d folds, fewer than 2 sequences ===", changes);
    return changes;
  }

  /* Bail out of cross-instruction CSE if control flow cannot be bounded by
   * direct JUMP/JUMPIF/SWITCH_TABLE targets. */
  const unsigned feat = ir_opt_fn_features(ir);
  if ((feat & IR_FN_IJUMP) || ir->func_has_asm_goto)
  {
    LOG_IR_GEN("=== STACK ADDRESS CSE END: %d folds (indirect/asm goto) ===", changes);
    return changes;
  }

  /* Compute jump-target bitmap so we only CSE pairs in the same basic block. */
  uint8_t *is_target = tcc_mallocz((size_t)(n + 7) / 8);
  for (i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF)
    {
      int t = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_dest(ir, q));
      if (t >= 0 && t < n)
        is_target[t >> 3] |= (uint8_t)(1u << (t & 7));
    }
    else if (q->op == TCCIR_OP_SWITCH_TABLE)
    {
      int id = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q));
      if (id >= 0 && id < ir->num_switch_tables)
      {
        const TCCIRSwitchTable *tbl = &ir->switch_tables[id];
        if (tbl->default_target >= 0 && tbl->default_target < n)
          is_target[tbl->default_target >> 3] |= (uint8_t)(1u << (tbl->default_target & 7));
        for (k = 0; k < tbl->num_entries; k++)
          if (tbl->targets[k] >= 0 && tbl->targets[k] < n)
            is_target[tbl->targets[k] >> 3] |= (uint8_t)(1u << (tbl->targets[k] & 7));
      }
    }
  }

  for (i = 0; i < seq_count; i++)
  {
    if (seqs[i].eliminated)
      continue;

    int32_t new_vr = seqs[i].result_vreg;
    if (new_vr < 0)
      continue;
    /* Only CSE when the earlier vreg has no other def/LEA/postinc update anywhere
     * in the function (covers loop back-edges and later redefinitions). */
    int new_other_def = 0;
    for (k = 0; k < n; k++)
    {
      if (k == seqs[i].assign_idx || k == seqs[i].add_idx)
        continue;
      IRQuadCompact *qk = &ir->compact_instructions[k];
      if (qk->op == TCCIR_OP_NOP)
        continue;
      if (qk->op == TCCIR_OP_SET_CHAIN || qk->op == TCCIR_OP_INIT_CHAIN_SLOT)
      {
        if (TCCIR_DECODE_VREG_TYPE(new_vr) == TCCIR_VREG_TYPE_VAR ||
            TCCIR_DECODE_VREG_TYPE(new_vr) == TCCIR_VREG_TYPE_PARAM)
        {
          new_other_def = 1;
          break;
        }
      }
      if (irop_config[qk->op].has_dest && tcc_ir_op_dest_vreg(ir, qk) == new_vr)
      {
        new_other_def = 1;
        break;
      }
      if (qk->op == TCCIR_OP_LEA && irop_config[qk->op].has_src1 &&
          irop_get_vreg(tcc_ir_op_get_src1(ir, qk)) == new_vr)
      {
        new_other_def = 1;
        break;
      }
      if (ir_op_has(qk->op, IR_HZ_UPDATES_SRC) && irop_config[qk->op].has_src1 &&
          irop_get_vreg(tcc_ir_op_get_src1(ir, qk)) == new_vr)
      {
        new_other_def = 1;
        break;
      }
    }
    if (new_other_def)
      continue;

    for (j = i + 1; j < seq_count; j++)
    {
      if (seqs[j].eliminated)
        continue;
      if (seqs[i].stack_offset != seqs[j].stack_offset)
        continue;
      if (seqs[i].add_constant != seqs[j].add_constant)
        continue;

      int32_t old_vr = seqs[j].result_vreg;
      if (old_vr < 0 || old_vr == new_vr)
        continue;

      /* Require same basic block: no block-ending op in [first, second) and
       * no jump target in (first, second]. */
      int first_start = seqs[i].assign_idx;
      int second_start = seqs[j].assign_idx;
      int same_bb = 1;
      for (k = first_start + 1; k <= second_start; k++)
      {
        if (is_target[k >> 3] & (uint8_t)(1u << (k & 7)))
        {
          same_bb = 0;
          break;
        }
      }
      if (same_bb)
      {
        for (k = first_start; k < second_start; k++)
        {
          IRQuadCompact *qk = &ir->compact_instructions[k];
          if (qk->op == TCCIR_OP_NOP)
            continue;
          if (ir_op_has(qk->op, IROP_ENDS_BLOCK | IR_HZ_RETURN | IR_HZ_NONLOCAL))
          {
            same_bb = 0;
            break;
          }
        }
      }
      if (!same_bb)
        continue;

      /* Require the duplicate vreg to have no other definition anywhere in the
       * function before rewriting all its uses globally. */
      int old_other_def = 0;
      for (k = 0; k < n; k++)
      {
        if (k == seqs[j].assign_idx || k == seqs[j].add_idx)
          continue;
        IRQuadCompact *qk = &ir->compact_instructions[k];
        if (qk->op == TCCIR_OP_NOP)
          continue;
        if (irop_config[qk->op].has_dest && tcc_ir_op_dest_vreg(ir, qk) == old_vr)
        {
          old_other_def = 1;
          break;
        }
        if (qk->op == TCCIR_OP_LEA && irop_config[qk->op].has_src1 &&
            irop_get_vreg(tcc_ir_op_get_src1(ir, qk)) == old_vr)
        {
          old_other_def = 1;
          break;
        }
        if (ir_op_has(qk->op, IR_HZ_UPDATES_SRC) && irop_config[qk->op].has_src1 &&
            irop_get_vreg(tcc_ir_op_get_src1(ir, qk)) == old_vr)
        {
          old_other_def = 1;
          break;
        }
      }
      if (old_other_def)
        continue;

      LOG_IR_GEN("  CSE: seq[%d] (off=%d +%lld vreg=%d idx=%d/%d) duplicates seq[%d]", j, seqs[j].stack_offset,
                 (long long)seqs[j].add_constant, seqs[j].result_vreg, seqs[j].assign_idx, seqs[j].add_idx, i);

      ir->compact_instructions[seqs[j].assign_idx].op = TCCIR_OP_NOP;
      if (seqs[j].add_idx >= 0)
        ir->compact_instructions[seqs[j].add_idx].op = TCCIR_OP_NOP;

      /* Rewrite src1/src2 only — never dest — to avoid redirecting writes. */
      for (k = 0; k < n; k++)
      {
        IRQuadCompact *qk = &ir->compact_instructions[k];
        if (qk->op == TCCIR_OP_NOP)
          continue;

        if (irop_config[qk->op].has_src1)
        {
          IROperand s1 = tcc_ir_op_get_src1(ir, qk);
          if (irop_get_vreg(s1) == old_vr)
          {
            IROperand rep = s1;
            irop_set_vreg(&rep, new_vr);
            tcc_ir_op_set_src1(ir, qk, rep);
          }
        }
        if (irop_config[qk->op].has_src2)
        {
          IROperand s2 = tcc_ir_op_get_src2(ir, qk);
          if (irop_get_vreg(s2) == old_vr)
          {
            IROperand rep = s2;
            irop_set_vreg(&rep, new_vr);
            tcc_ir_op_set_src2(ir, qk, rep);
          }
        }
      }

      seqs[j].eliminated = 1;
      changes++;
    }
  }

  tcc_free(is_target);
  LOG_IR_GEN("=== STACK ADDRESS CSE END: %d replacements ===", changes);

  return changes;
}
