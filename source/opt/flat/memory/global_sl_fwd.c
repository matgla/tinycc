/*
 *  TCC IR - Store-load forwarding of globals (flat, pre-SSA)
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

#include <limits.h>
#include "ir.h"
#include "opt.h"
#include "opt_engine.h"
#include "opt_du.h"
#include "opt_xform.h"
#include "opt_utils.h"
#include "opt_alias.h"
#include "opt_loop_utils.h"
#include "licm.h"
#include "cfg.h"
#include "core.h"
#include "pool.h"

/* A FUNCCALL whose callee is provably PURE or CONST writes no observable memory
 * (its only stores are to its own stack frame; a store through a pointer param
 * makes the inferred purity IMPURE).  Tracked store-load-forwarding state is
 * therefore valid across such a call.  Same inference LICM trusts to hoist calls
 * out of loops.  Returns 0 for indirect/unknown callees (conservative). */
static int gsl_callee_is_pure(TCCIRState *ir, IRQuadCompact *q)
{
  Sym *sym = tcc_ir_op_src1_sym(ir, q);
  if (!sym)
    return 0;
  int p = tcc_ir_get_func_purity(ir, sym);
  return p == TCC_FUNC_PURITY_PURE || p == TCC_FUNC_PURITY_CONST;
}

/* A variadic call with argc>4 spills args to a stack area of unknown size; forwarding across it is unsound. */
static int ir_has_stack_arg_variadic_call(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *cq = &ir->compact_instructions[i];
    if (cq->op != TCCIR_OP_FUNCCALLVOID && cq->op != TCCIR_OP_FUNCCALLVAL)
      continue;
    Sym *callee = tcc_ir_op_src1_sym(ir, cq);
    if (!callee || !callee->type.ref || callee->type.ref->f.func_type != FUNC_ELLIPSIS)
      continue;
    int argc = TCCIR_DECODE_CALL_ARGC((int)tcc_ir_op_src2_imm(ir, cq));
    if (argc > 4)
      return 1;
  }
  return 0;
}

/* Bytes a global access of this btype touches; unknown shapes count as large. */
static int gsl_btype_bytes(int btype)
{
  int w = ir_opt_store_btype_size_bytes(btype);
  return w ? w : 16;
}

