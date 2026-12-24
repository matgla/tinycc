/*
 *  TCC IR - unrolling between rounds of early SSA (ssa:early_unroll)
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
#include "opt_loop_utils.h"
#include "opt_utils.h"

/* Where instruction t goes when [l, b) and [b, end) trade places. */
static int swapped_index(int t, int l, int b, int end)
{
  if (t < l || t >= end)
    return t;
  return t < b ? t + (end - b) : t - (b - l);
}

/* How often a loop goes round whose test `CMP v, #limit` at CMP is entered with
 * a constant v, stepped by a constant in [l, b); -1 when that is not known. */
static int64_t for_loop_trips(TCCIRState *ir, int cmp, int l, int b)
{
  IRQuadCompact *cq = &ir->compact_instructions[cmp];
  if (cq->op != TCCIR_OP_CMP || !tcc_ir_op_src2_is_imm(ir, cq))
    return -1;
  const int32_t v = tcc_ir_op_src1_vreg(ir, cq);
  int64_t step = 0;
  for (int k = l; k < b; k++)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && v >= 0 && tcc_ir_op_dest_vreg(ir, q) == v &&
        tcc_ir_op_src1_vreg(ir, q) == v && tcc_ir_op_src2_is_imm(ir, q))
      step = q->op == TCCIR_OP_ADD ? tcc_ir_op_src2_imm(ir, q) : -tcc_ir_op_src2_imm(ir, q);
  }
  if (!step)
    return -1;
  for (int k = cmp - 1; k >= 0; k--)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (ir_op_has(q->op, IR_HZ_BRANCH | IROP_A_NO_FALLTHROUGH))
      return -1;
    if (!irop_config[q->op].has_dest || tcc_ir_op_dest_vreg(ir, q) != v)
      continue;
    if (q->op != TCCIR_OP_ASSIGN || !tcc_ir_op_src1_is_imm(ir, q))
      return -1;
    return (tcc_ir_op_src2_imm(ir, cq) - tcc_ir_op_src1_imm(ir, q)) / step;
  }
  return -1;
}

/* Whether the unroller may take a loop of so many trips with the body [b, e]:
 * straight or forward-branching code of a size its budget allows. */
static int for_loop_may_unroll(TCCIRState *ir, int64_t trips, int b, int e)
{
  int real = 0;
  if (trips < 1 || trips > UNROLL_MAX_TRIP_COUNT)
    return 0;
  for (int k = b; k < e; k++)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (ir_op_has(q->op, IR_HZ_CALL | IR_HZ_CALL_PARAM | IR_HZ_RETURN | IR_HZ_ASM | IR_HZ_VLA | IR_HZ_TRAP) ||
        ((q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) && (int)tcc_ir_op_dest_imm(ir, q) <= k &&
         (int)tcc_ir_op_dest_imm(ir, q) >= b))
      return 0;
    real++;
  }
  return trips * real <= UNROLL_MAX_RAW_MEM_INSNS;
}

/* Exchange the adjacent blocks [l, b) and [b, end) and follow them with every jump. */
static void swap_blocks(TCCIRState *ir, int l, int b, int end)
{
  const int n = ir->next_instruction_index, nfirst = b - l, nsecond = end - b;
  IRQuadCompact *first = tcc_malloc(sizeof(IRQuadCompact) * nfirst);
  memcpy(first, &ir->compact_instructions[l], sizeof(IRQuadCompact) * nfirst);
  memmove(&ir->compact_instructions[l], &ir->compact_instructions[b], sizeof(IRQuadCompact) * nsecond);
  memcpy(&ir->compact_instructions[l + nsecond], first, sizeof(IRQuadCompact) * nfirst);
  tcc_free(first);
  for (int k = 0; k < n; k++)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF)
      continue;
    const int t = (int)tcc_ir_op_dest_imm(ir, q), t2 = swapped_index(t, l, b, end);
    if (t2 != t)
      tcc_ir_op_set_dest(ir, q, irop_make_imm32(-1, t2, IROP_BTYPE_INT32));
  }
  for (int s = 0; s < ir->num_switch_tables; s++)
  {
    TCCIRSwitchTable *tbl = &ir->switch_tables[s];
    tbl->default_target = swapped_index(tbl->default_target, l, b, end);
    for (int k = 0; k < tbl->num_entries; k++)
      tbl->targets[k] = swapped_index(tbl->targets[k], l, b, end);
  }
  tcc_ir_frame_scope_widen(ir, l, end - 1);
}

/* Whether the mid-exit unroller may have a body [b, e) the ordinary one
 * declined.  A straight body was declined for its size, a budget the mid-exit
 * unroller does not share: worth it in a loop no other loop repeats, whose
 * copies pay for themselves by the branch and test each loses.  In a nest it
 * must fold: that size counts the loads of a local array, which do in every
 * copy when the array never changes. */
