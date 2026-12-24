/*
 *  TCC IR - SSA indexed addressing for dereferenced operands (ssa:deref_indexed)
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

/* A load the frontend folded into an arithmetic operand -- `x + S[i]` is
 * `T <- base ADD (i SHL 2); D <- x ADD T***DEREF***` -- keeps its address
 * arithmetic: `lsl`, `add`, then `ldr [T]` at codegen.  The flat pipeline's
 * deref_indexed_fusion folds the address into the load's addressing mode, but
 * only while the base is a plain register: a base that is a local VARIABLE
 * then (`const u32 *S = key->S;`) is a stack lvalue until SSA promotes it,
 * and once it is a temp nothing looks again.  Blowfish's round function reads
 * all of its S-box entries this way: four instructions per entry where one
 * `ldr r, [base, idx, lsl #2]` does.
 *
 * Here, on SSA form:
 *
 *   S <- i SHL #s                 (s 1..3)               (dead unless read elsewhere)
 *   T <- base ADD S               (single use)        ->  L <- base LOAD_INDEXED i, #s
 *   D <- x OP T***DEREF***                                D <- x OP L
 *
 * and the displacement form `T <- base ADD #k` -> `L <- base LOAD_INDEXED #k`,
 * and the register form `T <- a ADD b` -> `L <- a LOAD_INDEXED b, #0`.
 *
 * The load moves from the consumer up to the ADD, so nothing between them may
 * write memory, branch, or join (ir_range_safe), no instruction between them
 * may define an address-taken vreg (a direct write to a local a pointer can
 * name is not a range hazard), and the ADD's operands must still hold their
 * values there.  Target independent: the indexed forms are
 * LDR [Rn, Rm, LSL #s] / [Rn, #imm] on ARM and (base,index,scale) / disp(base)
 * on x86_64. */

#define USING_GLOBALS

#include "ir.h"
#include "ssa_opt.h"
#include "opt_range.h"
#include "opt_loop_utils.h"
#include "opt_utils.h"
#include "opt_xform.h"

/* The arithmetic consumers a deref operand is folded into. */
static int di_consumer_op(int op)
{
  switch (op) {
  case TCCIR_OP_ADD:
  case TCCIR_OP_SUB:
  case TCCIR_OP_MUL:
  case TCCIR_OP_AND:
  case TCCIR_OP_OR:
  case TCCIR_OP_XOR:
  case TCCIR_OP_SHL:
  case TCCIR_OP_SAR:
  case TCCIR_OP_SHR:
  case TCCIR_OP_CMP:
    return 1;
  default:
    return 0;
  }
}

/* A value read of a register (no dereference, no frame slot). */
static int di_plain_reg(IROperand o)
{
  return irop_get_tag(o) == IROP_TAG_VREG && irop_has_vreg(o) && !o.is_lval && !irop_is_local(o) &&
         !irop_is_llocal(o) && !irop_is_const(o);
}

/* A base the indexed forms take: a register value or a global's address. */
static int di_base_ok(IROperand o)
{
  if (o.is_lval || irop_is_local(o) || irop_is_llocal(o))
    return 0;
  if (irop_get_tag(o) == IROP_TAG_SYMREF)
    return 1;
  return di_plain_reg(o);
}

/* The only definition of TEMP `vr`, an instruction with a single use, or -1. */
static int di_single_def_single_use(IRSSAOptCtx *ctx, int32_t vr)
{
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return -1;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
  if (!vi || ssa_opt_def_total(vi) != 1 || vi->def_instr < 0 || vi->use_count != 1 ||
      vi->uses[0].kind != SSA_USE_INSTR)
    return -1;
  return vi->def_instr;
}

/* Is `op` read-stable anywhere: no vreg, or a TEMP with one definition. */
static int di_single_def(IRSSAOptCtx *ctx, IROperand op)
{
  int32_t vr = irop_has_vreg(op) ? irop_get_vreg(op) : -1;
  if (vr < 0)
    return 1;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr); /* TEMPs only */
  return vi && ssa_opt_def_total(vi) <= 1;
}

