/*
 *  TCC IR - Loop elimination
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
#include "licm.h"
#include "opt.h"
#include "opt_du.h"
#include "opt_xform.h"
#include "opt_utils.h"
#include "opt_loop_utils.h"


/* The ASSIGN at I is the copy-through of an IV update: `T = V` ahead of
 * `V = T + step`, T read by that ADD alone.  `x = i` there is the loop's own
 * work, not part of the update. */
static int loop_is_iv_copy(TCCIRState *ir, int i, const InductionVar *ivs, int num_ivs)
{
  IRQuadCompact *q = &ir->compact_instructions[i];
  int32_t dest_vr = tcc_ir_op_dest_vreg(ir, q);
  if (q->op != TCCIR_OP_ASSIGN || tcc_ir_op_dest_is_lval(ir, q) || dest_vr < 0 ||
      TCCIR_DECODE_VREG_TYPE(dest_vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  for (int k = 0; k < num_ivs; k++)
  {
    if (i == ivs[k].def_idx - 1 && tcc_ir_op_src1_vreg(ir, q) == ivs[k].vreg &&
        tcc_ir_op_src1_vreg(ir, &ir->compact_instructions[ivs[k].def_idx]) == dest_vr)
      return tcc_ir_vreg_has_single_use(ir, dest_vr, -1);
  }
  return 0;
}

/* One trip count serves every IV only if, in execution order from the header,
 * all their updates come before the exit test or all after it: an update on
 * each side runs once more than the other. */
static int loop_updates_one_side(TCCIRState *ir, IRLoop *loop, int cmp_idx, int jmpif_idx, const InductionVar *ivs,
                                 int num_ivs)
{
  int before = 0, after = 0, tested = 0;
  int pos = loop->header_idx;
  for (int steps = loop->end_idx - loop->start_idx + 1; steps > 0; steps--)
  {
    if (pos < loop->start_idx || pos > loop->end_idx)
      break;
    IRQuadCompact *q = &ir->compact_instructions[pos];
    int next = pos + 1;
    if (pos == cmp_idx)
      tested = 1;
    for (int k = 0; k < num_ivs; k++)
    {
      if (pos == ivs[k].def_idx)
      {
        if (tested)
          after++;
        else
          before++;
      }
    }
    if (q->op == TCCIR_OP_JUMP)
      next = (int)tcc_ir_op_dest_imm(ir, q);
    else if (pos == jmpif_idx)
    {
      int target = (int)tcc_ir_op_dest_imm(ir, q);
      if (target >= loop->start_idx && target <= loop->end_idx)
        next = target;
    }
    pos = next;
    if (pos == loop->header_idx)
      return before + after == num_ivs && (!before || !after);
  }
  return 0;
}

/* Does the code fall from the emptied loop region straight to EXIT_TARGET? */
static int loop_falls_to_exit(TCCIRState *ir, const IRLoop *loop, int exit_target)
{
  int n = ir->next_instruction_index;
  int ft = loop->end_idx + 1;
  while (ft < n && ir->compact_instructions[ft].op == TCCIR_OP_NOP)
    ft++;
  int et = exit_target;
  while (et < n && ir->compact_instructions[et].op == TCCIR_OP_NOP)
    et++;
  return ft == et;
}

static void loop_write_exit_jump(TCCIRState *ir, int pos, int exit_target)
{
  IROperand exit_dest = irop_make_imm32(-1, exit_target, IROP_BTYPE_INT32);
  write_instr_at_nop(ir, pos, TCCIR_OP_JUMP, exit_dest, (IROperand){0}, (IROperand){0});
  if (exit_target >= 0 && exit_target < ir->next_instruction_index)
    ir->compact_instructions[exit_target].is_jump_target = 1;
}

/* The closed form `limit * step` holds only where the loop is entered with a
 * positive trip count: behind `CMP iv, limit; JUMPIF >= past-the-loop`, with
 * LIMIT not written between that test and the loop. */
static int loop_guarded_by_own_test(TCCIRState *ir, IRLoop *loop, const InductionVar *iv, IROperand limit_op)
{
  int32_t limit_vr = irop_get_vreg(limit_op);
  if (limit_vr < 0 || limit_op.is_lval || irop_is_sym(limit_op) || limit_op.is_complex ||
      tcc_ir_vreg_flag_addrtaken_get(ir, limit_vr))
    return 0;
  for (int g = iv->init_idx + 1; g + 1 < loop->start_idx; g++)
  {
    IRQuadCompact *gq = &ir->compact_instructions[g];
    IRQuadCompact *gjq = &ir->compact_instructions[g + 1];
    if (gq->op != TCCIR_OP_CMP || gjq->op != TCCIR_OP_JUMPIF || tcc_ir_barrel_shift_at(ir, gq))
      continue;
    IROperand gsrc1 = tcc_ir_op_get_src1(ir, gq);
    IROperand gsrc2 = tcc_ir_op_get_src2(ir, gq);
    if (irop_get_vreg(gsrc1) != iv->vreg || gsrc1.is_lval || gsrc2.is_lval || irop_is_sym(gsrc2) ||
        gsrc2.is_complex || irop_get_vreg(gsrc2) != limit_vr || (int)tcc_ir_op_src1_imm(ir, gjq) != TOK_GE ||
        (int)tcc_ir_op_dest_imm(ir, gjq) <= loop->end_idx)
      continue;
    for (int j = g + 2; j < loop->start_idx; j++)
    {
      IRQuadCompact *q = &ir->compact_instructions[j];
      if (q->op != TCCIR_OP_NOP && irop_config[q->op].has_dest && !tcc_ir_op_dest_is_lval(ir, q) &&
          tcc_ir_op_dest_vreg(ir, q) == limit_vr)
        return 0;
    }
    return 1;
  }
  return 0;
}

int try_eliminate_loop_symbolic(TCCIRState *ir, IRLoop *loop)
{
  LOG_LOOP_OPT("try_eliminate_loop_symbolic: header=%d start=%d end=%d preheader=%d", loop->header_idx,
               loop->start_idx, loop->end_idx, loop->preheader_idx);

  InductionVar ivs[MAX_IV];
  int num_ivs = find_induction_vars_ex(ir, loop, ivs, MAX_IV, 1);
  if (num_ivs < 1)
    return 0;

  /* Find a counter IV (step=1) whose exit condition has a symbolic limit. */
  int cmp_idx = -1, jmpif_idx = -1, cond = -1, exit_target = -1;
  IROperand limit_op = {0};
  InductionVar *counter_iv = NULL;
  for (int k = 0; k < num_ivs; k++)
  {
    int ci, ji, c, et;
    IROperand lop;
    if (find_loop_exit_condition_op(ir, loop, ivs[k].vreg, &ci, &ji, &lop, &c, &et))
    {
      if (irop_is_immediate(lop))
        continue; /* constant limit — try_eliminate_loop handles this. */
      if (ivs[k].step != 1 || ivs[k].init_val != 0)
        continue; /* restrict to the common case */
      if (tcc_ir_barrel_shift_at(ir, &ir->compact_instructions[ci]))
        continue; /* `i < n >> 2` fused: the limit is not the bare src2 */
      counter_iv = &ivs[k];
      cmp_idx = ci; jmpif_idx = ji; limit_op = lop; cond = c; exit_target = et;
      break;
    }
  }
  if (!counter_iv)
  {
    LOG_LOOP_OPT("try_eliminate_loop_symbolic: no symbolic-limit counter IV");
    return 0;
  }

  /* The closed form below (limit*step gated by limit > 0) is the one for
   * `for (i = 0; i < n; i++)`, i.e. exit on i >= n.  `i <= n` runs n+1 times
   * and `i > n` / `i >= n` move away from the limit. */
  if (cond != TOK_GE)
    return 0;

  /* Verify the loop body is ONLY IV updates / copy-throughs / NOP / JUMP / exit CMP+JUMPIF. */
  for (int i = loop->start_idx; i <= loop->end_idx; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || q->op == TCCIR_OP_JUMP)
      continue;
    if (i == cmp_idx || i == jmpif_idx)
      continue;
    int is_iv_def = 0;
    for (int k = 0; k < num_ivs; k++)
    {
      if (i == ivs[k].def_idx) { is_iv_def = 1; break; }
    }
    if (is_iv_def || loop_is_iv_copy(ir, i, ivs, num_ivs))
      continue;
    LOG_LOOP_OPT("try_eliminate_loop_symbolic: BLOCKED by instr [%d] op=%d", i, q->op);
    return 0;
  }

  if (!loop_updates_one_side(ir, loop, cmp_idx, jmpif_idx, ivs, num_ivs) ||
      !loop_guarded_by_own_test(ir, loop, counter_iv, limit_op))
    return 0;

  /* The guard and the inits stay; the final values go into the emptied body,
   * reached only when the loop runs. */
  int slots_needed = 0;
  for (int k = 0; k < num_ivs; k++)
  {
    if (ivs[k].vreg == irop_get_vreg(limit_op))
      return 0;
    slots_needed += &ivs[k] == counter_iv || ivs[k].init_val == 0 ? 1 : 2;
  }
  const int need_exit_jump = !loop_falls_to_exit(ir, loop, exit_target);
  if (slots_needed + need_exit_jump > loop->end_idx - loop->header_idx + 1)
  {
    LOG_LOOP_OPT("try_eliminate_loop_symbolic: needs %d slots", slots_needed + need_exit_jump);
    return 0;
  }

  LOG_IR_GEN("[LOOP-ELIM-SYM] Eliminating loop header=%d num_ivs=%d", loop->header_idx, num_ivs);

  for (int i = loop->start_idx; i <= loop->end_idx; i++)
    ir->compact_instructions[i].op = TCCIR_OP_NOP;

  int write_pos = loop->header_idx;
  for (int k = 0; k < num_ivs; k++)
  {
    InductionVar *iv = &ivs[k];
    IROperand dest = irop_make_vreg(iv->vreg, IROP_BTYPE_INT32);
    if (iv == counter_iv)
    {
      write_instr_at_nop(ir, write_pos++, TCCIR_OP_ASSIGN, dest, limit_op, (IROperand){0});
      continue;
    }
    IROperand step_imm = irop_make_imm32(-1, iv->step, IROP_BTYPE_INT32);
    write_instr_at_nop(ir, write_pos++, TCCIR_OP_MUL, dest, limit_op, step_imm);
    if (iv->init_val != 0)
    {
      IROperand init_imm = irop_make_imm32(-1, iv->init_val, IROP_BTYPE_INT32);
      write_instr_at_nop(ir, write_pos++, TCCIR_OP_ADD, dest, dest, init_imm);
    }
  }
  if (need_exit_jump)
    loop_write_exit_jump(ir, write_pos, exit_target);

  return 1;
}

/* Eliminate a loop whose body is only IV updates by computing final IV values. */
int try_eliminate_loop(TCCIRState *ir, IRLoop *loop)
{
  LOG_LOOP_OPT("try_eliminate_loop: header=%d start=%d end=%d preheader=%d", loop->header_idx, loop->start_idx,
               loop->end_idx, loop->preheader_idx);
  InductionVar ivs[MAX_IV];
  int num_ivs = find_induction_vars_ex(ir, loop, ivs, MAX_IV, 1 /* allow copy-through */);
  if (num_ivs < 1)
  {
    LOG_LOOP_OPT("try_eliminate_loop: no IVs found, giving up");
    return 0;
  }

  /* Find the primary IV — the one referenced in the loop exit condition. */
  int cmp_idx, jmpif_idx, limit, cond, exit_target;
  InductionVar *primary_iv = NULL;
  for (int k = 0; k < num_ivs; k++)
  {
    if (find_loop_exit_condition(ir, loop, ivs[k].vreg, &cmp_idx, &jmpif_idx, &limit, &cond, &exit_target))
    {
      primary_iv = &ivs[k];
      LOG_LOOP_OPT("try_eliminate_loop: primary IV=VAR%d (init=%d, step=%d)",
                   TCCIR_DECODE_VREG_POSITION(primary_iv->vreg), primary_iv->init_val, primary_iv->step);
      break;
    }
  }
  if (!primary_iv)
  {
    LOG_LOOP_OPT("try_eliminate_loop: no primary IV (exit condition not found for any IV)");
    return 0;
  }

  int trip_count = compute_trip_count(primary_iv->init_val, limit, primary_iv->step, cond);
  if (trip_count <= 0)
  {
    LOG_LOOP_OPT("try_eliminate_loop: trip_count=%d (invalid), giving up", trip_count);
    return 0;
  }
  LOG_LOOP_OPT("try_eliminate_loop: trip_count=%d limit=%d", trip_count, limit);

  /* Verify the loop body contains ONLY IV updates. */
  for (int i = loop->start_idx; i <= loop->end_idx; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];

    if (q->op == TCCIR_OP_NOP || q->op == TCCIR_OP_JUMP)
      continue;
    if (i == cmp_idx || i == jmpif_idx)
      continue;

    int is_iv_def = 0;
    for (int k = 0; k < num_ivs; k++)
    {
      if (i == ivs[k].def_idx)
      {
        is_iv_def = 1;
        break;
      }
    }
    if (is_iv_def)
      continue;

    if (loop_is_iv_copy(ir, i, ivs, num_ivs))
      continue;

    /* Any other instruction — loop has side effects, can't eliminate */
    LOG_LOOP_OPT("try_eliminate_loop: BLOCKED by instr [%d] op=%d (not IV/NOP/JUMP/CMP)", i, q->op);
    return 0;
  }

  /* Also verify no backward jumps escape the loop */
  for (int i = loop->start_idx; i <= loop->end_idx; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_JUMP)
    {
      int64_t jd_imm = tcc_ir_op_dest_imm(ir, q);
      int target = (int)jd_imm;
      if (target < loop->start_idx)
        return 0;
    }
  }

  if (!loop_updates_one_side(ir, loop, cmp_idx, jmpif_idx, ivs, num_ivs))
    return 0;

  const int need_exit_jump = !loop_falls_to_exit(ir, loop, exit_target);
  if (num_ivs + need_exit_jump > loop->end_idx - loop->header_idx + 1)
    return 0;

  LOG_IR_GEN("[LOOP-ELIM] Eliminating loop header=%d trip_count=%d num_ivs=%d", loop->header_idx, trip_count, num_ivs);

  for (int i = loop->start_idx; i <= loop->end_idx; i++)
    ir->compact_instructions[i].op = TCCIR_OP_NOP;

  /* The final values replace the loop.  The inits and whatever stands between
   * them and the loop stay: other paths leave from there, and read the IV. */
  int write_pos = loop->header_idx;
  for (int k = 0; k < num_ivs; k++)
  {
    IROperand dest = irop_make_vreg(ivs[k].vreg, IROP_BTYPE_INT32);
    IROperand val = irop_make_imm32(-1, ivs[k].init_val + trip_count * ivs[k].step, IROP_BTYPE_INT32);
    write_instr_at_nop(ir, write_pos++, TCCIR_OP_ASSIGN, dest, val, (IROperand){0});
  }
  if (need_exit_jump)
    loop_write_exit_jump(ir, write_pos, exit_target);

  return 1;
}