static int body_may_midexit(TCCIRState *ir, int b, int e)
{
  int nested = 0;
  for (int k = e + 1; k < ir->next_instruction_index && !nested; k++)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    nested = (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) && (int)tcc_ir_op_dest_imm(ir, q) < b;
  }
  if (!nested)
    return 1;
  for (int k = b; k < e; k++)
    if (ir->compact_instructions[k].op == TCCIR_OP_JUMP || ir->compact_instructions[k].op == TCCIR_OP_JUMPIF)
      return 1;
  for (int k = b; k < e; k++)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op != TCCIR_OP_ADD)
      continue;
    const IROperand s[2] = {tcc_ir_op_get_src1(ir, q), tcc_ir_op_get_src2(ir, q)};
    for (int x = 0; x < 2; x++)
      if (irop_get_tag(s[x]) == IROP_TAG_STACKOFF && irop_get_vreg(s[x]) < 0 && !s[x].is_lval &&
          tcc_ir_is_const_local_table(ir, irop_get_stack_offset(s[x])))
        return 1;
  }
  return 0;
}

static int has_barrel(TCCIRState *ir, IRQuadCompact *q)
{
  return ir->barrel_shifts && q->orig_index >= 0 && q->orig_index < ir->barrel_shifts_len &&
         ir->barrel_shifts[q->orig_index];
}

/* Whether the code at t still uses the flags it is entered with. */
static int reads_flags(TCCIRState *ir, int t)
{
  while (t < ir->next_instruction_index && ir->compact_instructions[t].op == TCCIR_OP_NOP)
    t++;
  if (t >= ir->next_instruction_index)
    return 0;
  const int op = ir->compact_instructions[t].op;
  return op == TCCIR_OP_JUMPIF || op == TCCIR_OP_SETIF || op == TCCIR_OP_SELECT;
}

/* A back edge `V = #c; JUMP h` whose test at h leaves the loop for V == c falls
 * through to the exit just behind it: the end of a loop of one trip, whatever its
 * body holds.  An exit elsewhere stays: the jump there would take the place of
 * the test in the layout the later loop passes read. */
static int thread_leaving_back_edges(TCCIRState *ir)
{
  int changes = 0;
  for (int i = 1; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *j = &ir->compact_instructions[i], *cq, *jif;
    if (j->op != TCCIR_OP_JUMP || j->is_jump_target)
      continue;
    const int h = (int)tcc_ir_op_dest_imm(ir, j);
    if (h < 0 || h + 2 >= i)
      continue;
    cq = &ir->compact_instructions[h];
    jif = &ir->compact_instructions[h + 1];
    if (cq->op != TCCIR_OP_CMP || jif->op != TCCIR_OP_JUMPIF)
      continue;
    const IROperand v = tcc_ir_op_get_src1(ir, cq), lim = tcc_ir_op_get_src2(ir, cq);
    if (irop_get_vreg(v) < 0 || TCCIR_DECODE_VREG_TYPE(irop_get_vreg(v)) != TCCIR_VREG_TYPE_VAR ||
        irop_get_btype(v) != IROP_BTYPE_INT32 || irop_is_llocal(v) || irop_get_tag(lim) != IROP_TAG_IMM32 ||
        lim.is_lval || tcc_ir_operand_names_volatile_var(ir, v) || has_barrel(ir, cq))
      continue;
    /* The copies a loop's variables take at its end. */
    for (int k = i - 1; k >= 0; k--)
    {
      IRQuadCompact *q = &ir->compact_instructions[k];
      if (q->op != TCCIR_OP_NOP && q->op != TCCIR_OP_ASSIGN)
        break;
      if (q->op == TCCIR_OP_ASSIGN)
      {
        const IROperand d = tcc_ir_op_get_dest(ir, q), s = tcc_ir_op_get_src1(ir, q);
        if (!irop_dest_defines_vreg(d))
          break;
        if (irop_get_vreg(d) == irop_get_vreg(v))
        {
          if (irop_get_btype(d) != IROP_BTYPE_INT32 || irop_get_tag(s) != IROP_TAG_IMM32 || s.is_lval)
            break;
          const int taken = evaluate_compare_condition((int32_t)irop_get_imm64_ex(ir, s), (int32_t)irop_get_imm64_ex(ir, lim),
                                                       (int)tcc_ir_op_src1_imm(ir, jif));
          if (taken < 0)
            break;
          const int to = taken ? (int)tcc_ir_op_dest_imm(ir, jif) : h + 2;
          int next = i + 1;
          while (next < to && ir->compact_instructions[next].op == TCCIR_OP_NOP)
            next++;
          if (to <= i || next != to || reads_flags(ir, to))
            break;
          j->op = TCCIR_OP_NOP;
          changes++;
          break;
        }
      }
      if (q->is_jump_target)
        break;
    }
  }
  return changes;
}