/* Does an instruction in (lo, hi) write vreg `vr` itself (not through it)? */
static int di_redefined(TCCIRState *ir, int lo, int hi, int32_t vr)
{
  if (vr < 0)
    return 0;
  for (int j = lo + 1; j < hi; j++) {
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (!irop_config[q->op].has_dest)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (!d.is_lval && irop_has_vreg(d) && irop_get_vreg(d) == vr)
      return 1;
  }
  return 0;
}

/* May the load read `o` at `at` instead of where it was read, at `from`? */
static int di_holds(IRSSAOptCtx *ctx, IROperand o, int from, int at)
{
  int32_t vr = irop_has_vreg(o) ? irop_get_vreg(o) : -1;
  /* An address-taken operand can also be written through a pointer (or by a
   * call) between the two reads, with no instruction naming it as dest:
   * `di_redefined` alone misses `*p = v` for `p == &i`.  Refuse if anything
   * that can write memory runs in between.  A non-address-taken operand
   * changes only by a direct definition, which di_redefined covers. */
  if (vr >= 0 && tcc_ir_vreg_flag_addrtaken_get(ctx->ir, vr) &&
      !ir_range_safe(ctx->ir, from, at,
                     IR_HZ_CALL | IR_HZ_ASM | IR_HZ_MEM_WRITE | IR_HZ_CHAIN |
                         IR_HZ_NONLOCAL | IR_HZ_DEST_LVAL | IR_HZ_DEST_STACKOFF))
    return 0;
  if (di_single_def(ctx, o))
    return 1;
  return !di_redefined(ctx->ir, from, at, vr);
}

static int di_valid_deref_op(IROperand deref)
{
  if (!deref.is_lval || irop_get_tag(deref) != IROP_TAG_VREG || !irop_has_vreg(deref) ||
      irop_is_local(deref) || irop_is_llocal(deref) || deref.is_complex || irop_is_ldouble(deref))
    return 0;
  return deref.btype == IROP_BTYPE_INT8 || deref.btype == IROP_BTYPE_INT16 ||
         deref.btype == IROP_BTYPE_INT32;
}

/* Multi-use `T <- base ADD #k` where every use is a foldable deref operand in
 * the same basic block: insert a LOAD_INDEXED right before each consumer in
 * backward source order (preserving left-to-right volatile order) and NOP ADD. */