/* Global store-load forwarding: BB-local, forward a STORE to a GlobalSym into later deref uses of it. */
static int tcc_ir_opt_global_sl_fwd__timed(TCCIRState *ir);
int tcc_ir_opt_global_sl_fwd(TCCIRState *ir)
{
  if (tcc_ir_opt_pass_disabled("global_sl_fwd")) return 0;
  int r;
  TCC_PASS_TIMED(r, "global_sl_fwd", tcc_ir_opt_global_sl_fwd__timed(ir));
  return r;
}
static int tcc_ir_opt_global_sl_fwd__timed(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  int changes = 0;

  if (n < 2)
    return 0;
  if (ir->is_variadic || ir_has_stack_arg_variadic_call(ir))
    return 0;

  /* IJUMP (computed goto) targets aren't marked is_jump_target — skip the whole function. */
  if (ir_opt_fn_features(ir) & IR_FN_IJUMP)
    return 0;

#define GSLFWD_MAX_ENTRIES 16
  struct
  {
    Sym *sym;
    int64_t addend;
    int btype;
    int32_t value_vr;   /* vreg holding the stored value, or -1 if immediate */
    int64_t value_imm;  /* immediate value when value_vr == -1 */
    int     imm_is_i32; /* value_imm fits in int32 (else build a fresh i64 pool entry per use) */
  } entries[GSLFWD_MAX_ENTRIES];
  int entry_count = 0;

  /* Recompute actual JUMP/JUMPIF targets (is_jump_target can be stale); only ADD boundaries, never drop. */
  uint8_t *actual_targets = tcc_mallocz((n + 7) / 8);
  for (int t = 0; t < n; t++)
  {
    IRQuadCompact *jq = &ir->compact_instructions[t];
    if (jq->op == TCCIR_OP_JUMP || jq->op == TCCIR_OP_JUMPIF)
    {
      int tg = (int)tcc_ir_op_dest_u_imm32(ir, jq);
      if (tg >= 0 && tg < n)
        actual_targets[tg / 8] |= (1 << (tg % 8));
    }
    else if (jq->op == TCCIR_OP_SWITCH_TABLE)
    {
      int tid = (int)tcc_ir_op_src2_imm(ir, jq);
      if (tid >= 0 && tid < ir->num_switch_tables)
      {
        TCCIRSwitchTable *tbl = &ir->switch_tables[tid];
        for (int s = -1; s < tbl->num_entries; s++)
        {
          int tg = s < 0 ? tbl->default_target : tbl->targets[s];
          if (tg >= 0 && tg < n)
            actual_targets[tg / 8] |= (1 << (tg % 8));
        }
      }
    }
  }

  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    /* Join points (jump targets) clear the state going in -- a NOP can be the target too; the instruction itself
     * is still processed below. */
    if (q->is_jump_target || (actual_targets[i / 8] & (1 << (i % 8))))
      entry_count = 0;
    if (q->op == TCCIR_OP_NOP)
      continue;
    /* What follows an unconditional JUMP is reached only by a jump. */
    if (q->op == TCCIR_OP_JUMP)
    {
      entry_count = 0;
      continue;
    }
    if (q->op == TCCIR_OP_IJUMP || q->op == TCCIR_OP_RETURNVALUE ||
        q->op == TCCIR_OP_RETURNVOID || q->op == TCCIR_OP_SWITCH_TABLE)
    {
      entry_count = 0;
      continue;
    }
    /* Calls may write any global — unless the callee is provably PURE/CONST. */
    if (q->op == TCCIR_OP_FUNCCALLVOID || q->op == TCCIR_OP_FUNCCALLVAL)
    {
      if (!gsl_callee_is_pure(ir, q))
        entry_count = 0;
      continue;
    }

    /* Rewrite tracked-global deref uses before updating the table (skip the store dest). */
    if (q->op != TCCIR_OP_STORE && q->op != TCCIR_OP_STORE_INDEXED && q->op != TCCIR_OP_STORE_POSTINC)
    {
      for (int s = 0; s < 2; s++)
      {
        int has = (s == 0) ? irop_config[q->op].has_src1 : irop_config[q->op].has_src2;
        if (!has)
          continue;
        IROperand u = tcc_ir_op_get_src1_or_2(ir, q, s != 0);
        if (!irop_is_sym(u) || !u.is_lval)
          continue;
        /* A volatile read of the global has to stay a read. */
        if (tcc_ir_access_is_volatile(ir, u))
          continue;
        IRPoolSymref *uref = irop_get_symref_ex(ir, u);
        if (!uref || !uref->sym)
          continue;
        int btype = irop_get_btype(u);
        for (int k = 0; k < entry_count; k++)
        {
          if (entries[k].sym != uref->sym || entries[k].addend != uref->addend ||
              entries[k].btype != btype)
            continue;
          IROperand newop;
          if (entries[k].value_vr >= 0)
          {
            /* Forward only a TEMP vreg — the redefinition scan soundly drops the entry when it is overwritten. */
            if (TCCIR_DECODE_VREG_TYPE(entries[k].value_vr) != TCCIR_VREG_TYPE_TEMP)
              continue;
            newop = irop_make_vreg(entries[k].value_vr, btype);
          }
          else if (entries[k].imm_is_i32)
          {
            newop = irop_make_imm32(-1, (int32_t)entries[k].value_imm, btype);
          }
          else
          {
            uint32_t pool_idx = tcc_ir_pool_add_i64(ir, entries[k].value_imm);
            newop = irop_make_i64(-1, pool_idx, btype);
          }
          newop.is_unsigned = u.is_unsigned;
          if (s == 0)
            tcc_ir_set_src1(ir, i, newop);
          else
            tcc_ir_set_src2(ir, i, newop);
          /* A LOAD whose deref source became a value is now a pure copy — convert to ASSIGN. */
          if (q->op == TCCIR_OP_LOAD && s == 0)
            q->op = TCCIR_OP_ASSIGN;
          changes++;
          break;
        }
      }
    }

    if (q->op == TCCIR_OP_STORE)
    {
      IROperand dest = tcc_ir_op_get_dest(ir, q);
      IROperand src1 = tcc_ir_op_get_src1(ir, q);

      /* STORE to a GlobalSym: refresh that entry. */
      if (irop_is_sym(dest) && dest.is_lval)
      {
        IRPoolSymref *dref = irop_get_symref_ex(ir, dest);
        if (!dref || !dref->sym)
        {
          entry_count = 0;
          continue;
        }
        /* A store kills every tracked value it overlaps, whatever its offset
         * or width; the entry it overwrites exactly is refreshed below. */
        {
          const int64_t dlo = dref->addend, dhi = dref->addend + gsl_btype_bytes(irop_get_btype(dest));
          for (int k = 0; k < entry_count;)
          {
            if (sym_may_same_object(entries[k].sym, dref->sym) &&
                (entries[k].sym != dref->sym || entries[k].addend != dref->addend) && entries[k].addend < dhi && dlo < entries[k].addend + gsl_btype_bytes(entries[k].btype))
              entries[k] = entries[--entry_count];
            else
              k++;
          }
        }
        if (tcc_ir_access_is_volatile(ir, dest))
        {
          /* Don't hand a volatile location's value to later reads; drop any
           * entry it overwrites. */
          for (int k = 0; k < entry_count;)
          {
            if (entries[k].sym == dref->sym && entries[k].addend == dref->addend)
              entries[k] = entries[--entry_count];
            else
              k++;
          }
          continue;
        }
        int dbtype = irop_get_btype(dest);
        /* Track plain value vregs and immediate constants (INT32/INT64); invalidate anything else. */
        int32_t val_vr = irop_get_vreg(src1);
        int store_is_plain_vreg = (val_vr >= 0 && !src1.is_lval && !irop_is_sym(src1));
        int store_is_imm = irop_is_immediate(src1);
        if ((dbtype != IROP_BTYPE_INT32 && dbtype != IROP_BTYPE_INT64) ||
            (!store_is_plain_vreg && !store_is_imm))
        {
          /* still invalidate any existing entry for this sym/addend */
          for (int k = 0; k < entry_count;)
          {
            if (entries[k].sym == dref->sym && entries[k].addend == dref->addend)
              entries[k] = entries[--entry_count];
            else
              k++;
          }
          continue;
        }
        /* Find existing entry to refresh, else append. */
        int found = 0;
        for (int k = 0; k < entry_count; k++)
        {
          if (entries[k].sym == dref->sym && entries[k].addend == dref->addend)
          {
            entries[k].btype = dbtype;
            if (store_is_plain_vreg)
            {
              entries[k].value_vr = val_vr;
              entries[k].value_imm = 0;
              entries[k].imm_is_i32 = 0;
            }
            else
            {
              int64_t v = irop_get_imm64_ex(ir, src1);
              entries[k].value_vr = -1;
              entries[k].value_imm = v;
              entries[k].imm_is_i32 = (v == (int32_t)v);
            }
            found = 1;
            break;
          }
        }
        if (!found && entry_count < GSLFWD_MAX_ENTRIES)
        {
          entries[entry_count].sym = dref->sym;
          entries[entry_count].addend = dref->addend;
          entries[entry_count].btype = dbtype;
          if (store_is_plain_vreg)
          {
            entries[entry_count].value_vr = val_vr;
            entries[entry_count].value_imm = 0;
            entries[entry_count].imm_is_i32 = 0;
          }
          else
          {
            int64_t v = irop_get_imm64_ex(ir, src1);
            entries[entry_count].value_vr = -1;
            entries[entry_count].value_imm = v;
            entries[entry_count].imm_is_i32 = (v == (int32_t)v);
          }
          entry_count++;
        }
        continue;
      }

      /* A local stack store can't alias globals; an unknown pointer write invalidates everything. */
      if (!irop_is_local(dest))
      {
        entry_count = 0;
      }
      continue;
    }
    if (q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC ||
        q->op == TCCIR_OP_BLOCK_COPY)
    {
      /* These could hit any address — invalidate. */
      entry_count = 0;
      continue;
    }

    /* Anything else that may write memory (inline asm, setjmp/apply, ...)
     * invalidates every tracked global; the pass names the ops it understands
     * above and denies the rest. */
    if (ir_op_has(q->op, IR_HZ_MEM_WRITE | IR_HZ_ASM | IR_HZ_NONLOCAL | IR_HZ_CALL))
      entry_count = 0;

    /* Redefining a tracked value vreg drops the entry (immediate entries are vreg-independent). */
    if (irop_config[q->op].has_dest)
    {
      int32_t d_vr = tcc_ir_op_dest_vreg(ir, q);
      if (d_vr >= 0 && !tcc_ir_op_dest_is_lval(ir, q))
      {
        for (int k = 0; k < entry_count;)
        {
          if (entries[k].value_vr >= 0 && entries[k].value_vr == d_vr)
            entries[k] = entries[--entry_count];
          else
            k++;
        }
      }
    }
  }

  tcc_free(actual_targets);
  return changes;
#undef GSLFWD_MAX_ENTRIES
}
