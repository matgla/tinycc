/*
 *  TCC IR - Noreturn Collapse Pass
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

/* True when a jump target, after skipping NOPs, lands past the last live op. */
static int nc_jump_exits(TCCIRState *ir, int n, int last_idx, int jt)
{
  int t = jt;
  while (t < n && ir->compact_instructions[t].op == TCCIR_OP_NOP)
    t++;
  return (t >= n || t > last_idx);
}

int tcc_ir_opt_noreturn_collapse(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  if (n == 0)
    return 0;
  /* O2-only: elide observable-but-unreachable side effects (function never returns). */
  if (!tcc_state || TCC_OPT(tcc_state, optimize) < 2)
    return 0;

  int has_jump = 0;
  int has_store = 0; /* observable work — gate for publishing func_noreturn */
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED ||
        q->op == TCCIR_OP_STORE_POSTINC || q->op == TCCIR_OP_BLOCK_COPY)
      has_store = 1;

    if (ir_opt_op_is_call_asm_vla_or_nonlocal(q->op) ||
        q->op == TCCIR_OP_RETURNVALUE || q->op == TCCIR_OP_RETURNVOID ||
        q->op == TCCIR_OP_IJUMP)
      return 0;

    switch (q->op)
    {
    case TCCIR_OP_JUMP:
    case TCCIR_OP_JUMPIF:
    case TCCIR_OP_SWITCH_TABLE:
    case TCCIR_OP_SWITCH_LOAD:
      has_jump = 1;
      break;
    default:
      break;
    }

    if (ir_opt_instr_has_volatile_sym_or_access(ir, q))
      return 0;
  }

  /* Need at least one JUMP — otherwise the function falls off the end (implicit return). */
  if (!has_jump)
    return 0;

  /* Implicit return: if the last non-NOP op can fall through (not an unconditional JUMP), the function still returns. */
  int last_idx = -1;
  IR_FOR_EACH_INSTR_RANGE_REV(ir, i, n - 1, 0)
  {
    last_idx = i;
    break;
  }
  if (last_idx < 0)
    return 0;
  if (ir->compact_instructions[last_idx].op != TCCIR_OP_JUMP)
    return 0;

  /* Only collapse when the final JUMP demonstrably loops back to a live earlier op. */
  {
    int jt = (int)tcc_ir_op_dest_imm(ir, &ir->compact_instructions[last_idx]);
    if (jt < 0 || jt >= n || jt > last_idx)
      return 0;
    if (nc_jump_exits(ir, n, last_idx, jt))
      return 0;
  }

  /* An earlier conditional branch can still exit to the epilogue: any JUMP/JUMPIF whose target lands past the last live op is a reachable return path. */
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    /* (a switch whose values became data has no targets to read) */
    if (q->op == TCCIR_OP_SWITCH_LOAD)
      return 0;
    if (q->op == TCCIR_OP_SWITCH_TABLE)
    {
      const int id = (int)tcc_ir_op_src2_imm(ir, q);
      if (id < 0 || id >= ir->num_switch_tables)
        return 0;
      const TCCIRSwitchTable *table = &ir->switch_tables[id];
      if (nc_jump_exits(ir, n, last_idx, table->default_target))
        return 0;
      for (int j = 0; j < table->num_entries; j++)
        if (nc_jump_exits(ir, n, last_idx, table->targets[j]))
          return 0;
      continue;
    }
    if (q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF)
      continue;
    int jt = (int)tcc_ir_op_dest_imm(ir, q);
    if (jt < 0)
      continue;
    if (nc_jump_exits(ir, n, last_idx, jt))
      return 0;
  }

  LOG_IR_GEN("NORETURN-COLLAPSE: collapsing function body to infinite loop "
             "(no RETURN, no calls/asm/volatile — side effects unobservable)");

  ir_opt_nop_body(ir, n);

  ir_opt_set_self_jump0(ir);

  ir_opt_reset_body_regs(ir);
  /* Suppress the unreachable `bx lr`: control never reaches the epilogue. */
  ir->noreturn = 1;
  /* Publish func_noreturn to callers only when the body had a real STORE (genuine work in an infinite loop). */
  if (has_store && tcc_state && tcc_state->cur_func_sym &&
      tcc_state->cur_func_sym->type.ref && !tcc_state->cur_func_sym->a.weak)
    sym_flag_set(tcc_state->cur_func_sym, SYMF_NORETURN_FOUND);

  return 1;
}
