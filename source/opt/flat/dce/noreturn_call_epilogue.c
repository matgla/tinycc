/*
 *  TCC IR - Noreturn Call Epilogue Suppression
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
#include "opt_engine.h"
#include "opt_xform.h"
#include "opt_alias.h"
#include "opt_utils.h"
#include "opt_du.h"
#include "opt_loop_utils.h"
#include "cfg.h"
#include "licm.h"

static int call_is_noreturn(TCCIRState *ir, IRQuadCompact *q)
{
  return tcc_ir_callee_is_noreturn(tcc_ir_op_src1_sym(ir, q));
}

int tcc_ir_opt_noreturn_call_epilogue_suppress(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  if (n == 0)
    return 0;
  if (!tcc_state || TCC_OPT(tcc_state, optimize) < 2)
    return 0;
  if (ir->noreturn)
    return 0; /* already set by a stronger pass */
  if (ir->func_has_asm_goto)
    return 0;

  /* No RETURN may survive and at least one noreturn FUNCCALL must exist. */
  int has_return = 0;
  int has_noreturn_call = 0;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_RETURNVALUE || q->op == TCCIR_OP_RETURNVOID)
    {
      has_return = 1;
      break;
    }
    if (q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID)
    {
      if (call_is_noreturn(ir, q))
        has_noreturn_call = 1;
    }
  }
  if (has_return || !has_noreturn_call)
    return 0;

  /* Last live op must be a noreturn FUNCCALL (trailing CALLSEQ_END ignored). */
  int last_idx = -1;
  IR_FOR_EACH_INSTR_RANGE_REV(ir, i, n - 1, 0)
  {
    if (ir->compact_instructions[i].op == TCCIR_OP_CALLSEQ_END)
      continue; /* trailing frame cleanup */
    last_idx = i;
    break;
  }
  if (last_idx < 0)
    return 0;

  int last_op = ir->compact_instructions[last_idx].op;
  if (last_op != TCCIR_OP_FUNCCALLVAL && last_op != TCCIR_OP_FUNCCALLVOID)
    return 0;

  /* Bail if any live jump can land after the final noreturn call. */
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    int target = -1;
    if (q->op == TCCIR_OP_IJUMP)
      return 0;
    if (q->op == TCCIR_OP_SWITCH_TABLE)
    {
      int tid = (int)tcc_ir_op_src2_imm(ir, q);
      if (tid < 0 || tid >= ir->num_switch_tables)
        return 0;
      TCCIRSwitchTable *tbl = &ir->switch_tables[tid];
      for (int j = -1; j < tbl->num_entries; j++)
      {
        int t = j < 0 ? tbl->default_target : tbl->targets[j];
        while (t >= 0 && t < n && ir->compact_instructions[t].op == TCCIR_OP_NOP)
          t++;
        if (t < 0 || t >= n || t > last_idx)
          return 0;
      }
      continue;
    }
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF)
    {
      target = (int)tcc_ir_op_dest_imm(ir, q);
    }
    else
      continue;

    while (target >= 0 && target < n && ir->compact_instructions[target].op == TCCIR_OP_NOP)
      target++;
    if (target < 0 || target >= n || target > last_idx)
      return 0;
  }

  if (!call_is_noreturn(ir, &ir->compact_instructions[last_idx]))
    return 0;

  LOG_IR_GEN("NORETURN-CALL-EPILOGUE-SUPPRESS: function ends at noreturn call "
             "(i=%d) — setting ir->noreturn to skip dead epilogue", last_idx);
  ir->noreturn = 1;
  return 1;
}
