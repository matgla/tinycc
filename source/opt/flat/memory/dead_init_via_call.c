/*
 *  TCC IR - dead stack-slot init overwritten by a callee (flat, pre-SSA)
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
#include "opt_alias.h"
#include "func_write_summary.h"



/* Kill stack-slot stores fully overwritten by a later call, per its write summary. */
int tcc_ir_opt_dead_init_via_call(TCCIRState *ir)
{
  if (!ir)
    return 0;
  const int n = ir->next_instruction_index;
  if (n == 0)
    return 0;

  int changes = 0;

  for (int call_idx = 0; call_idx < n; call_idx++)
  {
    IRQuadCompact *call_q = &ir->compact_instructions[call_idx];
    if (call_q->op != TCCIR_OP_FUNCCALLVAL && call_q->op != TCCIR_OP_FUNCCALLVOID)
      continue;

    Sym *callee = tcc_ir_op_src1_sym(ir, call_q);
    if (!callee)
      continue;
    FuncWriteSummary *summary = fws_lookup(callee);
    if (!summary)
      continue;

    for (int pi = 0; pi < summary->num_params; pi++)
    {
      FwsParamSummary *ps = &summary->params[pi];
      IROperand pop;
      if (!ir_opt_get_call_param_operand(ir, call_idx, ps->param_idx, &pop))
        continue;
      /* Param must be Addr[StackLoc[X]] — local, not lval, STACKOFF-tagged. */
      if (!irop_is_local(pop) || pop.is_lval)
        continue;
      if (irop_get_tag(pop) != IROP_TAG_STACKOFF)
        continue;
      int32_t base_off = (int32_t)irop_get_stack_offset(pop);
      /* Skip when another argument of the same call passes the same stack
       * slot, so the callee cannot observe the pre-call value via aliasing. */
      {
        int aliased_arg = 0;
        int call_argc = TCCIR_DECODE_CALL_ARGC(tcc_ir_op_src2_imm(ir, call_q));
        for (int aj = 0; aj < call_argc; aj++)
        {
          IROperand other;
          if (aj == ps->param_idx)
            continue;
          if (!ir_opt_get_call_param_operand(ir, call_idx, aj, &other))
            continue;
          if (irop_is_local(other) && !other.is_lval &&
              irop_get_tag(other) == IROP_TAG_STACKOFF &&
              (int32_t)irop_get_stack_offset(other) == base_off)
          {
            aliased_arg = 1;
            break;
          }
        }
        if (aliased_arg)
          continue;
      }

      for (int s = call_idx - 1; s >= 0; s--)
      {
        IRQuadCompact *sq = &ir->compact_instructions[s];
        /* Bail at any control-flow boundary or call: other block / unknown effects.
         * A jump target is one even as a NOP, so it is tested before the skip. */
        if (sq->is_jump_target)
          break;
        if (sq->op == TCCIR_OP_NOP)
          continue;
        if (sq->op == TCCIR_OP_JUMP || sq->op == TCCIR_OP_JUMPIF || sq->op == TCCIR_OP_IJUMP ||
            sq->op == TCCIR_OP_SWITCH_TABLE || sq->op == TCCIR_OP_FUNCCALLVAL || sq->op == TCCIR_OP_FUNCCALLVOID)
          break;
        /* Inline asm may branch to a label after the call (asm goto), so a
         * store before it is not necessarily overwritten before the label's
         * load; it may also read the slot through memory. Stop at any. */
        if (sq->op == TCCIR_OP_INLINE_ASM)
          break;
        if (sq->op != TCCIR_OP_STORE)
          continue;
        IROperand sdst = tcc_ir_op_get_dest(ir, sq);
        if (!irop_is_local(sdst) || irop_get_tag(sdst) != IROP_TAG_STACKOFF)
          continue;
        int32_t s_off = (int32_t)irop_get_stack_offset(sdst);
        int s_size = ir_opt_store_btype_size_bytes(sdst.btype);
        if (s_size <= 0)
          continue;

        int32_t rel_off = s_off - base_off;
        if (!fws_range_fully_set(ps, rel_off, s_size))
          continue;

        /* A read is an lval (deref) reference overlapping the store, a
         * load through a pointer value (which may alias the slot; this
         * covers LOAD_INDEXED/LOAD whose base is an Addr[STACKOFF] or a
         * pointer in a vreg or a global), or materialising a local
         * STACKOFF address with ASSIGN/LEA, whose result may be derefed
         * to reach the store. Other address uses (an ADD forming a store
         * address, a store of the pointer, a non-lval address passed as a
         * call argument) do not read the store: the write summary already
         * accounts for what the callee writes through them. An lval
         * argument, by contrast, reads the slot and is overlap-tested
         * below. */
        int slot_read = 0;
        for (int t = s + 1; t < call_idx && !slot_read; t++)
        {
          IRQuadCompact *tq = &ir->compact_instructions[t];
          if (tq->op == TCCIR_OP_NOP)
            continue;
          if ((tq->op == TCCIR_OP_LOAD || tq->op == TCCIR_OP_LOAD_INDEXED || tq->op == TCCIR_OP_LOAD_POSTINC) &&
              irop_config[tq->op].has_src1 && !tcc_ir_op_get_src1(ir, tq).is_lval)
          {
            /* Pointer in a vreg or a global, not a direct slot/global
             * deref: it may point at the store. Direct derefs fall
             * through to the overlap test below. */
            slot_read = 1;
            continue;
          }
          for (int k = 1; k < 3 && !slot_read; k++)
          {
            if (k == 1 && !irop_config[tq->op].has_src1)
              continue;
            if (k == 2 && !irop_config[tq->op].has_src2)
              continue;
            IROperand op = tcc_ir_op_get_src1_or_2(ir, tq, k != 1);
            if (!irop_is_local(op) || irop_get_tag(op) != IROP_TAG_STACKOFF)
              continue;
            if (tq->op == TCCIR_OP_LEA || (!op.is_lval && tq->op == TCCIR_OP_ASSIGN))
            {
              /* Address materialised, not a deref at a known offset. */
              slot_read = 1;
              continue;
            }
            if (!op.is_lval)
              continue;
            int32_t op_off = (int32_t)irop_get_stack_offset(op);
            int op_sz = ir_opt_store_btype_size_bytes(op.btype);
            if (op_sz <= 0)
              op_sz = 8; /* unknown size — assume worst case for overlap */
            if (op_off + op_sz > s_off && op_off < s_off + s_size)
              slot_read = 1;
          }
        }
        if (slot_read)
          continue;

        LOG_IR_GEN("DEAD INIT VIA CALL: nop STORE at i=%d (call i=%d, callee=%p, param=%d, rel_off=%d, size=%d)", s,
                   call_idx, (void *)callee, ps->param_idx, rel_off, s_size);
        sq->op = TCCIR_OP_NOP;
        changes++;
      }
    }
  }

  return changes;
}
