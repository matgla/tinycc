/*
 *  TCC IR - Loop unrolling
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


/* Ops with a 4th pool slot at operand_base+3: a multiply-accumulate's
 * accumulator, an indexed access's scale, SELECT's condition code. */
static int unroll_has_op4(int op)
{
  return ir_op_has(op, IROP_A_SLOT3);
}

/* Mark the shifts by a constant that become the operand of the one instruction
 * reading them (`add r, r, s, lsl #6`), and both halves of a rotate; returns how
 * many.  Early in the pipeline they are still instructions of their own. */
static int unroll_fused_shifts(const int *ops, const IROperand *dests, const IROperand *src1s, const IROperand *src2s,
                               int count, uint8_t *fused)
{
  int n = 0;
  memset(fused, 0, count);
#ifdef TCC_TARGET_ARM_THUMB
  for (int r = 0; r < count; r++)
  {
    const int op = ops[r];
    if (op != TCCIR_OP_ADD && op != TCCIR_OP_SUB && op != TCCIR_OP_AND && op != TCCIR_OP_OR && op != TCCIR_OP_XOR)
      continue;
    int def[2] = {-1, -1};
    for (int k = 0; k < 2; k++)
    {
      const IROperand o = k ? src2s[r] : src1s[r];
      const int32_t vr = irop_get_vreg(o);
      if (vr < 0 || o.is_lval || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || irop_is_64bit(o))
        continue;
      int reads = 0, d = -1;
      for (int b = 0; b < count; b++)
      {
        reads += irop_config[ops[b]].has_src1 && irop_get_vreg(src1s[b]) == vr;
        reads += irop_config[ops[b]].has_src2 && irop_get_vreg(src2s[b]) == vr;
        if (irop_config[ops[b]].has_dest && irop_get_vreg(dests[b]) == vr)
          d = b;
      }
      if (reads == 1 && d >= 0 && d < r && !dests[d].is_lval &&
          (ops[d] == TCCIR_OP_SHL || ops[d] == TCCIR_OP_SHR || ops[d] == TCCIR_OP_SAR) && irop_is_immediate(src2s[d]))
        def[k] = d;
    }
    const int rotate = op == TCCIR_OP_OR && def[0] >= 0 && def[1] >= 0 &&
                       irop_get_vreg(src1s[def[0]]) == irop_get_vreg(src1s[def[1]]) &&
                       ops[def[0]] != ops[def[1]] &&
                       irop_get_imm32(src2s[def[0]]) + irop_get_imm32(src2s[def[1]]) == 32;
    if (def[1] >= 0)
      n += !fused[def[1]], fused[def[1]] = 1;
    if (def[0] >= 0 && (rotate || (def[1] < 0 && op != TCCIR_OP_SUB)))
      n += !fused[def[0]], fused[def[0]] = 1;
  }
#else
  (void)ops, (void)dests, (void)src1s, (void)src2s;
#endif
  return n;
}

/* Whether the loop only reads the register o. */
static int unroll_loop_invariant(const int *ops, const IROperand *dests, int count, int32_t iv_vr, IROperand o)
{
  const int32_t vr = irop_get_vreg(o);
  if (vr < 0 || vr == iv_vr || o.is_lval || irop_is_llocal(o))
    return 0;
  for (int b = 0; b < count; b++)
    if (irop_config[ops[b]].has_dest && irop_get_vreg(dests[b]) == vr)
      return 0;
  return 1;
}

/* How many of a body's instructions survive once the IV is a constant: an
 * ALU op or copy computed only from immediates, frame or symbol addresses and
 * earlier foldable values folds away, and so does a load through a foldable
 * address into a const-qualified symbol (a table).  What the loop computes from
 * values it never changes is computed once, and an address a constant away from
 * such a value is the offset of its access.  Everything else is real code in
 * every copy. */
