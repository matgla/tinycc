/*
 *  TCC IR - Dead-VLA elimination: dead VLA structs, alloca-load forwarding, dead alloca vregs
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

/* NOPing the alloc strands the outer SAVE/RESTORE pair; zero_vla_elim drops it. */

#define USING_GLOBALS

#include "ir.h"
#include "opt_engine.h"
#include "opt_utils.h"

static int operand_reads_slot(IROperand op, int32_t slot)
{
  if (!op.is_lval)
    return 0;
  if (irop_get_tag(op) != IROP_TAG_STACKOFF)
    return 0;
  if (!irop_is_local(op))
    return 0;
  if (irop_get_vreg(op) != -1)
    return 0;
  return irop_get_stack_offset(op) == slot;
}

static int operand_is_temp(IROperand op, int *out_pos)
{
  if (op.is_lval)
    return 0;
  int32_t vr = irop_get_vreg(op);
  if (vr < 0)
    return 0;
  if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  *out_pos = TCCIR_DECODE_VREG_POSITION(vr);
  return 1;
}

static int operand_is_temp_lval(IROperand op, int *out_pos)
{
  if (!op.is_lval)
    return 0;
  int32_t vr = irop_get_vreg(op);
  if (vr < 0)
    return 0;
  if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  *out_pos = TCCIR_DECODE_VREG_POSITION(vr);
  return 1;
}

/* A source that is, or may be, the VLA base: the save slot itself, or a
 * TEMP already known to hold a VLA address. */
static int operand_is_tainted_source(IROperand op, int32_t slot, const uint8_t *tainted, int max_tmp)
{
  if (operand_reads_slot(op, slot))
    return 1;
  int tpos;
  return operand_is_temp(op, &tpos) && tpos <= max_tmp && tainted[tpos];
}

static int operand_is_var(IROperand op, int *out_pos)
{
  if (op.is_lval)
    return 0;
  int32_t vr = irop_get_vreg(op);
  if (vr < 0)
    return 0;
  if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR)
    return 0;
  *out_pos = TCCIR_DECODE_VREG_POSITION(vr);
  return 1;
}

/* Whether an operand may hold an address (of anything).  Plain immediates
 * and TEMP/VAR values whose last seen definition was integer arithmetic are
 * not; everything else -- SYMREFs, the save slot, parameters, lvalue reads,
 * and values not defined since the save -- is treated as address-like, so
 * an ADD/SUB with such an operand bails instead of tainting a result that
 * may point outside the VLA. */
static int operand_is_addr_like(IROperand op, int32_t slot, const uint8_t *tainted,
                                const uint8_t *addr_temp, const uint8_t *addr_var,
                                int max_tmp, int max_var)
{
  if (irop_is_plain_imm(op))
    return 0;
  if (irop_is_sym(op) || operand_reads_slot(op, slot))
    return 1;
  int pos;
  if (operand_is_temp(op, &pos))
    return pos > max_tmp || tainted[pos] || addr_temp[pos];
  if (operand_is_var(op, &pos))
    return pos >= max_var || addr_var[pos];
  return 1;
}

/* Address-likeness of a TEMP/VAR defined by op from its sources.  Bitwise,
 * shift and integer-arithmetic results are integers, never addresses; a
 * LOAD, call, or other unmodelled definition may return a pointer. */
static int dest_is_addr_like(TccIrOp op, int has_s1, int has_s2, IROperand s1, IROperand s2,
                             int32_t slot, const uint8_t *tainted, const uint8_t *addr_temp,
                             const uint8_t *addr_var, int max_tmp, int max_var)
{
  switch (op)
  {
  case TCCIR_OP_ASSIGN:
  case TCCIR_OP_LEA:
    return !has_s1 || operand_is_addr_like(s1, slot, tainted, addr_temp, addr_var, max_tmp, max_var);
  case TCCIR_OP_ADD:
  case TCCIR_OP_SUB:
    return (has_s1 && operand_is_addr_like(s1, slot, tainted, addr_temp, addr_var, max_tmp, max_var)) ||
           (has_s2 && operand_is_addr_like(s2, slot, tainted, addr_temp, addr_var, max_tmp, max_var));
  case TCCIR_OP_AND:
  case TCCIR_OP_OR:
  case TCCIR_OP_XOR:
  case TCCIR_OP_SHL:
  case TCCIR_OP_SHR:
  case TCCIR_OP_SAR:
  case TCCIR_OP_ROR:
  case TCCIR_OP_MUL:
  case TCCIR_OP_UMULL:
  case TCCIR_OP_DIV:
  case TCCIR_OP_UDIV:
  case TCCIR_OP_PDIV:
  case TCCIR_OP_UMOD:
  case TCCIR_OP_IMOD:
  case TCCIR_OP_UBFX:
  case TCCIR_OP_SBFX:
    return 0;
  default:
    return 1;
  }
}

