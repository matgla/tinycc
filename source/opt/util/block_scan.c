/*
 *  TCC IR - Block-boundary and NOP-skip scans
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
#include "opt_utils.h"

static uint32_t fn_features_scan(const TCCIRState *ir)
{
  const int n = ir->next_instruction_index;
  uint32_t f = 0;
  for (int i = 0; i < n; i++)
  {
    const IRQuadCompact *q = &ir->compact_instructions[i];
    switch (q->op)
    {
    case TCCIR_OP_IJUMP: f |= IR_FN_IJUMP; break;
    case TCCIR_OP_SETJMP: f |= IR_FN_SETJMP; break;
    case TCCIR_OP_LONGJMP: f |= IR_FN_LONGJMP; break;
    case TCCIR_OP_NL_SETJMP: f |= IR_FN_NL_SETJMP; break;
    case TCCIR_OP_NL_LONGJMP: f |= IR_FN_NL_LONGJMP; break;
    case TCCIR_OP_INLINE_ASM: f |= IR_FN_INLINE_ASM; break;
    case TCCIR_OP_ASM_INPUT:
    case TCCIR_OP_ASM_OUTPUT: f |= IR_FN_ASM_OPERAND; break;
    case TCCIR_OP_SET_CHAIN: f |= IR_FN_SET_CHAIN; break;
    case TCCIR_OP_INIT_CHAIN_SLOT: f |= IR_FN_INIT_CHAIN_SLOT; break;
    case TCCIR_OP_SWITCH_TABLE: f |= IR_FN_SWITCH_TABLE; break;
    case TCCIR_OP_SWITCH_LOAD: f |= IR_FN_SWITCH_LOAD; break;
    case TCCIR_OP_VLA_ALLOC: f |= IR_FN_VLA_ALLOC; break;
    case TCCIR_OP_FUNCCALLVAL:
    case TCCIR_OP_FUNCCALLVOID: f |= IR_FN_CALL; break;
    case TCCIR_OP_JUMP:
    case TCCIR_OP_JUMPIF: f |= IR_FN_JUMP; break;
    default: break;
    }
    if (ir_op_has(q->op, IROP_A_MAY_BRANCH))
      f |= IR_FN_MAY_BRANCH;
    if (q->is_jump_target && i > 0)
      f |= IR_FN_INNER_TARGET;
  }
  return f;
}

uint32_t ir_opt_fn_features(TCCIRState *ir)
{
  if (ir->opt_generation && ir->fn_features_gen == ir->opt_generation)
    return ir->fn_features;
  ir->fn_features = fn_features_scan(ir);
  ir->fn_features_gen = ir->opt_generation;
  return ir->fn_features;
}

uint8_t *ir_opt_build_merge_bitmap(TCCIRState *ir, int n)
{
  uint8_t *is_merge = tcc_mallocz((n + 7) / 8);
  int *pred_count = tcc_mallocz(n * sizeof(int));

  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF)
    {
      int target = (int)tcc_ir_op_dest_u_imm32(ir, q);
      if (target >= 0 && target < n)
      {
        pred_count[target]++;
        if (i > target)
          is_merge[target / 8] |= (1 << (target % 8));
      }
    }
    else if (q->op == TCCIR_OP_SWITCH_TABLE)
    {
      int table_id = (int)tcc_ir_op_src2_imm(ir, q);
      if (table_id >= 0 && table_id < ir->num_switch_tables)
      {
        TCCIRSwitchTable *table = &ir->switch_tables[table_id];
        for (int j = 0; j < table->num_entries; j++)
        {
          int target = table->targets[j];
          if (target >= 0 && target < n)
            pred_count[target]++;
        }
        if (table->default_target >= 0 && table->default_target < n)
          pred_count[table->default_target]++;
      }
    }
    else if (q->op == TCCIR_OP_INLINE_ASM)
    {
      /* An asm goto's labels are edges out of the asm, which also falls through. */
      for (int k = 0, target; (target = tcc_ir_asm_goto_target(ir, q, k)) >= 0; k++)
        if (target < n)
        {
          pred_count[target]++;
          if (i >= target)
            is_merge[target / 8] |= (1 << (target % 8));
        }
    }
    /* NOP falls through: count that edge or a merge behind DCE-left NOP padding is missed */
    if (i + 1 < n && q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_RETURNVALUE &&
        q->op != TCCIR_OP_RETURNVOID && q->op != TCCIR_OP_SWITCH_TABLE)
    {
      pred_count[i + 1]++;
    }
  }

  /* A computed goto (&&label) enters at a label that no JUMP/JUMPIF names:
   * the label is a merge even when its only other predecessor is an IJUMP,
   * and on the IJUMP path the values before the label were never computed.
   * The IR layer does not record which labels had their address taken, so
   * every label of such a function is one (cfg.c starts a block at each
   * label position the same way). */
  if (ir->func_has_label_addr)
  {
    for (int k = 0; k < ir->label_count; k++)
    {
      int p = ir->label_pos[IR_LABEL_WORDS * k + 1];
      if (p >= 0 && p < n)
        is_merge[p / 8] |= (1 << (p % 8));
    }
  }

  for (int i = 0; i < n; i++)
  {
    if (pred_count[i] > 1)
      is_merge[i / 8] |= (1 << (i % 8));
  }

  tcc_free(pred_count);
  return is_merge;
}