static int unroll_residual_insns(TCCIRState *ir, const int *ops, const IROperand *dests, const IROperand *src1s,
                                 const IROperand *src2s, int count, int32_t iv_vr, const uint8_t *fused, int *table_loads)
{
#define UNROLL_MAX_FOLD 64
  int32_t fold_vr[UNROLL_MAX_FOLD];
  uint8_t fold_tab[UNROLL_MAX_FOLD]; /* the value addresses a const table */
  uint8_t fold_inv[UNROLL_MAX_FOLD]; /* the value is a constant away from an invariant one */
  int nfold = 0, residual = 0;
  for (int b = 0; b < count; b++)
  {
    const int op = ops[b];
    int foldable = 0, tab = 0, inv = 0;
    const IROperand srcs[2] = {src1s[b], src2s[b]};
    const int nsrc = irop_config[op].has_src2 ? 2 : 1;
    if (op == TCCIR_OP_ADD || op == TCCIR_OP_SUB || op == TCCIR_OP_SHL || op == TCCIR_OP_SHR || op == TCCIR_OP_SAR ||
        op == TCCIR_OP_MUL || op == TCCIR_OP_AND || op == TCCIR_OP_OR || op == TCCIR_OP_XOR ||
        op == TCCIR_OP_ASSIGN || op == TCCIR_OP_LOAD || op == TCCIR_OP_LEA)
    {
      foldable = 1;
      for (int k = 0; k < nsrc && foldable; k++)
      {
        IROperand o = srcs[k];
        int32_t vr = irop_get_vreg(o);
        int tag = irop_get_tag(o);
        if (op == TCCIR_OP_LEA)
        {
          /* The address of a frame slot; of a variable it is no constant yet. */
          foldable = vr < 0 && tag == IROP_TAG_STACKOFF;
          continue;
        }
        if (vr == iv_vr && vr >= 0 && !(o.is_lval && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP))
          continue;
        if (vr < 0 && !o.is_lval && (tag == IROP_TAG_IMM32 || tag == IROP_TAG_I64 || tag == IROP_TAG_STACKOFF))
          continue;
        if (vr < 0 && !o.is_lval && tag == IROP_TAG_SYMREF)
        {
          IRPoolSymref *sr = irop_get_symref_ex(ir, o);
          if (sr && sr->sym && (sr->sym->type.t & VT_CONSTANT))
            tab = 1;
          continue;
        }
        int f = -1;
        for (int j = 0; j < nfold; j++)
          if (fold_vr[j] == vr)
            f = j;
        if (f < 0 && op == TCCIR_OP_ADD && !irop_is_64bit(o) &&
            unroll_loop_invariant(ops, dests, count, iv_vr, o))
        {
          foldable = !inv; /* the sum of two is new in no copy, but no offset either */
          inv = 1;
          continue;
        }
        if (vr < 0 || f < 0)
        {
          foldable = 0;
          break;
        }
        if (fold_inv[f] && (op != TCCIR_OP_ADD || inv) && !o.is_lval)
        {
          foldable = 0;
          break;
        }
        inv |= fold_inv[f] && !o.is_lval;
        if (o.is_lval && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP)
        {
          /* A load through a foldable address: folds only from a table. */
          if (!fold_tab[f] || op != TCCIR_OP_LOAD)
            foldable = 0;
          else
            *table_loads = 1;
          continue;
        }
        tab |= fold_tab[f];
      }
    }
    IROperand d = dests[b];
    if (foldable && irop_config[op].has_dest && !d.is_lval && irop_get_vreg(d) >= 0 && nfold < UNROLL_MAX_FOLD)
    {
      fold_vr[nfold] = irop_get_vreg(d);
      fold_tab[nfold] = op == TCCIR_OP_LOAD ? 0 : tab;
      fold_inv[nfold] = inv;
      nfold++;
    }
    else if ((op == TCCIR_OP_ASSIGN || op == TCCIR_OP_LOAD) && irop_get_vreg(src1s[b]) >= 0 &&
             !(src1s[b].is_lval && TCCIR_DECODE_VREG_TYPE(irop_get_vreg(src1s[b])) == TCCIR_VREG_TYPE_TEMP) &&
             !irop_is_llocal(src1s[b]))
      ; /* a register copy: coalesced or a move */
    else if (!fused[b])
    {
      residual++;
      /* `x + *p`: the read is an instruction of its own on the target. */
      if (op != TCCIR_OP_LOAD && op != TCCIR_OP_ASSIGN && op != TCCIR_OP_LEA)
        for (int k = 0; k < nsrc; k++)
          residual += srcs[k].is_lval && irop_get_vreg(srcs[k]) >= 0 &&
                      TCCIR_DECODE_VREG_TYPE(irop_get_vreg(srcs[k])) == TCCIR_VREG_TYPE_TEMP;
    }
  }
  return residual;
#undef UNROLL_MAX_FOLD
}

/* The fused barrel shift on src2 of the instruction numbered ORIG, or 0. */
static uint8_t unroll_src2_shift(TCCIRState *ir, int orig)
{
  if (!ir->barrel_shifts || orig < 0 || orig >= ir->barrel_shifts_len)
    return 0;
  return ir->barrel_shifts[orig];
}