/* Caller owns tainted[max_tmp+1], addr_temp[max_tmp+1], addr_var[max_var]
 * and kill_idx (capacity >= n). */
static int analyze_dead_vla(TCCIRState *ir, int vla_idx, int max_tmp, int max_var,
                            uint8_t *tainted, uint8_t *addr_temp, uint8_t *addr_var,
                            int *kill_idx, int *kill_count, int *out_save_idx)
{
  int n = ir->next_instruction_index;
  *kill_count = 0;
  *out_save_idx = -1;
  memset(tainted, 0, max_tmp + 1);
  /* Unknown until a definition since the save is seen: assume address-like. */
  memset(addr_temp, 1, max_tmp + 1);
  memset(addr_var, 1, max_var ? max_var : 1);

  /* The frontend always emits VLA_ALLOC / inner VLA_SP_SAVE contiguously. */
  int save_idx = -1;
  for (int j = vla_idx + 1; j < n; j++)
  {
    TccIrOp op = ir->compact_instructions[j].op;
    if (op == TCCIR_OP_NOP)
      continue;
    if (op == TCCIR_OP_VLA_SP_SAVE)
      save_idx = j;
    break;
  }
  if (save_idx < 0)
    return 0;

  IROperand save_dest = tcc_ir_op_get_dest(ir, &ir->compact_instructions[save_idx]);
  if (irop_get_tag(save_dest) != IROP_TAG_STACKOFF || !irop_is_local(save_dest) ||
      irop_get_vreg(save_dest) != -1)
    return 0;
  int32_t slot = irop_get_stack_offset(save_dest);

  /* A second writer to the slot would break single-source taint reasoning. */
  for (int j = 0; j < n; j++)
  {
    if (j == save_idx)
      continue;
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (!irop_config[q->op].has_dest)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (d.is_lval && irop_get_tag(d) == IROP_TAG_STACKOFF && irop_is_local(d) &&
        irop_get_vreg(d) == -1 && irop_get_stack_offset(d) == slot)
      return 0;
    if (q->op == TCCIR_OP_VLA_SP_SAVE && irop_get_tag(d) == IROP_TAG_STACKOFF &&
        irop_is_local(d) && irop_get_vreg(d) == -1 && irop_get_stack_offset(d) == slot)
      return 0;
  }

  for (int j = save_idx + 1; j < n; j++)
  {
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (q->op == TCCIR_OP_NOP)
      continue;

    /* `slot` is the VLA-base capture, not the outer save: a RESTORE reading it can't happen. */
    if (q->op == TCCIR_OP_VLA_SP_RESTORE)
    {
      IROperand s1 = tcc_ir_op_get_src1(ir, q);
      if (operand_reads_slot(s1, slot))
        return 0;
      continue;
    }

    int has_d = irop_config[q->op].has_dest;
    int has_s1 = irop_config[q->op].has_src1;
    int has_s2 = irop_config[q->op].has_src2;
    /* MLA's accumulator is a real source the src1/src2 helpers don't surface. */
    int has_accum = (q->op == TCCIR_OP_MLA);
    IROperand d = {0}, s1 = {0}, s2 = {0}, accum = {0};
    if (has_d) d = tcc_ir_op_get_dest(ir, q);
    if (has_s1) s1 = tcc_ir_op_get_src1(ir, q);
    if (has_s2) s2 = tcc_ir_op_get_src2(ir, q);
    if (has_accum) accum = tcc_ir_op_get_accum(ir, q);

    /* Record what this instruction's result is, before any branch below:
     * later ADD/SUBs use it to tell an index from a base.  Store dests are
     * uses of their base, not definitions. */
    if (has_d && q->op != TCCIR_OP_STORE && q->op != TCCIR_OP_STORE_INDEXED &&
        q->op != TCCIR_OP_STORE_POSTINC)
    {
      int dpos;
      if (operand_is_temp(d, &dpos) && dpos <= max_tmp)
        addr_temp[dpos] = dest_is_addr_like(q->op, has_s1, has_s2, s1, s2, slot, tainted,
                                            addr_temp, addr_var, max_tmp, max_var);
      else if (operand_is_var(d, &dpos) && dpos < max_var)
        addr_var[dpos] = dest_is_addr_like(q->op, has_s1, has_s2, s1, s2, slot, tainted,
                                           addr_temp, addr_var, max_tmp, max_var);
    }

    int reads_slot = 0;
    int reads_tainted = 0;
    int tpos;
    if (has_s1)
    {
      if (operand_reads_slot(s1, slot))
        reads_slot = 1;
      else if (operand_is_temp(s1, &tpos) && tpos <= max_tmp && tainted[tpos])
        reads_tainted = 1;
    }
    if (has_s2)
    {
      if (operand_reads_slot(s2, slot))
        reads_slot = 1;
      else if (operand_is_temp(s2, &tpos) && tpos <= max_tmp && tainted[tpos])
        reads_tainted = 1;
    }
    if (has_accum)
    {
      if (operand_reads_slot(accum, slot))
        reads_slot = 1;
      else if (operand_is_temp(accum, &tpos) && tpos <= max_tmp && tainted[tpos])
        reads_tainted = 1;
    }

    /* Any read through a tainted deref observes bytes we'd be eliminating --
     * whatever the op, a STORE included: `V <-- T***DEREF*** [STORE]` copies
     * a VLA element into a variable (the STORE branch below only looks for
     * the pointer itself escaping). */
    int deref_pos;
    if (has_s1 && operand_is_temp_lval(s1, &deref_pos) &&
        deref_pos <= max_tmp && tainted[deref_pos])
      return 0;
    if (has_s2 && operand_is_temp_lval(s2, &deref_pos) &&
        deref_pos <= max_tmp && tainted[deref_pos])
      return 0;
    if (has_accum && operand_is_temp_lval(accum, &deref_pos) &&
        deref_pos <= max_tmp && tainted[deref_pos])
      return 0;

    /* Tainted deref-dest = kill candidate; tainted src1 = the pointer escapes.
     * The indexed/postinc forms address through a plain (non-lval) dest, so
     * they need the same treatment -- see the dest-is-a-use comment in
     * sweep_orphan_tmp_defs. */
    if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED ||
        q->op == TCCIR_OP_STORE_POSTINC)
    {
      int dpos;
      int dest_is_tainted = has_d &&
                            (q->op == TCCIR_OP_STORE ? operand_is_temp_lval(d, &dpos)
                                                     : operand_is_temp(d, &dpos)) &&
                            dpos <= max_tmp && tainted[dpos];
      if (has_s1)
      {
        if (operand_reads_slot(s1, slot))
          return 0;
        if (operand_is_temp(s1, &tpos) && tpos <= max_tmp && tainted[tpos])
          return 0;
      }
      if (dest_is_tainted)
      {
        kill_idx[(*kill_count)++] = j;
        continue;
      }
      continue;
    }

    if (!reads_slot && !reads_tainted)
      continue;

    /* Only an operation whose result still points into the VLA may taint
     * its dest.  ASSIGN/LEA copy the address itself.  ADD needs exactly one
     * VLA-address operand and a non-address other operand: `(uintptr_t)a &
     * 3` added to `&g` points into `g`, not into the VLA.  SUB needs the
     * VLA address on the left and a non-address subtrahend: the difference
     * of two VLA addresses is an integer.  AND/OR/XOR and everything else
     * produce an integer derived from the address, so bail. */
    if (q->op == TCCIR_OP_ADD)
    {
      int s1_tainted = has_s1 && operand_is_tainted_source(s1, slot, tainted, max_tmp);
      int s2_tainted = has_s2 && operand_is_tainted_source(s2, slot, tainted, max_tmp);
      if (!has_s1 || !has_s2 || s1_tainted == s2_tainted)
        return 0;
      IROperand other = s1_tainted ? s2 : s1;
      if (operand_is_addr_like(other, slot, tainted, addr_temp, addr_var, max_tmp, max_var))
        return 0;
    }
    else if (q->op == TCCIR_OP_SUB)
    {
      if (!has_s1 || !has_s2 || !operand_is_tainted_source(s1, slot, tainted, max_tmp) ||
          operand_is_tainted_source(s2, slot, tainted, max_tmp) ||
          operand_is_addr_like(s2, slot, tainted, addr_temp, addr_var, max_tmp, max_var))
        return 0;
    }
    else if (q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LEA)
      return 0;
    if (!has_d)
      return 0;
    int dpos;
    if (!operand_is_temp(d, &dpos))
      return 0;
    if (dpos > max_tmp)
      return 0;

    tainted[dpos] = 1;
    kill_idx[(*kill_count)++] = j;
  }

  *out_save_idx = save_idx;
  return 1;
}