static int jump_targets(TCCIRState *ir, int t)
{
  if (ir->num_switch_tables > 0)
    return 1;
  for (int k = 0; k < ir->next_instruction_index; k++)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if ((q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) && (int)tcc_ir_op_dest_imm(ir, q) == t)
      return 1;
  }
  return 0;
}

/* The front end lays a for loop out as `test; JUMP body; step; JUMP test; body;
 * JUMP step`, which the unrollers do not read.  Give each innermost loop short
 * enough to them with the step behind the body; both blocks end in a JUMP, so
 * only their order changes.  A loop they decline goes back to the layout
 * ssa:loop_rotate knows, which is why this is not try_relayout_loop. */
static int unroll_for_loops(TCCIRState *ir)
{
  int changes = 0;
  if (ir->func_has_asm_goto)
    return 0;
  for (int i = 0; i < ir->next_instruction_index; i++)
    if (ir->compact_instructions[i].op == TCCIR_OP_IJUMP)
      return 0;
  for (int i = 2; i + 2 < ir->next_instruction_index; i++)
  {
    const int n = ir->next_instruction_index;
    IRQuadCompact *u = &ir->compact_instructions[i];
    if (u->op != TCCIR_OP_JUMP || ir->compact_instructions[i - 1].op != TCCIR_OP_JUMPIF)
      continue;
    const int l = i + 1, b = (int)tcc_ir_op_dest_imm(ir, u);
    if (b <= l || b >= n)
      continue;
    /* [l, b) is the step: straight code ending in the jump back to the test. */
    int straight = 1;
    for (int k = l; k < b - 1 && straight; k++)
      straight = !ir_op_has(ir->compact_instructions[k].op, IR_HZ_BRANCH | IROP_A_NO_FALLTHROUGH);
    if (!straight || ir->compact_instructions[b - 1].op != TCCIR_OP_JUMP ||
        (int)tcc_ir_op_dest_imm(ir, &ir->compact_instructions[b - 1]) >= i)
      continue;
    /* The body reaches as far as the last jump to the step. */
    int e = -1;
    for (int k = b; k < n; k++)
    {
      IRQuadCompact *q = &ir->compact_instructions[k];
      if ((q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) && (int)tcc_ir_op_dest_imm(ir, q) == l)
        e = k;
    }
    if (e < 0 || ir->compact_instructions[e].op != TCCIR_OP_JUMP)
      continue;
    const int64_t trips = for_loop_trips(ir, i - 2, l, b);
    if (!for_loop_may_unroll(ir, trips, b, e))
      continue;
    const int end = e + 1, step = l + (end - b);
    const int midexit = !TCC_OPT(tcc_state, optimize_size) && body_may_midexit(ir, b, e);
    const int marks[2] = {ir->compact_instructions[b].is_jump_target, ir->compact_instructions[l].is_jump_target};
    swap_blocks(ir, l, b, end);
    /* Both jumps now go to the next instruction, and neither block is a join
     * unless something else goes there. */
    ir->compact_instructions[i].op = TCCIR_OP_NOP;
    ir->compact_instructions[step - 1].op = TCCIR_OP_NOP;
    ir->compact_instructions[l].is_jump_target = jump_targets(ir, l);
    ir->compact_instructions[step].is_jump_target = jump_targets(ir, step);
    int done = ssa_opt_loop_const_sim(ir) + ssa_opt_loop_unroll(ir);
    if (!done && midexit)
      done = ssa_opt_loop_unroll_midexit(ir);
    if (done || ir->next_instruction_index != n)
    {
      changes += done;
      continue;
    }
    ir->compact_instructions[i].op = TCCIR_OP_JUMP;
    ir->compact_instructions[step - 1].op = TCCIR_OP_JUMP;
    ir->compact_instructions[l].is_jump_target = marks[0];
    ir->compact_instructions[step].is_jump_target = marks[1];
    swap_blocks(ir, l, step, end);
  }
  return changes;
}

/* One unrolling step on the flat IR a round of early SSA left; inner loops only,
 * so a nest takes one step per level. */
int ssa_opt_early_unroll(TCCIRState *ir)
{
  int n = thread_leaving_back_edges(ir);
  n += ssa_opt_loop_const_sim(ir) + ssa_opt_loop_unroll(ir);
  if (ssa_opt_loop_unroll_midexit(ir))
    n += 1 + ssa_opt_loop_unroll(ir);
  return n + unroll_for_loops(ir);
}