/* V shifted as barrel_shifts encoding ENC says ((type << 5) | amount, type
 * 1 LSL, 2 LSR, 3 ASR, 4 ROR), 32-bit.  0 for an encoding it does not know. */
static int unroll_apply_shift(uint8_t enc, int32_t v, int32_t *out)
{
  unsigned amount = enc & 31u;
  uint32_t x = (uint32_t)v;
  switch (enc >> 5)
  {
  case 1: *out = (int32_t)(x << amount); return 1;
  case 2: *out = (int32_t)(x >> amount); return 1;
  case 3: *out = amount ? (int32_t)((int32_t)x >> amount) : v; return 1;
  case 4: *out = (int32_t)(amount ? (x >> amount) | (x << (32 - amount)) : x); return 1;
  }
  return 0;
}

/* Whether OP is a plain use of a TEMP whose only definition is
 * `T <- GlobalSym` for a const-qualified symbol; *SYMVAL gets that operand. */
static int unroll_const_symbol_temp(TCCIRState *ir, IROperand op, IROperand *symval)
{
  int32_t vr = irop_get_vreg(op);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || op.is_lval || irop_is_llocal(op) ||
      irop_get_tag(op) != IROP_TAG_VREG)
    return 0;
  int defs = 0;
  IROperand src = {0};
  for (int i = 0; i < ir->next_instruction_index && defs < 2; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (irop_get_vreg(d) != vr || !irop_dest_defines_vreg(d))
      continue;
    defs++;
    src = q->op == TCCIR_OP_ASSIGN ? tcc_ir_op_get_src1(ir, q) : (IROperand){0};
  }
  if (defs != 1 || irop_get_tag(src) != IROP_TAG_SYMREF || src.is_lval || irop_get_vreg(src) >= 0)
    return 0;
  IRPoolSymref *sr = irop_get_symref_ex(ir, src);
  if (!sr || !sr->sym || !(sr->sym->type.t & VT_CONSTANT) || irop_get_btype(src) != irop_get_btype(op))
    return 0;
  *symval = src;
  return 1;
}

/* Something between the IV's init and the loop reads the IV -- `int i = 1;
 * int s = i + c; for (; i < 4; i++)` -- other than the pre-loop guard
 * `CMP iv; JUMPIF` that the unroll deletes with it. */
static int unroll_init_read_before_loop(TCCIRState *ir, const InductionVar *iv, int start)
{
  for (int k = iv->init_idx + 1; k < start; k++)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (q->op == TCCIR_OP_CMP && tcc_ir_op_src1_vreg(ir, q) == iv->vreg && k + 1 < start &&
        ir->compact_instructions[k + 1].op == TCCIR_OP_JUMPIF)
      continue;
    if ((irop_config[q->op].has_src1 && tcc_ir_op_src1_vreg(ir, q) == iv->vreg) ||
        (irop_config[q->op].has_src2 && tcc_ir_op_src2_vreg(ir, q) == iv->vreg) ||
        (q->op == TCCIR_OP_MLA && tcc_ir_op_accum_vreg(ir, q) == iv->vreg) ||
        (irop_config[q->op].has_dest && tcc_ir_op_dest_is_lval(ir, q) && tcc_ir_op_dest_vreg(ir, q) == iv->vreg))
      return 1;
  }
  return 0;
}