/* Whitelist only: dropping e.g. a LOAD would lose a volatile-memory read. */
static int op_is_side_effect_free_tmp_def(TccIrOp op)
{
  switch (op)
  {
  case TCCIR_OP_ASSIGN:
  case TCCIR_OP_LEA:
  case TCCIR_OP_ADD:
  case TCCIR_OP_SUB:
  case TCCIR_OP_AND:
  case TCCIR_OP_OR:
  case TCCIR_OP_XOR:
  case TCCIR_OP_SHL:
  case TCCIR_OP_SHR:
  case TCCIR_OP_SAR:
  case TCCIR_OP_MUL:
  case TCCIR_OP_ROR:
  case TCCIR_OP_ZEXT:
    return 1;
  default:
    return 0;
  }
}

/* Drains the offset-computation chain once its tail consumer has been NOPed. */
static int sweep_orphan_tmp_defs(TCCIRState *ir, int max_tmp)
{
  int n = ir->next_instruction_index;
  int total = 0;

  int *use_count = tcc_mallocz(sizeof(int) * (max_tmp + 1));
  int changed = 1;
  while (changed)
  {
    changed = 0;
    memset(use_count, 0, sizeof(int) * (max_tmp + 1));

    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP)
        continue;
      if (irop_config[q->op].has_src1)
      {
        int32_t vr = tcc_ir_op_src1_vreg(ir, q);
        if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP)
        {
          int p = TCCIR_DECODE_VREG_POSITION(vr);
          if (p <= max_tmp)
            use_count[p]++;
        }
      }
      if (irop_config[q->op].has_src2)
      {
        int32_t vr = tcc_ir_op_src2_vreg(ir, q);
        if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP)
        {
          int p = TCCIR_DECODE_VREG_POSITION(vr);
          if (p <= max_tmp)
            use_count[p]++;
        }
      }
      /* MLA accumulator is a use the src1/src2 helpers above don't cover. */
      if (q->op == TCCIR_OP_MLA)
      {
        IROperand a = tcc_ir_op_get_accum(ir, q);
        int32_t vr = irop_get_vreg(a);
        if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP)
        {
          int p = TCCIR_DECODE_VREG_POSITION(vr);
          if (p <= max_tmp)
            use_count[p]++;
        }
      }
      /* Every store's dest names the address it writes through -- a use of
       * that TEMP, not a def.  STORE spells it as an lval (deref) operand;
       * STORE_INDEXED and STORE_POSTINC carry the base in a plain dest with
       * the displacement in the instruction, so `is_lval` is false there and
       * the operand still has to be counted.  Missing them let this sweep NOP
       * the LEA feeding an indexed store: `T4 <- Addr[StackLoc[-32]]` looked
       * unused because its only consumer was `T4 <- T6 STORE_INDEXED #20`,
       * and the emitted code then stored through whatever register the
       * allocator had given the now-undefined T4 (GNU make's eval_makefile
       * wrote ebuf.floc through three uninitialised callee-saved registers).
       * This sweep runs over the whole function, not just the dead VLA's own
       * chain, so any indexed store in the function was exposed. */
      if ((q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED ||
           q->op == TCCIR_OP_STORE_POSTINC) &&
          irop_config[q->op].has_dest)
      {
        if (tcc_ir_op_dest_is_lval(ir, q) || q->op != TCCIR_OP_STORE)
        {
          int32_t vr = tcc_ir_op_dest_vreg(ir, q);
          if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP)
          {
            int p = TCCIR_DECODE_VREG_POSITION(vr);
            if (p <= max_tmp)
              use_count[p]++;
          }
        }
      }
    }

    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP)
        continue;
      if (!op_is_side_effect_free_tmp_def(q->op))
        continue;
      if (!irop_config[q->op].has_dest)
        continue;
      if (tcc_ir_op_dest_is_lval(ir, q))
        continue;
      int32_t vr = tcc_ir_op_dest_vreg(ir, q);
      if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
        continue;
      int p = TCCIR_DECODE_VREG_POSITION(vr);
      if (p > max_tmp)
        continue;
      if (use_count[p] != 0)
        continue;
      /* A volatile operand makes this op the read of it. */
      if (tcc_ir_instr_access_is_volatile(ir, q))
        continue;
      q->op = TCCIR_OP_NOP;
      changed = 1;
      total++;
    }
  }

  tcc_free(use_count);
  return total;
}