uint8_t *ir_opt_build_entry_map(TCCIRState *ir, int *out_indirect, uint8_t **out_multi)
{
  int n = ir->next_instruction_index;
  size_t bytes = (size_t)(n + 7) / 8;
  uint8_t *entry = tcc_mallocz(out_multi ? bytes * 2 : bytes);
  uint8_t *multi = out_multi ? entry + bytes : NULL;
  int indirect = 0;

  for (int j = 0; j < n; j++)
  {
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (q->op == TCCIR_OP_IJUMP || q->op == TCCIR_OP_SWITCH_TABLE)
    {
      indirect = 1;
      continue;
    }
    if (q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (irop_is_none(d))
      continue;
    int t = (int)d.u.imm32;
    if (t >= 0 && t < n)
    {
      uint8_t bit = (uint8_t)(1 << (t % 8));
      if (multi && (entry[t / 8] & bit))
        multi[t / 8] |= bit;
      entry[t / 8] |= bit;
    }
  }

  if (indirect)
    for (int j = 0; j < n; j++)
      if (ir->compact_instructions[j].is_jump_target)
        entry[j / 8] |= (uint8_t)(1 << (j % 8));

  if (out_indirect)
    *out_indirect = indirect;
  if (out_multi)
    *out_multi = multi;
  return entry;
}

void ir_opt_mark_block_starts(TCCIRState *ir, int *block_start_seen, int gen, int n)
{
  block_start_seen[0] = gen;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF)
    {
      const int tgt = (int)tcc_ir_op_dest_imm(ir, q);
      if (tgt >= 0 && tgt < n)
        block_start_seen[tgt] = gen;
    }
    else if (q->op == TCCIR_OP_SWITCH_TABLE)
    {
      int table_id = (int)tcc_ir_op_src2_imm(ir, q);
      if (table_id >= 0 && table_id < ir->num_switch_tables)
      {
        TCCIRSwitchTable *table = &ir->switch_tables[table_id];
        for (int j = 0; j < table->num_entries; j++)
        {
          int tgt = table->targets[j];
          if (tgt >= 0 && tgt < n)
            block_start_seen[tgt] = gen;
        }
        if (table->default_target >= 0 && table->default_target < n)
          block_start_seen[table->default_target] = gen;
      }
    }
    else if (q->op == TCCIR_OP_INLINE_ASM)
    {
      for (int k = 0, tgt; (tgt = tcc_ir_asm_goto_target(ir, q, k)) >= 0; k++)
        if (tgt < n)
          block_start_seen[tgt] = gen;
    }
  }
}

uint8_t *ir_opt_build_block_starts_bitmap(TCCIRState *ir, int n)
{
  uint8_t *bs = tcc_mallocz((n + 7) / 8);
  bs[0] |= 1;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF)
    {
      const int tgt = (int)tcc_ir_op_dest_imm(ir, q);
      if (tgt >= 0 && tgt < n)
        bs[tgt / 8] |= (1 << (tgt % 8));
      if (i + 1 < n)
        bs[(i + 1) / 8] |= (1 << ((i + 1) % 8));
    }
    else if (q->op == TCCIR_OP_SWITCH_TABLE)
    {
      int table_id = (int)tcc_ir_op_src2_imm(ir, q);
      if (table_id >= 0 && table_id < ir->num_switch_tables)
      {
        TCCIRSwitchTable *table = &ir->switch_tables[table_id];
        for (int j = 0; j < table->num_entries; j++)
        {
          int tgt = table->targets[j];
          if (tgt >= 0 && tgt < n)
            bs[tgt / 8] |= (1 << (tgt % 8));
        }
        if (table->default_target >= 0 && table->default_target < n)
          bs[table->default_target / 8] |= (1 << (table->default_target % 8));
      }
    }
    else if (q->op == TCCIR_OP_INLINE_ASM && tcc_ir_asm_goto_target(ir, q, 0) >= 0)
    {
      for (int k = 0, tgt; (tgt = tcc_ir_asm_goto_target(ir, q, k)) >= 0; k++)
        if (tgt < n)
          bs[tgt / 8] |= (1 << (tgt % 8));
      if (i + 1 < n)
        bs[(i + 1) / 8] |= (1 << ((i + 1) % 8));
    }
  }
  return bs;
}