/* loops/loop_idx let sibling loop records be patched when the IR grows; NULL/0 if unused. */
int try_unroll_loop_ex(TCCIRState *ir, IRLoop *loop, IRLoops *loops, int loop_idx)
{
  LOG_LOOP_OPT("try_unroll_loop: header=%d start=%d end=%d preheader=%d", loop->header_idx, loop->start_idx,
               loop->end_idx, loop->preheader_idx);

  if (loop->end_idx >= 0 && loop->end_idx < ir->next_instruction_index &&
      ir->compact_instructions[loop->end_idx].no_unroll)
  {
    LOG_LOOP_OPT("try_unroll_loop: back-edge marked no_unroll (rerolled), skipping");
    return 0;
  }

  InductionVar ivs[MAX_IV];
  int num_ivs = find_induction_vars_ex(ir, loop, ivs, MAX_IV, 1 /* allow copy-through */);
  if (num_ivs < 1)
  {
    LOG_LOOP_OPT("try_unroll_loop: no IVs found, giving up");
    return 0;
  }

  /* Primary IV = the one in the exit condition; accumulators match the pattern but are body instrs. */
  int cmp_idx, jmpif_idx, limit, cond, exit_target;
  InductionVar *iv = NULL;
  for (int k = 0; k < num_ivs; k++)
  {
    if (find_loop_exit_condition(ir, loop, ivs[k].vreg, &cmp_idx, &jmpif_idx, &limit, &cond, &exit_target))
    {
      iv = &ivs[k];
      break;
    }
  }
  if (!iv)
  {
    LOG_LOOP_OPT("try_unroll_loop: no primary IV (exit condition not found)");
    return 0;
  }

  int trip_count = compute_trip_count(iv->init_val, limit, iv->step, cond);
  if (trip_count <= 0 || trip_count > UNROLL_MAX_TRIP_COUNT)
  {
    LOG_LOOP_OPT("try_unroll_loop: trip_count=%d (invalid or > %d), giving up", trip_count, UNROLL_MAX_TRIP_COUNT);
    return 0;
  }

  int ret = 0;
  size_t _usz = UNROLL_MAX_BODY_INSNS * (3 * sizeof(int) + 4 * sizeof(IROperand));
  char *_ubuf = (char *)tcc_mallocz(_usz);
  char *_up = _ubuf;
  int *body_indices = (int *)_up; _up += UNROLL_MAX_BODY_INSNS * sizeof(int);
  int *body_ops = (int *)_up; _up += UNROLL_MAX_BODY_INSNS * sizeof(int);
  int *body_origs = (int *)_up; _up += UNROLL_MAX_BODY_INSNS * sizeof(int);
  IROperand *body_dests = (IROperand *)_up; _up += UNROLL_MAX_BODY_INSNS * sizeof(IROperand);
  IROperand *body_src1s = (IROperand *)_up; _up += UNROLL_MAX_BODY_INSNS * sizeof(IROperand);
  IROperand *body_src2s = (IROperand *)_up; _up += UNROLL_MAX_BODY_INSNS * sizeof(IROperand);
  IROperand *body_op4s = (IROperand *)_up;

  int has_memory = 0;
  int body_count = collect_body_instructions(ir, loop, iv->vreg, cmp_idx, jmpif_idx, iv->def_idx, body_indices,
                                             UNROLL_MAX_BODY_INSNS, &has_memory);
  if (body_count <= 0 || body_count > UNROLL_MAX_BODY_INSNS)
  {
    LOG_LOOP_OPT("try_unroll_loop: body_count=%d (invalid or > %d), giving up", body_count, UNROLL_MAX_BODY_INSNS);
    goto unroll_cleanup;
  }

  /* The unroll emits trip_count copies of the body, so every collected
   * instruction must execute exactly trip_count times.  The exit test splits
   * the loop's chain in iteration order (wrapping at the header): instructions
   * before it run on every traversal, the exiting one included, those after it
   * on every traversal but the last.  The IV update's side fixes the traversal
   * count -- the test passes trip_count times, and when the update sits after
   * the test the exiting traversal is one more -- so a collected instruction on
   * the other side of the test from the IV update runs one time too many or too
   * few: `while (1) { A; if (i >= 4) break; B; i++; }` runs A five times and B
   * four, while trip_count is 4. */
  {
    int span = loop->end_idx - loop->start_idx + 1;
    int pos_cmp = (cmp_idx - loop->header_idx + span) % span;
    int iv_after_test = ((iv->def_idx - loop->header_idx + span) % span) > pos_cmp;
    for (int b = 0; b < body_count; b++)
    {
      int pos = (body_indices[b] - loop->header_idx + span) % span;
      if ((pos > pos_cmp) != iv_after_test)
      {
        LOG_LOOP_OPT("try_unroll_loop: body instr [%d] is on the other side of the exit test "
                     "from the IV update, giving up", body_indices[b]);
        goto unroll_cleanup;
      }
    }
  }

  int total_insns = trip_count * body_count;
  if (loop->depth > 1 && (trip_count > UNROLL_MAX_INNER_TRIP || total_insns > UNROLL_MAX_INNER_INSNS))
    goto unroll_cleanup;
  if (total_insns > (has_memory ? UNROLL_MAX_RAW_MEM_INSNS : UNROLL_MAX_TOTAL_INSNS))
  {
    LOG_LOOP_OPT("try_unroll_loop: total_insns=%d > %d, giving up", total_insns, UNROLL_MAX_TOTAL_INSNS);
    goto unroll_cleanup;
  }
  for (int b = 0; b < body_count; b++)
  {
    IRQuadCompact *bq = &ir->compact_instructions[body_indices[b]];
    int op = bq->op;
    body_ops[b] = op;
    body_origs[b] = bq->orig_index;
    body_dests[b] = (IROperand){0};
    body_src1s[b] = (IROperand){0};
    body_src2s[b] = (IROperand){0};
    body_op4s[b] = (IROperand){0};
    if (unroll_has_op4(op))
      body_op4s[b] = ir->iroperand_pool[bq->operand_base + 3];
    if (irop_config[op].has_dest)
      body_dests[b] = ir->iroperand_pool[bq->operand_base];
    if (irop_config[op].has_src1)
      body_src1s[b] = ir->iroperand_pool[bq->operand_base + irop_config[op].has_dest];
    if (irop_config[op].has_src2)
      body_src2s[b] = ir->iroperand_pool[bq->operand_base + irop_config[op].has_dest + irop_config[op].has_src1];
  }

  /* A constant table's address hoisted out of the loop (`T <- GlobalSym`,
   * T's only definition) comes back as the symbol in every copy, so the
   * copies' reads are table reads at constant offsets that fold (Zig's
   * MultiArrayList.slice inlined into a big caller: the table addresses are
   * shared, and the loads stayed). */
  for (int b = 0; b < body_count; b++)
  {
    IROperand *srcs[2] = {&body_src1s[b], &body_src2s[b]};
    for (int k = 0; k < 2; k++)
    {
      if (k == 0 ? !irop_config[body_ops[b]].has_src1 : !irop_config[body_ops[b]].has_src2)
        continue;
      IROperand symval;
      /* A src2 carrying a fused barrel shift stays a register. */
      if (k == 1 && unroll_src2_shift(ir, body_origs[b]))
        continue;
      if (unroll_const_symbol_temp(ir, *srcs[k], &symval))
        *srcs[k] = symval;
    }
  }

  uint8_t fused[UNROLL_MAX_BODY_INSNS];
  const int nfused = unroll_fused_shifts(body_ops, body_dests, body_src1s, body_src2s, body_count, fused);
  int table_loads = 0;
  int residual = unroll_residual_insns(ir, body_ops, body_dests, body_src1s, body_src2s, body_count, iv->vreg, fused,
                                       &table_loads);
  int res_cap = table_loads ? UNROLL_MAX_TOTAL_MEM_INSNS : UNROLL_MAX_RESIDUAL_INSNS;
  /* -Os: no larger than the loop it replaces, its test, step and branch included. */
  if (TCC_OPT(tcc_state, optimize_size) && !table_loads && res_cap > body_count - nfused + 4)
    res_cap = body_count - nfused + 4;
  if (trip_count * residual > res_cap)
  {
    LOG_LOOP_OPT("try_unroll_loop: residual after folding too large (%d * %d > %d), giving up", trip_count, residual,
                 res_cap);
    goto unroll_cleanup;
  }

  /* The IV is replaced by a constant in every copy: only as a value.  An IV
   * that is written in the body, or dereferenced as a pointer TEMP, keeps
   * the loop.  (A VAR IV read by LOAD is a plain read; see below.) */
  for (int b = 0; b < body_count; b++)
  {
    IROperand ops[4] = {body_dests[b], body_src1s[b], body_src2s[b], body_op4s[b]};
    for (int k = 0; k < 4; k++)
    {
      if (k == 0 && !irop_config[body_ops[b]].has_dest)
        continue;
      if (irop_get_vreg(ops[k]) != iv->vreg)
        continue;
      if (k == 0 || (ops[k].is_lval && TCCIR_DECODE_VREG_TYPE(iv->vreg) == TCCIR_VREG_TYPE_TEMP))
      {
        LOG_LOOP_OPT("try_unroll_loop: IV written or dereferenced in body, giving up");
        goto unroll_cleanup;
      }
      int32_t shifted;
      uint8_t enc = k == 2 ? unroll_src2_shift(ir, body_origs[b]) : 0;
      if (enc && !unroll_apply_shift(enc, 0, &shifted))
      {
        LOG_LOOP_OPT("try_unroll_loop: IV under an unknown barrel shift, giving up");
        goto unroll_cleanup;
      }
    }
  }

  /* Use only [start_idx..end_idx]; the extended body_instrs can include post-loop instrs. */
  int loop_end = loop->end_idx;

  /* Reserve an explicit exit JUMP when exit_target is not the physical successor of the region. */
  int need_exit_jump = 0;
  {
    int n2 = ir->next_instruction_index;
    int ft = loop_end + 1;
    while (ft < n2 && ir->compact_instructions[ft].op == TCCIR_OP_NOP)
      ft++;
    int et = exit_target;
    while (et < n2 && ir->compact_instructions[et].op == TCCIR_OP_NOP)
      et++;
    if (ft != et)
      need_exit_jump = 1;
  }

  /* Grow the region with NOPs when too small; indices in [start_idx..loop_end] are stable, exit_target must be shifted manually. */
  int avail_slots = loop_end - loop->start_idx + 1;
  int needed_slots = total_insns + 1 + need_exit_jump; /* +1 IV final, +1 exit JUMP */
  /* Only grow the IR for single-loop functions; multi-loop cross-book-keeping leaves regalloc state stale. */
  if (needed_slots > avail_slots && (!loops || loops->num_loops != 1))
    goto unroll_cleanup;
  if (needed_slots > avail_slots)
  {
    int extra = needed_slots - avail_slots;
    int insert_pos = loop_end + 1;
    int orig_end = loop->end_idx;
    IROperand none_op = (IROperand){0};
    for (int k = 0; k < extra; k++)
    {
      if (insert_instr_at(ir, insert_pos, TCCIR_OP_NOP, none_op, none_op, none_op) < 0)
        goto unroll_cleanup;
    }
    loop_end += extra;
    if (exit_target > orig_end)
      exit_target += extra;
    loop->end_idx = loop_end;
    /* Shift sibling loop records past the insertion point, else a later unroll corrupts them. */
    if (loops)
    {
      for (int li = 0; li < loops->num_loops; li++)
      {
        if (li == loop_idx)
          continue;
        IRLoop *other = &loops->loops[li];
        if (other->start_idx < 0)
          continue;
        if (other->start_idx > orig_end)
          other->start_idx += extra;
        if (other->end_idx > orig_end)
          other->end_idx += extra;
        if (other->header_idx > orig_end)
          other->header_idx += extra;
        if (other->preheader_idx > orig_end)
          other->preheader_idx += extra;
      }
      tcc_ir_loops_shift_bodies(loops, 0, loop_idx, orig_end + 1, extra);
    }
  }

  for (int i = loop->start_idx; i <= loop_end; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_JUMP && i != loop->end_idx)
    {
      int64_t jd_imm = tcc_ir_op_dest_imm(ir, q);
      int target = (int)jd_imm;
      if (target < i && target < loop->start_idx)
        goto unroll_cleanup; /* backward jump escaping the loop: nested or malformed */
    }
  }

  LOG_IR_GEN("[UNROLL] Unrolling loop header=%d trip_count=%d body_count=%d", loop->header_idx, trip_count, body_count);

  for (int i = loop->start_idx; i <= loop_end; i++)
    ir->compact_instructions[i].op = TCCIR_OP_NOP;

  if (iv->init_idx >= 0 && !unroll_init_read_before_loop(ir, iv, loop->start_idx))
    ir->compact_instructions[iv->init_idx].op = TCCIR_OP_NOP;

  /* Rotated loops have a dead pre-loop guard CMP+JUMPIF; NOP it since the IV init is now gone. */
  if (iv->init_idx >= 0)
  {
    for (int g = iv->init_idx + 1; g < loop->start_idx; g++)
    {
      IRQuadCompact *gq = &ir->compact_instructions[g];
      if (gq->op == TCCIR_OP_CMP)
      {
        int32_t gsrc1_vr = tcc_ir_op_src1_vreg(ir, gq);
        if (gsrc1_vr == iv->vreg && g + 1 < loop->start_idx)
        {
          IRQuadCompact *gjq = &ir->compact_instructions[g + 1];
          if (gjq->op == TCCIR_OP_JUMPIF)
          {
            LOG_LOOP_OPT("NOP'ing pre-loop guard CMP@%d + JUMPIF@%d", g, g + 1);
            gq->op = TCCIR_OP_NOP;
            gjq->op = TCCIR_OP_NOP;
          }
        }
      }
    }
  }

  /* Rename body-local TEMPs per iteration; otherwise reused TEMP positions make global use-count passes bail. */