int tcc_ir_opt_dead_vla_struct_elim(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  if (n == 0)
    return 0;

  /* Static chains and nested funcs leak a VLA address with no visible FUNCCALL.
   * A parent's children are in tcc_state's table (an IR-side count of them
   * was never filled in, so a VLA only a child read was deleted). */
  if (ir->captured_count > 0 || ir->has_static_chain || tcc_state->nb_nested_funcs > 0)
    return 0;

  /* Bail on opcodes whose memory effects we don't model. */
  if (ir_opt_fn_features(ir) & (IR_FN_IJUMP | IR_FN_SETJMP | IR_FN_LONGJMP | IR_FN_NL_SETJMP |
                                IR_FN_NL_LONGJMP | IR_FN_INLINE_ASM))
    return 0;

  int max_tmp = 0;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
      continue;
    int32_t vr = tcc_ir_op_dest_vreg(ir, q);
    if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
      continue;
    int pos = TCCIR_DECODE_VREG_POSITION(vr);
    if (pos > max_tmp)
      max_tmp = pos;
  }

  int max_var = ir->next_local_variable > 0 ? ir->next_local_variable : 1;
  uint8_t *tainted = tcc_malloc(max_tmp + 1);
  uint8_t *addr_temp = tcc_malloc(max_tmp + 1);
  uint8_t *addr_var = tcc_malloc(max_var);
  int *kill_idx = tcc_malloc(sizeof(int) * n);

  int total_changes = 0;
  int any_dead_vla = 0;
  for (int i = 0; i < n; i++)
  {
    if (ir->compact_instructions[i].op != TCCIR_OP_VLA_ALLOC)
      continue;
    int save_idx = -1;
    int kill_count = 0;
    if (!analyze_dead_vla(ir, i, max_tmp, max_var, tainted, addr_temp, addr_var, kill_idx,
                          &kill_count, &save_idx))
      continue;

    LOG_IR_GEN("DEAD-VLA-STRUCT: NOP VLA_ALLOC@%d + SP_SAVE@%d + %d "
               "dependent ops (slot=%d)",
               i, save_idx,
               kill_count,
               irop_get_stack_offset(tcc_ir_op_get_dest(
                   ir, &ir->compact_instructions[save_idx])));
    ir->compact_instructions[i].op = TCCIR_OP_NOP;
    ir->compact_instructions[save_idx].op = TCCIR_OP_NOP;
    for (int k = 0; k < kill_count; k++)
      ir->compact_instructions[kill_idx[k]].op = TCCIR_OP_NOP;
    total_changes += 2 + kill_count;
    any_dead_vla = 1;
  }

  tcc_free(kill_idx);
  tcc_free(addr_var);
  tcc_free(addr_temp);
  tcc_free(tainted);

  if (any_dead_vla)
    total_changes += sweep_orphan_tmp_defs(ir, max_tmp);

  /* Every VLA gone: the parser's force_frame_pointer is now spurious, drop the prologue. */
  if (any_dead_vla)
  {
    int has_vla_or_apply = 0;
    for (int i = 0; i < n; i++)
    {
      int op = ir->compact_instructions[i].op;
      if (op == TCCIR_OP_VLA_ALLOC || op == TCCIR_OP_BUILTIN_APPLY_ARGS ||
          op == TCCIR_OP_BUILTIN_APPLY || op == TCCIR_OP_SET_CHAIN)
      {
        has_vla_or_apply = 1;
        break;
      }
    }
    if (!has_vla_or_apply && tcc_state)
    {
      tcc_state->force_frame_pointer = 0;
      tcc_state->need_frame_pointer = 0;
    }
  }

  return total_changes;
}