static int di_try_multi_imm(IRSSAOptCtx *ctx, int32_t avr)
{
  if (PTR_SIZE == 8 || avr < 0 || TCCIR_DECODE_VREG_TYPE(avr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, avr);
  if (!vi || ssa_opt_def_total(vi) != 1 || vi->def_instr < 0 || vi->use_count <= 1)
    return 0;

  TCCIRState *ir = ctx->ir;
  int add_idx = vi->def_instr;
  IRQuadCompact *aq = &ir->compact_instructions[add_idx];
  if (aq->op != TCCIR_OP_ADD || tcc_ir_barrel_shift_at(ir, aq))
    return 0;

  IROperand a1 = tcc_ir_op_get_src1(ir, aq), a2 = tcc_ir_op_get_src2(ir, aq);
  if (a2.tag != IROP_TAG_IMM32 || a2.is_lval || !di_base_ok(a1))
    return 0;
  int32_t a1_vr = irop_has_vreg(a1) ? irop_get_vreg(a1) : -1;
  int32_t k = (int32_t)irop_get_imm64_ex(ir, a2);
  if (k < -255 || k > 4095)
    return 0;

  typedef struct {
    int idx;
    int side; /* 0,1 = consumer src1/src2; 2 = LOAD src1; 3 = STORE dest */
  } DiUseSite;
  DiUseSite sites[16];
  int nsites = 0;

  /* Every SSA use of avr must be a deref load/store/consumer dominated by
   * add_idx so ADD dies completely without leaving address arithmetic alive. */
  for (int u = 0; u < vi->use_count; u++) {
    if (vi->uses[u].kind != SSA_USE_INSTR)
      return 0;
    int ui = vi->uses[u].idx;
    if (!ctx->cfg || ui == add_idx)
      return 0;
    int b_add = ctx->cfg->instr_to_block[add_idx];
    int b_use = ctx->cfg->instr_to_block[ui];
    IRQuadCompact *uq = &ir->compact_instructions[ui];
    if (tcc_ir_barrel_shift_at(ir, uq))
      return 0;
    if (b_use == b_add) {
      if (ui < add_idx || !di_holds(ctx, a1, add_idx, ui) ||
          !ir_xform_indexed_operands_hold(ir, add_idx, ui, a1_vr, -1))
        return 0;
    } else {
      if (!(irop_get_tag(a1) == IROP_TAG_SYMREF ||
            (a1_vr >= 0 && TCCIR_DECODE_VREG_TYPE(a1_vr) == TCCIR_VREG_TYPE_TEMP &&
             di_single_def(ctx, a1))) ||
          !tcc_ir_cfg_dominates(ctx->cfg, b_add, b_use))
        return 0;
    }

    if (uq->op == TCCIR_OP_LOAD) {
      IROperand ls = tcc_ir_op_get_src1(ir, uq);
      IROperand ld = tcc_ir_op_get_dest(ir, uq);
      if (irop_get_vreg(ls) != avr || !di_valid_deref_op(ls))
        return 0;
      IROperand chk = ld;
      if (!irop_indexed_load_dest(&chk, ls))
        return 0;
      if (nsites >= 16)
        return 0;
      sites[nsites++] = (DiUseSite){ui, 2};
      continue;
    }
    if (uq->op == TCCIR_OP_STORE) {
      IROperand sd = tcc_ir_op_get_dest(ir, uq);
      IROperand ss = tcc_ir_op_get_src1(ir, uq);
      if (irop_get_vreg(sd) != avr || !di_valid_deref_op(sd))
        return 0;
      if (irop_has_vreg(ss) && irop_get_vreg(ss) == avr)
        return 0;
      if (nsites >= 16)
        return 0;
      sites[nsites++] = (DiUseSite){ui, 3};
      continue;
    }
    if (!di_consumer_op(uq->op))
      return 0;

    /* Leave non-volatile RMW byte-clear pairs (`AND T, *avr, #~bits` followed
     * by `STORE *avr, T`) intact so post-SSA rmw_byte_clear collapses to STRB. */
    if (uq->op == TCCIR_OP_AND && tcc_state && TCC_OPT(tcc_state, opt_redundant_store) &&
        !tcc_ir_instr_access_is_volatile(ir, uq)) {
      IROperand as1 = tcc_ir_op_get_src1(ir, uq);
      IROperand as2 = tcc_ir_op_get_src2(ir, uq);
      if (irop_has_vreg(as1) && irop_get_vreg(as1) == avr && di_valid_deref_op(as1) &&
          irop_is_immediate(as2) && !as2.is_lval) {
        uint32_t cleared = ~(uint32_t)irop_get_imm64_ex(ir, as2);
        if (cleared != 0 && (cleared & ~0xffu) == 0) {
          int32_t ad = tcc_ir_op_dest_vreg(ir, uq);
          int j = ui + 1;
          while (j < ir->next_instruction_index && ir->compact_instructions[j].op == TCCIR_OP_NOP)
            j++;
          if (ad >= 0 && j < ir->next_instruction_index) {
            IRQuadCompact *sq = &ir->compact_instructions[j];
            if (sq->op == TCCIR_OP_STORE && !tcc_ir_instr_access_is_volatile(ir, sq) &&
                tcc_ir_op_dest_vreg(ir, sq) == avr && tcc_ir_op_src1_vreg(ir, sq) == ad)
              return 0;
          }
        }
      }
    }

    int matched_in_instr = 0;
    for (int side = 0; side < 2; side++) {
      IROperand op = tcc_ir_op_get_src1_or_2(ir, uq, side != 0);
      if (!irop_has_vreg(op) || irop_get_vreg(op) != avr)
        continue;
      if (!di_valid_deref_op(op))
        return 0;
      IROperand dummy = irop_make_vreg(0, IROP_BTYPE_INT32);
      if (!irop_indexed_load_dest(&dummy, op))
        return 0;
      if (nsites >= 16)
        return 0;
      int duplicate = 0;
      for (int p = 0; p < nsites; p++) {
        if (sites[p].idx == ui && sites[p].side == side) {
          duplicate = 1;
          break;
        }
      }
      if (!duplicate)
        sites[nsites++] = (DiUseSite){ui, side};
      matched_in_instr = 1;
    }
    if (!matched_in_instr)
      return 0;
  }
  if (nsites <= 1)
    return 0;

  /* Sort sites ascending by (idx, side) so backwards iteration preserves order. */
  for (int p = 1; p < nsites; p++) {
    DiUseSite key = sites[p];
    int q = p - 1;
    while (q >= 0 && (sites[q].idx > key.idx || (sites[q].idx == key.idx && sites[q].side > key.side))) {
      sites[q + 1] = sites[q];
      q--;
    }
    sites[q + 1] = key;
  }

  int prev_ui = -1;
  int same_shift = 0;
  int inserted_any = 0;
  for (int s = nsites - 1; s >= 0; s--) {
    int ui = sites[s].idx;
    int side = sites[s].side;
    if (side == 2 || side == 3) {
      IRQuadCompact *lq = &ir->compact_instructions[ui];
      IROperand orig_dest = tcc_ir_op_get_dest(ir, lq);
      IROperand orig_src1 = tcc_ir_op_get_src1(ir, lq);
      IROperand base_clean = a1;
      base_clean.is_lval = 0;
      irop_carry_access_marks(&base_clean, side == 3 ? orig_dest : orig_src1);
      if (side == 2 && !irop_indexed_load_dest(&orig_dest, orig_src1))
        continue;
      if (side == 3)
        irop_indexed_store_val(&orig_src1, orig_dest);
      tcc_ir_pool_ensure(ir, 4);
      if (ir->iroperand_pool_count + 4 > ir->iroperand_pool_capacity)
        return inserted_any ? -1 : 1;
      int pb = ir->iroperand_pool_count;
      for (int m = 0; m < 4; m++)
        tcc_ir_pool_add(ir, IROP_NONE);
      if (side == 3) {
        ir->iroperand_pool[pb + 0] = base_clean;
        ir->iroperand_pool[pb + 1] = orig_src1;
        lq->op = TCCIR_OP_STORE_INDEXED;
      } else {
        ir->iroperand_pool[pb + 0] = orig_dest;
        ir->iroperand_pool[pb + 1] = base_clean;
        lq->op = TCCIR_OP_LOAD_INDEXED;
      }
      ir->iroperand_pool[pb + 2] = irop_make_imm32(0, k, IROP_BTYPE_INT32);
      ir->iroperand_pool[pb + 3] = irop_make_imm32(0, 0, IROP_BTYPE_INT32);
      lq->operand_base = pb;
      continue;
    }
    same_shift = (ui == prev_ui) ? same_shift + 1 : 1;
    prev_ui = ui;
    IROperand deref = tcc_ir_op_get_src1_or_2(ir, &ir->compact_instructions[ui + same_shift - 1], side != 0);
    int32_t lvr = tcc_ir_vreg_alloc_temp(ir);
    if (lvr < 0)
      return inserted_any ? -1 : (s < nsites - 1 ? 1 : 0);
    IROperand dest = irop_make_vreg(lvr, IROP_BTYPE_INT32);
    dest.is_unsigned = deref.is_unsigned;
    if (!irop_indexed_load_dest(&dest, deref))
      continue;

    IROperand base_clean = a1;
    base_clean.is_lval = 0;
    irop_carry_access_marks(&base_clean, deref);
    IROperand idx_op = irop_make_imm32(0, k, IROP_BTYPE_INT32);
    IROperand scale_op = irop_make_imm32(0, 0, IROP_BTYPE_INT32);

    tcc_ir_pool_ensure(ir, 4);
    if (ir->iroperand_pool_count + 4 > ir->iroperand_pool_capacity)
      return inserted_any ? -1 : 1;
    IROperand none = irop_make_none();
    /* Insert at ui+1 then move [ui] to [ui+1] so incoming jumps to ui land on
     * our new LOAD_INDEXED before executing the consumer. */
    if (insert_instr_at(ir, ui + 1, TCCIR_OP_NOP, none, none, none) < 0)
      return inserted_any ? -1 : 1;
    const int fresh = ir->compact_instructions[ui + 1].orig_index;
    ir->compact_instructions[ui + 1] = ir->compact_instructions[ui];
    /* The consumer keeps its orig_index (side tables), the labels stay at ui. */
    tcc_ir_labels_stay(ir, ui);
    if (ir->compact_instructions[ui].orig_index == ir->compact_instructions[ui + 1].orig_index)
      ir->compact_instructions[ui].orig_index = fresh;
    ir->compact_instructions[ui + 1].is_jump_target = 0;
    if (ui < add_idx)
      add_idx++;
    inserted_any = 1;
    int pb = ir->iroperand_pool_count;
    for (int m = 0; m < 4; m++)
      tcc_ir_pool_add(ir, IROP_NONE);
    ir->iroperand_pool[pb + 0] = dest;
    ir->iroperand_pool[pb + 1] = base_clean;
    ir->iroperand_pool[pb + 2] = idx_op;
    ir->iroperand_pool[pb + 3] = scale_op;
    IRQuadCompact *lq = &ir->compact_instructions[ui];
    lq->op = TCCIR_OP_LOAD_INDEXED;
    lq->operand_base = pb;
    lq->line_num = ir->compact_instructions[ui + same_shift].line_num;

    IRQuadCompact *cq = &ir->compact_instructions[ui + same_shift];
    if (side)
      tcc_ir_op_set_src2(ir, cq, dest);
    else
      tcc_ir_op_set_src1(ir, cq, dest);
    tcc_ir_cfg_note_insert(ctx->cfg, ui + 1);
  }

  ir->compact_instructions[add_idx].op = TCCIR_OP_NOP;
  return inserted_any ? -1 : 1;
}

static int di_try(IRSSAOptCtx *ctx, int i, int side)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand deref = tcc_ir_op_get_src1_or_2(ir, q, side != 0);

  if (!di_valid_deref_op(deref))
    return 0;

  int32_t avr = irop_get_vreg(deref);
  if (di_try_multi_imm(ctx, avr))
    return -1; /* inserted instructions shifted CFG/SSA indices; caller rebuilds */
  int add_idx = di_single_def_single_use(ctx, avr);
  if (add_idx < 0 || add_idx >= i)
    return 0;
  IRQuadCompact *aq = &ir->compact_instructions[add_idx];
  if (aq->op != TCCIR_OP_ADD || ctx->cfg->instr_to_block[add_idx] != ctx->cfg->instr_to_block[i])
    return 0;
  /* A shift fused into this ADD's barrel shifter (`base + (i << 4)`) lives in
   * a side table, not in the operands: the indexed form would drop it. */
  if (tcc_ir_barrel_shift_at(ir, aq))
    return 0;
  IROperand a1 = tcc_ir_op_get_src1(ir, aq), a2 = tcc_ir_op_get_src2(ir, aq);

  IROperand base = IROP_NONE, index = IROP_NONE;
  int scale = 0, shl_idx = -1;
  for (int s = 0; s < 2 && shl_idx < 0; s++) {
    IROperand o = s ? a1 : a2, other = s ? a2 : a1;
    if (!di_plain_reg(o) || !di_base_ok(other))
      continue;
    /* The shift may have other readers (GVN shares `i << 1` between `s[i]`
     * and `us[i]`): it stays for them, and dies with its last one. */
    IRSSAVregInfo *svi = ssa_opt_vinfo(ctx, irop_get_vreg(o));
    int d = svi && ssa_opt_def_total(svi) == 1 ? svi->def_instr : -1;
    if (d < 0 || d >= add_idx || ir->compact_instructions[d].op != TCCIR_OP_SHL)
      continue;
    IRQuadCompact *sq = &ir->compact_instructions[d];
    IROperand amt = tcc_ir_op_get_src2(ir, sq), idx = tcc_ir_op_get_src1(ir, sq);
    /* An IMM32 with is_lval is a read of memory at that address, not the
     * shift amount itself (`i << *(int *)ADDR`). */
    if (amt.tag != IROP_TAG_IMM32 || amt.is_lval || !di_plain_reg(idx))
      continue;
    int32_t k = (int32_t)irop_get_imm64_ex(ir, amt);
    /* The indexed load reads `idx` at the ADD, not at the SHL.  di_holds only
     * scans linearly between them, so a redefinition of `idx` after the ADD
     * (e.g. `i++` in a loop body) reaches the ADD again by the back edge,
     * bypassing the SHL, and the load reads the new index.  Refuse when
     * `idx` can change after the SHL (a definition after the SHL,
     * di_single_def cannot tell that for a parameter: vinfo covers TEMPs
     * only; a phi definition; or an address-taken index a store through
     * its address can change) and a jump target lies in (SHL, ADD]: such an
     * entry reaches the ADD without re-executing the SHL.  Without one,
     * every execution of the ADD falls through the SHL, and the linear
     * scan covers the range between them. */
    int32_t idx_vr = irop_get_vreg(idx);
    int idx_changes = tcc_ir_vreg_flag_addrtaken_get(ir, idx_vr);
    if (!idx_changes) {
      IRSSAVregInfo *ivi = ssa_opt_vinfo(ctx, idx_vr);
      if (ivi && ivi->def_phi_block >= 0)
        idx_changes = 1;
    }
    if (!idx_changes) {
      for (int j = d + 1; j < ir->next_instruction_index; j++) {
        IRQuadCompact *dq = &ir->compact_instructions[j];
        /* A STORE_INDEXED/POSTINC dest is an address use, not a write to
         * the named vreg, and an lval dest naming a TEMP writes through
         * that pointer; a non-lval dest, or an lval dest naming a
         * PARAM/VAR slot, writes `idx` itself (a parameter is redefined
         * by `P <-- ... [STORE]`). */
        if (irop_config[dq->op].has_dest && dq->op != TCCIR_OP_STORE_INDEXED &&
            dq->op != TCCIR_OP_STORE_POSTINC) {
          IROperand dd = tcc_ir_op_get_dest(ir, dq);
          if (irop_has_vreg(dd) && irop_get_vreg(dd) == idx_vr &&
              (!dd.is_lval || TCCIR_DECODE_VREG_TYPE(idx_vr) != TCCIR_VREG_TYPE_TEMP)) {
            idx_changes = 1;
            break;
          }
        }
      }
    }
    if (idx_changes) {
      int bypass_entry = 0;
      for (int j = d + 1; j <= add_idx; j++) {
        if (ir->compact_instructions[j].is_jump_target) {
          bypass_entry = 1;
          break;
        }
      }
      if (bypass_entry)
        continue;
    }
    if (k < 1 || k > 3 || !di_holds(ctx, idx, d, add_idx))
      continue;
    shl_idx = d;
    scale = k;
    base = other;
    index = idx;
  }
  if (shl_idx < 0) {
    /* x86_64 ALU instructions read `disp(base)` themselves (`lea; xor (r)`
     * and `mov disp(r); xor` cost the same) and the split value needs a
     * register of its own: rijndael's round +1.3% there. */
    if (PTR_SIZE == 8)
      return 0;
    /* An IMM32 with is_lval is a read of memory at that address, not a
     * constant displacement (`p + *(int *)ADDR`). */
    if (a2.tag == IROP_TAG_IMM32 && !a2.is_lval && di_base_ok(a1)) {
      int32_t k = (int32_t)irop_get_imm64_ex(ir, a2);
      /* Within every target's immediate offset (Thumb-2: +4095 / -255). */
      if (k < -255 || k > 4095)
        return 0;
      base = a1;
      index = irop_make_imm32(0, k, IROP_BTYPE_INT32);
    } else if (di_plain_reg(a1) && di_plain_reg(a2)) {
      base = a1;
      index = a2;
    } else {
      return 0;
    }
  }

  /* The load now happens at the ADD: nothing in between may store, call,
   * branch, join, or touch volatile memory; reading memory is fine.  A direct
   * write to an address-taken local is invisible to the range check (its
   * destination is the VAR vreg, the opcode reads), but the pointer may name
   * that local, so the moved load would read its old value. */
  if (!ir_range_safe(ir, add_idx, i, IR_HZ_ALL & ~(IR_HZ_MEM_READ | IR_HZ_SRC_LVAL | IR_HZ_FLAGS_SET | IR_HZ_FLAGS_READ)) ||
      ir_xform_range_writes_addrtaken(ir, add_idx, i))
    return 0;

  int32_t lvr = tcc_ir_vreg_alloc_temp(ir);
  if (lvr < 0)
    return 0;
  IROperand dest = irop_make_vreg(lvr, IROP_BTYPE_INT32);
  dest.is_unsigned = deref.is_unsigned;
  if (!irop_indexed_load_dest(&dest, deref))
    return 0;

  tcc_ir_pool_ensure(ir, 4);
  int pb = ir->iroperand_pool_count;
  for (int k = 0; k < 4; k++)
    tcc_ir_pool_add(ir, IROP_NONE);
  aq = &ir->compact_instructions[add_idx];
  base.is_lval = 0;
  irop_carry_access_marks(&base, deref);
  ir->iroperand_pool[pb + 0] = dest;
  ir->iroperand_pool[pb + 1] = base;
  ir->iroperand_pool[pb + 2] = index;
  ir->iroperand_pool[pb + 3] = irop_make_imm32(0, scale, IROP_BTYPE_INT32);
  aq->op = TCCIR_OP_LOAD_INDEXED;
  aq->operand_base = pb;

  q = &ir->compact_instructions[i];
  if (side)
    tcc_ir_op_set_src2(ir, q, dest);
  else
    tcc_ir_op_set_src1(ir, q, dest);
  return 1;
}