#define UNROLL_MAX_RENAME 16
  int rename_old_pos[UNROLL_MAX_RENAME];
  int rename_count = 0;
  for (int b = 0; b < body_count && rename_count < UNROLL_MAX_RENAME; b++)
  {
    int op = body_ops[b];
    if (!irop_config[op].has_dest)
      continue;
    /* These dests are uses (store addresses / param values), not body defs. */
    if (op == TCCIR_OP_STORE || op == TCCIR_OP_STORE_INDEXED || op == TCCIR_OP_STORE_POSTINC ||
        op == TCCIR_OP_FUNCPARAMVAL || op == TCCIR_OP_FUNCPARAMVOID)
      continue;
    int32_t vr = irop_get_vreg(body_dests[b]);
    if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
      continue;
    int pos = TCCIR_DECODE_VREG_POSITION(vr);
    int seen = 0;
    for (int r = 0; r < rename_count; r++)
      if (rename_old_pos[r] == pos) { seen = 1; break; }
    if (seen)
      continue;
    rename_old_pos[rename_count++] = pos;
  }
  /* Reject any TEMP referenced outside the loop body (value escapes); mark it -1. */
  if (rename_count > 0)
  {
    int n_all = ir->next_instruction_index;
    for (int i = 0; i < n_all; i++)
    {
      if (i >= loop->start_idx && i <= loop_end)
        continue;
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP)
        continue;
      for (int slot = 0; slot < 4; slot++)
      {
        IROperand op;
        if (slot == 0)
        {
          if (!irop_config[q->op].has_dest) continue;
          op = tcc_ir_op_get_dest(ir, q);
        }
        else if (slot == 1)
        {
          if (!irop_config[q->op].has_src1) continue;
          op = tcc_ir_op_get_src1(ir, q);
        }
        else if (slot == 3)
        {
          if (!unroll_has_op4(q->op)) continue;
          op = ir->iroperand_pool[q->operand_base + 3];
        }
        else
        {
          if (!irop_config[q->op].has_src2) continue;
          op = tcc_ir_op_get_src2(ir, q);
        }
        int32_t vr = irop_get_vreg(op);
        if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
          continue;
        int pos = TCCIR_DECODE_VREG_POSITION(vr);
        for (int r = 0; r < rename_count; r++)
          if (rename_old_pos[r] == pos) rename_old_pos[r] = -1;
      }
    }
  }

  int write_pos = loop->start_idx;

  for (int k = 0; k < trip_count; k++)
  {
    int rename_new_vreg[UNROLL_MAX_RENAME];
    for (int r = 0; r < rename_count; r++)
      rename_new_vreg[r] = (rename_old_pos[r] < 0) ? -1 : tcc_ir_vreg_alloc_temp(ir);

    for (int b = 0; b < body_count; b++)
    {
      int saved_op = body_ops[b];
      IROperand dest = body_dests[b];
      IROperand src1 = body_src1s[b];
      IROperand src2 = body_src2s[b];
      IROperand op4 = body_op4s[b];

      /* A read that follows the increment in iteration order (from the header,
       * wrapping at the loop end) sees the already-stepped value. */
      int span = loop_end - loop->start_idx + 1;
      int after_inc = ((body_indices[b] - loop->header_idx + span) % span) > ((iv->def_idx - loop->header_idx + span) % span);
      int iv_val = iv->init_val + (k + after_inc) * iv->step;
      IROperand iv_const = irop_make_imm32(-1, iv_val, IROP_BTYPE_INT32);

      if (irop_get_vreg(src1) == iv->vreg)
      {
        IROperand orig_s1 = src1;
        src1 = iv_const;
        /* STORE_INDEXED carries the store width on src1 (same as sccp_set_instr_operands_imm). */
        if (saved_op == TCCIR_OP_STORE_INDEXED) {
          src1.btype = orig_s1.btype;
          src1.is_unsigned = orig_s1.is_unsigned;
        }
        /* `X <- Viv [LOAD]` reads the IV variable: now a constant. */
        if (saved_op == TCCIR_OP_LOAD)
          saved_op = TCCIR_OP_ASSIGN;
      }
      /* A fused barrel shift on src2 (barrel_shifts[orig_index]) applies to
       * the IV there: every consumer ignores a shift on an immediate, so the
       * copy gets the shifted value and no annotation -- `base + (j << 4)`
       * came out as `base + j` (pr93434: stores at t2 + 17, 18, ...). */
      int shift_folded = 0;
      if (irop_get_vreg(src2) == iv->vreg)
      {
        uint8_t enc = unroll_src2_shift(ir, body_origs[b]);
        src2 = iv_const;
        if (enc)
        {
          int32_t v;
          if (!unroll_apply_shift(enc, iv_val, &v))
            goto unroll_cleanup; /* not reached: checked before the loop went */
          src2 = irop_make_imm32(-1, v, IROP_BTYPE_INT32);
          shift_folded = 1;
        }
      }
      if (unroll_has_op4(saved_op) && irop_get_vreg(op4) == iv->vreg)
        op4 = iv_const;

      for (int r = 0; r < rename_count; r++)
      {
        if (rename_old_pos[r] < 0)
          continue;
        int32_t old_pos = rename_old_pos[r];
        int32_t new_vr = rename_new_vreg[r];
        if (irop_config[saved_op].has_dest)
        {
          int32_t vr = irop_get_vreg(dest);
          if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP &&
              TCCIR_DECODE_VREG_POSITION(vr) == old_pos)
            irop_set_vreg(&dest, new_vr);
        }
        {
          int32_t vr = irop_get_vreg(src1);
          if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP &&
              TCCIR_DECODE_VREG_POSITION(vr) == old_pos)
            irop_set_vreg(&src1, new_vr);
        }
        {
          int32_t vr = irop_get_vreg(src2);
          if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP &&
              TCCIR_DECODE_VREG_POSITION(vr) == old_pos)
            irop_set_vreg(&src2, new_vr);
        }
        if (unroll_has_op4(saved_op))
        {
          int32_t vr = irop_get_vreg(op4);
          if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP &&
              TCCIR_DECODE_VREG_POSITION(vr) == old_pos)
            irop_set_vreg(&op4, new_vr);
        }
      }

      while (write_pos <= loop_end && ir->compact_instructions[write_pos].op != TCCIR_OP_NOP)
        write_pos++;

      if (write_pos > loop_end)
        goto unroll_cleanup; /* should not happen: avail_slots check prevents it */

      write_instr_at_nop(ir, write_pos, saved_op, dest, src1, src2);
      if (unroll_has_op4(saved_op))
        tcc_ir_pool_add(ir, op4); /* lands at operand_base + 3 */
      if (!shift_folded)
        tcc_ir_copy_orig_annotations(ir, body_origs[b], ir->compact_instructions[write_pos].orig_index);
      write_pos++;
    }
  }