int ir_opt_next_non_nop(TCCIRState *ir, int start)
{
  int n = ir->next_instruction_index;
  for (int i = start; i < n; ++i)
  {
    if (ir->compact_instructions[i].op != TCCIR_OP_NOP)
      return i;
  }
  return -1;
}

int ir_skip_nops_forward(TCCIRState *ir, int start, int n)
{
  if (start < 0) return n; /* unresolved target: report not-found */
  for (int j = start; j < n; j++)
    if (ir->compact_instructions[j].op != TCCIR_OP_NOP)
      return j;
  return n;
}

/* The instruction that reads the flags the compare (or flag-setting call) at
 * `set_idx` sets, or -1 when no fold may remove that instruction.  NOPs are
 * skipped: they neither set nor read flags.  -1 when the reader is a jump target
 * -- a branch lands there, so this compare is not what set its flags -- or when a
 * SECOND consecutive reader follows: a fold that rewrites or deletes the first one
 * leaves that reader looking at the flags of whatever compare came before, which
 * is a different answer.  `j && (a * 0)` is the shape: TEST_ZERO j; ...;
 * CMP #0; SETIF t1; SETIF t2, and folding the CMP while rewriting only t1 makes
 * t2 read the TEST_ZERO's flags. */
int ir_opt_flag_consumer(TCCIRState *ir, int set_idx)
{
  int j = ir_opt_next_non_nop(ir, set_idx + 1);
  if (j < 0)
    return -1;
  IRQuadCompact *use = &ir->compact_instructions[j];
  if (use->is_jump_target)
    return -1;
  if (use->op != TCCIR_OP_SETIF && use->op != TCCIR_OP_SELECT && use->op != TCCIR_OP_JUMPIF)
    return -1;

  int k = ir_opt_next_non_nop(ir, j + 1);
  if (k >= 0)
  {
    TccIrOp next = ir->compact_instructions[k].op;
    if (next == TCCIR_OP_SETIF || next == TCCIR_OP_SELECT || next == TCCIR_OP_JUMPIF)
      return -1;
  }
  return j;
}

int ir_has_other_jump_to_fast(TCCIRState *ir, const int *jt_cnt,
                              int target, int exclude_idx)
{
  int n = ir->next_instruction_index;
  if (target < 0 || target >= n) return 0;
  int total = jt_cnt[target];
  if (total == 0) return 0;
  if (exclude_idx >= 0 && exclude_idx < n) {
    IRQuadCompact *q = &ir->compact_instructions[exclude_idx];
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) {
      if ((int)tcc_ir_op_dest_imm(ir, q) == target) total--;
    }
  }
  return total > 0;
}

void ir_opt_reach_mark(IrReachWorklist *w, int idx)
{
  if (idx >= 0 && idx < w->n && !(w->bits[idx / 8] & (1 << (idx % 8))))
  {
    w->bits[idx / 8] |= (1 << (idx % 8));
    w->wl[w->tail++] = idx;
  }
}

void ir_opt_reach_push(IrReachList *w, int idx)
{
  if (idx >= 0 && idx < w->n && !w->seen[idx])
  {
    w->seen[idx] = 1;
    w->list[w->top++] = idx;
  }
}

void ir_opt_nop_body(TCCIRState *ir, int n)
{
  for (int i = 0; i < n; i++)
  {
    ir->compact_instructions[i].op = TCCIR_OP_NOP;
    ir->compact_instructions[i].is_jump_target = 0;
  }
}

void ir_opt_set_self_jump0(TCCIRState *ir)
{
  ir->compact_instructions[0].op = TCCIR_OP_JUMP;
  ir->compact_instructions[0].is_jump_target = 1;
  IROperand self = irop_make_imm32(-1, 0, IROP_BTYPE_INT32);
  tcc_ir_set_dest(ir, 0, self);
  tcc_ir_set_src1_none(ir, 0);
  tcc_ir_set_src2_none(ir, 0);
}

void ir_opt_reset_body_regs(TCCIRState *ir)
{
  ir->ls.dirty_registers = 0;
  ir->ls.dirty_float_registers = 0;
  if (ir->ls.live_regs_by_instruction && ir->ls.live_regs_by_instruction_size > 0)
    memset(ir->ls.live_regs_by_instruction, 0,
           ir->ls.live_regs_by_instruction_size * sizeof(ir->ls.live_regs_by_instruction[0]));
  ir->leaffunc = 1;
}