int ssa_opt_deref_indexed(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  if (!ctx->cfg || !TCC_OPT(tcc_state, opt_indexed_memory))
    return 0;
  int total_changes = 0;
  for (int pass = 0; pass < 8; pass++) {
    int n = ir->next_instruction_index;
    int changes = 0;
    int inserted = 0;
    for (int i = 0; i < n && !inserted; i++) {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_ADD) {
        IROperand d = tcc_ir_op_get_dest(ir, q);
        if (!d.is_lval && irop_has_vreg(d)) {
          int r = di_try_multi_imm(ctx, irop_get_vreg(d));
          if (r < 0) {
            changes++;
            inserted = 1;
            break;
          }
          changes += r;
        }
        continue;
      }
      if (!di_consumer_op(q->op) || tcc_ir_barrel_shift_at(ir, q))
        continue;
      /* Both sides may be derefs: the second one's ADD sits between the first
       * one's and the consumer, and is a plain read once rewritten. */
      for (int side = 0; side < 2; side++) {
        int r = di_try(ctx, i, side);
        if (r < 0) {
          changes++;
          inserted = 1;
          break;
        }
        changes += r;
      }
    }
    if (changes) {
      total_changes += changes;
      tcc_ir_ssa_opt_rebuild(ctx);
    }
    if (!inserted)
      break;
  }
  return total_changes;
}