#undef UNROLL_MAX_RENAME

  /* If the IV is used after the loop, materialize its final value. */
  {
    int iv_used_after = 0;
    for (int i = exit_target; i < ir->next_instruction_index; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP)
        continue;
      if (irop_config[q->op].has_src1)
      {
        int32_t s1_vr = tcc_ir_op_src1_vreg(ir, q);
        if (s1_vr == iv->vreg)
        {
          iv_used_after = 1;
          break;
        }
      }
      if (irop_config[q->op].has_src2)
      {
        int32_t s2_vr = tcc_ir_op_src2_vreg(ir, q);
        if (s2_vr == iv->vreg)
        {
          iv_used_after = 1;
          break;
        }
      }
    }

    if (iv_used_after)
    {
      int iv_final = iv->init_val + trip_count * iv->step;
      IROperand iv_dest = irop_make_vreg(iv->vreg, IROP_BTYPE_INT32);
      IROperand iv_val_op = irop_make_imm32(-1, iv_final, IROP_BTYPE_INT32);

      for (int i = write_pos; i <= loop_end; i++)
      {
        if (ir->compact_instructions[i].op == TCCIR_OP_NOP)
        {
          write_instr_at_nop(ir, i, TCCIR_OP_ASSIGN, iv_dest, iv_val_op, (IROperand){0});
          write_pos = i + 1;
          break;
        }
      }
    }
  }

  /* Emit the exit branch when fall-through misses exit_target; after the IV-final assignment so it's still computed. */
  if (need_exit_jump)
  {
    for (int i = write_pos; i <= loop_end; i++)
    {
      if (ir->compact_instructions[i].op == TCCIR_OP_NOP)
      {
        IROperand exit_dest = irop_make_imm32(-1, exit_target, IROP_BTYPE_INT32);
        write_instr_at_nop(ir, i, TCCIR_OP_JUMP, exit_dest, (IROperand){0}, (IROperand){0});
        if (exit_target >= 0 && exit_target < ir->next_instruction_index)
          ir->compact_instructions[exit_target].is_jump_target = 1;
        break;
      }
    }
  }

  ret = 1;
  if (table_loads)
    ir->unrolled_table_loads = 1;
  /* The copies fill the whole region: an inlined body ending in it is in every one. */
  tcc_ir_frame_scope_widen(ir, loop->start_idx, loop_end);

unroll_cleanup:
  tcc_free(_ubuf);
  return ret;
}