/* SP_SAVE-to-slot + LOAD-back becomes a REG-dest SP_SAVE, i.e. `mov dest, sp`. */
int tcc_ir_opt_alloca_load_fwd(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  if (n == 0)
    return 0;

  /* A computed goto (goto *p) lands on a label that backpatching never marks
   * is_jump_target, so a label can be an entry between the SP_SAVE and the
   * LOAD that the flag checks below cannot see (a computed goto enters at a
   * label no jump names, as the CFG builder treats it, ir/cfg.c).  Sync the
   * label indices once and check each candidate pair's window against them.
   * Functions without an IJUMP keep the existing checks: every label they can
   * reach is named by a jump, a switch or an asm goto, which set the flag.
   * (docs/bugs/alloca-load-fwd-computed-goto-entry.md) */
  int has_ijump = (ir_opt_fn_features(ir) & IR_FN_IJUMP) != 0;
  if (has_ijump)
    tcc_ir_label_sync(ir);

  int changes = 0;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *save = &ir->compact_instructions[i];
    if (save->op != TCCIR_OP_VLA_SP_SAVE)
      continue;

    IROperand save_dest = tcc_ir_op_get_dest(ir, save);
    if (irop_get_tag(save_dest) != IROP_TAG_STACKOFF || !irop_is_local(save_dest) ||
        irop_get_vreg(save_dest) != -1)
      continue;
    int32_t slot = irop_get_stack_offset(save_dest);

    /* Skip the dead_vla_struct NOPs, but stop at a jump target: control flow
     * entering a NOP between the SP_SAVE and the LOAD would skip the
     * (rewritten) SP_SAVE, leaving the vreg undefined at that point. */
    int j = i + 1;
    while (j < n && ir->compact_instructions[j].op == TCCIR_OP_NOP &&
           !ir->compact_instructions[j].is_jump_target)
      j++;
    if (j >= n)
      continue;

    IRQuadCompact *ld = &ir->compact_instructions[j];
    if (ld->op != TCCIR_OP_LOAD)
      continue;
    if (ld->is_jump_target)
      continue;

    /* A label resolving into (i, j] is an entry the checks above cannot see:
     * control would reach the window without running the SP_SAVE, and the
     * folded vreg would be undefined there. */
    if (has_ijump)
    {
      int blocked = 0;
      for (int k = 0; k < ir->label_count && !blocked; k++)
      {
        int p = ir->label_pos[IR_LABEL_WORDS * k + 1];
        blocked = p > i && p <= j;
      }
      if (blocked)
        continue;
    }

    IROperand ld_src = tcc_ir_op_get_src1(ir, ld);
    IROperand ld_dest = tcc_ir_op_get_dest(ir, ld);

    if (irop_get_tag(ld_src) != IROP_TAG_STACKOFF || !irop_is_local(ld_src) ||
        irop_get_vreg(ld_src) != -1 || irop_get_stack_offset(ld_src) != slot)
      continue;
    if (irop_is_llocal(ld_src))
      continue;
    /* SP is 32-bit; pairs and sub-word loads would need extension we can't express. */
    if (irop_needs_pair(ld_dest))
      continue;
    if (ld_dest.btype != IROP_BTYPE_INT32 && ld_dest.btype != 0)
      continue;

    /* A deref/spill dest would still be written back to memory. */
    if (irop_get_tag(ld_dest) != IROP_TAG_VREG || ld_dest.is_lval)
      continue;
    int32_t ld_dest_vr = irop_get_vreg(ld_dest);
    if (ld_dest_vr < 0)
      continue;

    /* Any other reader/writer of the slot needs its value to stay in memory. */
    int slot_is_isolated = 1;
    for (int k = 0; k < n && slot_is_isolated; k++)
    {
      if (k == i || k == j)
        continue;
      IRQuadCompact *q = &ir->compact_instructions[k];
      if (q->op == TCCIR_OP_NOP)
        continue;

      if (irop_config[q->op].has_dest)
      {
        IROperand d = tcc_ir_op_get_dest(ir, q);
        if (irop_get_tag(d) == IROP_TAG_STACKOFF && irop_is_local(d) &&
            irop_get_vreg(d) == -1 && irop_get_stack_offset(d) == slot)
        {
          slot_is_isolated = 0;
          break;
        }
      }
      if (irop_config[q->op].has_src1)
      {
        IROperand s = tcc_ir_op_get_src1(ir, q);
        if (operand_reads_slot(s, slot))
        {
          slot_is_isolated = 0;
          break;
        }
      }
      if (irop_config[q->op].has_src2)
      {
        IROperand s = tcc_ir_op_get_src2(ir, q);
        if (operand_reads_slot(s, slot))
        {
          slot_is_isolated = 0;
          break;
        }
      }
    }
    if (!slot_is_isolated)
      continue;

    IROperand new_dest = irop_make_vreg(ld_dest_vr, IROP_BTYPE_INT32);
    tcc_ir_set_dest(ir, i, new_dest);
    ld->op = TCCIR_OP_NOP;

    LOG_IR_GEN("ALLOCA-FWD: VLA_SP_SAVE@%d slot=%d redirected to vreg=%d "
               "(LOAD@%d folded)",
               i, slot, ld_dest_vr, j);
    changes++;
  }

  return changes;
}
