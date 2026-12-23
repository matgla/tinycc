/*
 *  TCC IR - SSA-Aware Register Allocator
 *
 *  Operates directly on SSA-renamed IR with phi nodes.
 *  Replaces the tccls.c linear scan when -fssa-regalloc is enabled.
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

/* SSA register allocator: the entry point (tcc_ir_ssa_regalloc) and
 * spill-driven live-range splitting. */

#include "regalloc_priv.h"

/* Register-allocator helpers and entry point (post-SSA lowering + linear scan). */

/* Undo an address hoist the allocator could not keep in a register.  A
 * global's address (or a pool constant) parked in a TEMP by
 * opt/ssa/memory/global_addr_hoist.c and then spilled costs a store at the
 * definition and a stack reload at every use -- strictly worse than the
 * literal-pool load each use made before the hoist (ispell's pfx_list_chk
 * stored one at entry on every call for a loop that rarely ran).  So the uses
 * of such a temp get their symbol / immediate back and the definition goes.
 * Register needs are unchanged: a spilled value's use reloads into a scratch,
 * the restored operand loads into one.  Only the operand slots the hoists
 * rewrite are restored; a temp that turns up anywhere else stays as it is. */
static int ra_unhoist_op_ok(TccIrOp op)
{
  switch (op) {
  case TCCIR_OP_ADD: case TCCIR_OP_ADC_USE: case TCCIR_OP_ADC_GEN:
  case TCCIR_OP_SUB: case TCCIR_OP_SUBC_USE: case TCCIR_OP_SUBC_GEN:
  case TCCIR_OP_MUL: case TCCIR_OP_MLA: case TCCIR_OP_UMULL: case TCCIR_OP_SMULL:
  case TCCIR_OP_DIV: case TCCIR_OP_UMOD: case TCCIR_OP_IMOD:
  case TCCIR_OP_PDIV: case TCCIR_OP_UDIV:
  case TCCIR_OP_AND: case TCCIR_OP_OR: case TCCIR_OP_XOR:
  case TCCIR_OP_SHL: case TCCIR_OP_SAR: case TCCIR_OP_SHR: case TCCIR_OP_ROR:
  case TCCIR_OP_CMP:
  case TCCIR_OP_LOAD: case TCCIR_OP_STORE:
  case TCCIR_OP_LOAD_INDEXED: case TCCIR_OP_STORE_INDEXED:
  case TCCIR_OP_LEA:
  case TCCIR_OP_FUNCPARAMVAL:
  case TCCIR_OP_RETURNVALUE:
  case TCCIR_OP_ASSIGN:
    return 1;
  default:
    return 0;
  }
}

/* Restore the operands of hoisted entry h and drop its definition.  Returns 1
 * when it did, 0 when the temp turns up somewhere it cannot be restored (or
 * has another definition) and so stays. */
static int ra_unhoist_one(TCCIRState *ir, const IRHoistedAddr *ha)
{
  int n = ir->next_instruction_index;
  int def = -1;
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    for (int slot = 0; slot < 4; slot++) {
      IROperand o;
      if (slot == 0) { if (!irop_config[q->op].has_dest) continue; o = tcc_ir_op_get_dest(ir, q); }
      else if (slot == 1) { if (!irop_config[q->op].has_src1) continue; o = tcc_ir_op_get_src1(ir, q); }
      else if (slot == 2) { if (!irop_config[q->op].has_src2) continue; o = tcc_ir_op_get_src2(ir, q); }
      else { if (!tcc_ir_op_is_mac(q->op)) continue; o = tcc_ir_op_get_accum(ir, q); }
      if (o.tag != IROP_TAG_VREG || irop_get_vreg(o) != ha->vreg)
        continue;
      if (slot == 0 && !o.is_lval && !ir_op_has(q->op, IR_HZ_MEM_WRITE)) {
        if (def >= 0 || q->op != TCCIR_OP_ASSIGN)
          return 0;
        IROperand src = tcc_ir_op_get_src1(ir, q);
        if (ha->sym) {
          IRPoolSymref *sr = irop_get_symref_ex(ir, src);
          if (irop_get_tag(src) != IROP_TAG_SYMREF || src.is_lval || !sr || sr->sym != ha->sym ||
              sr->addend != ha->addend)
            return 0;
        } else if (irop_get_tag(src) != IROP_TAG_IMM32 || src.is_lval || irop_get_imm32(src) != ha->addend) {
          return 0;
        }
        def = i;
        continue;
      }
      if (!ra_unhoist_op_ok(q->op) || (o.is_lval && (!ha->sym || ha->addend != 0)) || o.is_complex)
        return 0;
    }
  }
  if (def < 0)
    return 0;
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || i == def)
      continue;
    for (int slot = 0; slot < 4; slot++) {
      IROperand o;
      if (slot == 0) { if (!irop_config[q->op].has_dest) continue; o = tcc_ir_op_get_dest(ir, q); }
      else if (slot == 1) { if (!irop_config[q->op].has_src1) continue; o = tcc_ir_op_get_src1(ir, q); }
      else if (slot == 2) { if (!irop_config[q->op].has_src2) continue; o = tcc_ir_op_get_src2(ir, q); }
      else { if (!tcc_ir_op_is_mac(q->op)) continue; o = tcc_ir_op_get_accum(ir, q); }
      if (o.tag != IROP_TAG_VREG || irop_get_vreg(o) != ha->vreg)
        continue;
      IROperand nw;
      if (ha->sym) {
        uint32_t sidx = tcc_ir_pool_add_symref(ir, ha->sym, ha->addend, 0);
        nw = irop_make_symref(-1, sidx, o.is_lval, o.is_lval ? o.btype : IROP_BTYPE_PTR);
      } else {
        nw = irop_make_imm32(-1, ha->addend, IROP_BTYPE_INT32);
      }
      nw.is_unsigned = o.is_unsigned;
      if (slot == 0) tcc_ir_op_set_dest(ir, q, nw);
      else if (slot == 1) tcc_ir_op_set_src1(ir, q, nw);
      else if (slot == 2) tcc_ir_op_set_src2(ir, q, nw);
      else tcc_ir_op_set_accum(ir, q, nw);
    }
  }
  ir->compact_instructions[def].op = TCCIR_OP_NOP;
  return 1;
}

/* Between the scan and the spill splitter: every hoisted temp the scan put in
 * a stack slot for its whole range goes back to per-use materialization, and
 * the caller allocates again without it. */
static int ra_unhoist_spilled_intervals(TCCIRState *ir, const SSAInterval *iv, int count)
{
  int changes = 0;
  if (!ir->hoisted_addr_n || tcc_ir_opt_pass_disabled("ra:unhoist_spilled"))
    return 0;
  for (int h = 0; h < ir->hoisted_addr_n; h++) {
    IRHoistedAddr *ha = &ir->hoisted_addr[h];
    if (ha->vreg < 0)
      continue;
    int spilled = 0, found = 0;
    for (int i = 0; i < count; i++)
      if (iv[i].vreg == ha->vreg) {
        found = 1;
        if (iv[i].r0 < 0 && iv[i].stack_location != 0)
          spilled = 1;
      }
    if (found && spilled && ra_unhoist_one(ir, ha)) {
      ha->vreg = -1; /* done */
      changes++;
    }
  }
  return changes;
}

/* The same for values nothing hoisted on purpose but that are just as cheap
 * to recompute: a TEMP with one definition, `T <- #imm` or `T <- &local`
 * (a frame address: stackoff_addr_cse parks one in a register at entry so
 * indexed accesses get a register base).  Spilled for its whole range it
 * costs a store and a reload per use; recomputed it costs a MOV or an
 * `add rX, sp, #off` per use, no memory traffic, and the rescan has one
 * value fewer to fit.  jpeg's encode_mcu_AC_refine reloaded its absvalues[]
 * address from the frame on every coefficient.  Value uses only: a deref
 * through the temp keeps it (the hoisted-address rules above).  Linear in
 * the function: one def census, one legality pass, one rewrite. */
/* Which TEMPs could be recomputed instead of kept: per position, 2 for
 * `T <- #imm`, 3 for `T <- &local`, 0 otherwise -- one definition, a plain
 * ASSIGN, every other reference a value use in an op that takes the operand
 * back.  `want` (nt entries) is filled in place; positions entering with 0
 * are not considered.  *def_idx_out (may be NULL) receives each one's def. */
/* A constant one instruction rebuilds, with no literal-pool load: on Thumb
 * MOVW, or MOV/MVN of a modified immediate (a pool load is a flash read on
 * the boards -- worse than the stack reload it would replace); x86 MOV takes
 * any imm32. */
static int ra_remat_imm_cheap(uint32_t v)
{
#ifdef TCC_TARGET_X86_64
  (void)v;
  return 1;
#else
  if (v <= 0xFFFFu)
    return 1;
  for (int k = 0; k < 2; k++, v = ~v) {
    uint32_t lo = v & 0xFF;
    if (v == (lo | lo << 16) || v == ((lo | lo << 16) << 8) || v == lo * 0x01010101u)
      return 1;
    for (int r = 0; r < 32; r++)
      if (((v << r) | (r ? v >> (32 - r) : 0)) <= 0xFFu)
        return 1;
  }
  return 0;
#endif
}

void ra_remat_census(TCCIRState *ir, uint8_t *want, int **def_idx_out)
{
  const int nt = ir->next_temporary_variable;
  const int n = ir->next_instruction_index;
  /* Every TEMP's definition (-1 none, -2 several or not an ASSIGN): a
   * candidate may be a copy of another temp that holds the value, the shape
   * the spill splitter leaves (`T <- &x; V <- T`). */
  int *def_idx = tcc_malloc(sizeof(int) * (size_t)(nt > 0 ? nt : 1));
  for (int t = 0; t < nt; t++)
    def_idx[t] = -1;
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    int32_t vr = irop_get_vreg(d);
    if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || d.tag != IROP_TAG_VREG || d.is_lval ||
        ir_op_has(q->op, IR_HZ_MEM_WRITE))
      continue;
    int p = TCCIR_DECODE_VREG_POSITION(vr);
    if (p >= nt)
      continue;
    def_idx[p] = (def_idx[p] == -1 && q->op == TCCIR_OP_ASSIGN) ? i : -2;
  }
  for (int t = 0; t < nt; t++) {
    if (!want[t])
      continue;
    want[t] = 0;
    /* follow at most a few copies to the recomputable source */
    int u = t;
    for (int hop = 0; hop < 4 && u >= 0 && def_idx[u] >= 0; hop++) {
      IRQuadCompact *q = &ir->compact_instructions[def_idx[u]];
      IROperand s = tcc_ir_op_get_src1(ir, q);
      if (s.tag == IROP_TAG_IMM32 && !s.is_lval && !irop_is_sym(s) && !s.is_complex &&
          tcc_ir_op_dest_btype(ir, q) == IROP_BTYPE_INT32 && ra_remat_imm_cheap((uint32_t)irop_get_imm32(s))) {
        want[t] = 2;
        break;
      }
      if (s.tag == IROP_TAG_STACKOFF && irop_is_local(s) && !s.is_lval && !irop_is_llocal(s) &&
          irop_get_vreg(s) < 0 && !s.is_complex) {
        want[t] = 3;
        break;
      }
      int32_t sv = irop_get_vreg(s);
      if (s.tag != IROP_TAG_VREG || s.is_lval || sv < 0 || TCCIR_DECODE_VREG_TYPE(sv) != TCCIR_VREG_TYPE_TEMP ||
          TCCIR_DECODE_VREG_POSITION(sv) >= nt || tcc_ir_op_dest_btype(ir, q) != irop_get_btype(s))
        break;
      u = TCCIR_DECODE_VREG_POSITION(sv);
    }
  }
  /* src[t]: the instruction whose src1 is the recomputable operand */
  int *src_idx = tcc_malloc(sizeof(int) * (size_t)(nt > 0 ? nt : 1));
  for (int t = 0; t < nt; t++) {
    src_idx[t] = -1;
    if (want[t] < 2)
      continue;
    int u = t;
    for (int hop = 0; hop < 4; hop++) {
      IROperand s = tcc_ir_op_get_src1(ir, &ir->compact_instructions[def_idx[u]]);
      if (s.tag != IROP_TAG_VREG) {
        src_idx[t] = def_idx[u];
        break;
      }
      u = TCCIR_DECODE_VREG_POSITION(irop_get_vreg(s));
    }
    if (src_idx[t] < 0)
      want[t] = 0;
  }
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    for (int slot = 0; slot < 4; slot++) {
      IROperand o;
      if (slot == 0) { if (!irop_config[q->op].has_dest) continue; o = tcc_ir_op_get_dest(ir, q); }
      else if (slot == 1) { if (!irop_config[q->op].has_src1) continue; o = tcc_ir_op_get_src1(ir, q); }
      else if (slot == 2) { if (!irop_config[q->op].has_src2) continue; o = tcc_ir_op_get_src2(ir, q); }
      else { if (!tcc_ir_op_is_mac(q->op)) continue; o = tcc_ir_op_get_accum(ir, q); }
      int32_t vr = irop_get_vreg(o);
      if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
        continue;
      int p = TCCIR_DECODE_VREG_POSITION(vr);
      if (p >= nt || want[p] < 2 || i == def_idx[p])
        continue;
      if (o.tag != IROP_TAG_VREG || o.is_lval || o.is_complex || !ra_unhoist_op_ok(q->op) ||
          (slot == 0 && !ir_op_has(q->op, IR_HZ_MEM_WRITE)))
        want[p] = 0;
    }
  }
  /* The caller wants each survivor's own definition (dropped) and its source
   * (copied): def_idx_out gets pairs [2t] = def, [2t+1] = source. */
  if (def_idx_out) {
    int *pairs = tcc_malloc(sizeof(int) * 2 * (size_t)(nt > 0 ? nt : 1));
    for (int t = 0; t < nt; t++) {
      pairs[2 * t] = def_idx[t];
      pairs[2 * t + 1] = src_idx[t];
    }
    *def_idx_out = pairs;
  }
  tcc_free(src_idx);
  tcc_free(def_idx);
}

/* Give every reference of the census' survivors its operand back and drop
 * their definitions.  Returns how many temps went. */
static int ra_remat_rewrite(TCCIRState *ir, uint8_t *want)
{
  const int nt = ir->next_temporary_variable;
  const int n = ir->next_instruction_index;
  int *def_idx = NULL;
  ra_remat_census(ir, want, &def_idx);
  int changes = 0;
  for (int t = 0; t < nt; t++)
    changes += want[t] >= 2;
  if (changes) {
    for (int i = 0; i < n; i++) {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP)
        continue;
      for (int slot = 0; slot < 4; slot++) {
        IROperand o;
        if (slot == 0) { if (!irop_config[q->op].has_dest) continue; o = tcc_ir_op_get_dest(ir, q); }
        else if (slot == 1) { if (!irop_config[q->op].has_src1) continue; o = tcc_ir_op_get_src1(ir, q); }
        else if (slot == 2) { if (!irop_config[q->op].has_src2) continue; o = tcc_ir_op_get_src2(ir, q); }
        else { if (!tcc_ir_op_is_mac(q->op)) continue; o = tcc_ir_op_get_accum(ir, q); }
        int32_t vr = irop_get_vreg(o);
        if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
          continue;
        int p = TCCIR_DECODE_VREG_POSITION(vr);
        if (p >= nt || want[p] < 2 || i == def_idx[2 * p])
          continue;
        IROperand nw = tcc_ir_op_get_src1(ir, &ir->compact_instructions[def_idx[2 * p + 1]]);
        nw.is_unsigned = o.is_unsigned;
        if (slot == 0) tcc_ir_op_set_dest(ir, q, nw);
        else if (slot == 1) tcc_ir_op_set_src1(ir, q, nw);
        else if (slot == 2) tcc_ir_op_set_src2(ir, q, nw);
        else tcc_ir_op_set_accum(ir, q, nw);
      }
    }
    for (int t = 0; t < nt; t++)
      if (want[t] >= 2)
        ir->compact_instructions[def_idx[2 * t]].op = TCCIR_OP_NOP;
  }
  tcc_free(def_idx);
  return changes;
}

/* The same for values nothing hoisted on purpose but that are just as cheap
 * to recompute: a TEMP with one definition, `T <- #imm` or `T <- &local`
 * (a frame address: stackoff_addr_cse parks one in a register at entry so
 * indexed accesses get a register base).  Left in a stack slot by the final
 * allocation it costs a store and a reload per use; recomputed it costs a MOV
 * or an `add rX, sp, #off` per use and no memory traffic.  After allocation,
 * not before the splitter: a split temp holding the value across a loop is
 * one recomputation per loop entry instead of one per use (jpeg's
 * encode_mcu_AC_refine's absvalues[] address).  Register needs are unchanged,
 * as for ra_unhoist_spilled_addrs.  Value uses only. */
static void ra_remat_spilled_temps(TCCIRState *ir)
{
  if (tcc_ir_opt_pass_disabled("ra:remat_spilled"))
    return;
  const int nt = ir->next_temporary_variable;
  if (nt <= 0 || ir->temporary_variables_live_intervals_size < nt)
    return;
  uint8_t *want = NULL;
  for (int t = 0; t < nt; t++) {
    IRLiveInterval *iv = &ir->temporary_variables_live_intervals[t];
    if (!((iv->allocation.r0 & PREG_SPILLED) || iv->allocation.offset != 0))
      continue;
    if (iv->allocation.r0 != PREG_NONE && !(iv->allocation.r0 & PREG_SPILLED))
      continue;
    if (iv->addrtaken || iv->is_volatile)
      continue;
    if (!want)
      want = tcc_mallocz((size_t)nt);
    want[t] = 1;
  }
  if (!want)
    return;
  ra_remat_rewrite(ir, want);
  tcc_free(want);
}

/* After allocation: the same for whatever is still spilled (a temp the
 * splitter left in a slot). */
static void ra_unhoist_spilled_addrs(TCCIRState *ir)
{
  if (!ir->hoisted_addr_n || tcc_ir_opt_pass_disabled("ra:unhoist_spilled"))
    return;
  for (int h = 0; h < ir->hoisted_addr_n; h++) {
    IRHoistedAddr *ha = &ir->hoisted_addr[h];
    if (ha->vreg < 0)
      continue;
    IRLiveInterval *iv = tcc_ir_try_get_live_interval(ir, ha->vreg);
    if (!iv || !((iv->allocation.r0 & PREG_SPILLED) || iv->allocation.offset != 0))
      continue;
    if (iv->allocation.r0 != PREG_NONE && !(iv->allocation.r0 & PREG_SPILLED))
      continue;
    if (ra_unhoist_one(ir, ha))
      ha->vreg = -1;
  }
}

/* Mark single-def TEMP intervals whose value is a plain int32 constant as
 * rematerializable: when such a value gets spilled, machine_op recomputes it
 * with `mov reg, #imm` at each use instead of a stack reload — cheaper (no
 * memory) and it removes a spill load per use, directly shrinking the
 * spill-reload traffic that widens tcc's load count vs gcc.  Runs on the final
 * post-allocation IR so the recorded immediate matches what codegen sees. */
static void ra_mark_rematerializable(TCCIRState *ir)
{
  int nt = ir->temporary_variables_live_intervals_size;
  if (nt <= 0)
    return;
  for (int t = 0; t < nt; t++)
    ir->temporary_variables_live_intervals[t].remat_kind = 0;
  /* (position, constant) pairs of the remat temps, by position: a word per
   * temp of the function was alive through code generation, the peak. */
  int remat_cap = 0;
  tcc_free(ir->remat_imm);
  ir->remat_imm = NULL;
  ir->remat_imm_size = 0;

  int n = ir->next_instruction_index;
  int *def_count = tcc_mallocz(nt * sizeof(int));
  int *def_idx = tcc_malloc(nt * sizeof(int));
  for (int t = 0; t < nt; t++)
    def_idx[t] = -1;

  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
      continue;
    int32_t vr = tcc_ir_op_dest_vreg(ir, q);
    if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
      continue;
    int p = TCCIR_DECODE_VREG_POSITION(vr);
    if (p >= nt)
      continue;
    def_count[p]++;
    def_idx[p] = i;
  }

  /* Slot-reading use: an is_lval deref of the value (machine_op reloads it — see
   * the use_llocal path); such an appearance needs the spill store to stay.
   * Includes the DEST (a deref store `*T = x` reads T as the address). */
  uint8_t *needs_slot = tcc_mallocz(nt);
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    for (int slot = 0; slot < 4; slot++) {
      IROperand s;
      if (slot == 0) { if (!irop_config[q->op].has_dest) continue; s = tcc_ir_op_get_dest(ir, q); }
      else if (slot == 1) { if (!irop_config[q->op].has_src1) continue; s = tcc_ir_op_get_src1(ir, q); }
      else if (slot == 2) { if (!irop_config[q->op].has_src2) continue; s = tcc_ir_op_get_src2(ir, q); }
      else { if (!tcc_ir_op_is_mac(q->op)) continue; s = tcc_ir_op_get_accum(ir, q); }
      if (!(s.is_lval && !irop_is_local(s) && !irop_is_llocal(s)))
        continue;
      int32_t vr = irop_get_vreg(s);
      if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
        continue;
      int p = TCCIR_DECODE_VREG_POSITION(vr);
      if (p < nt)
        needs_slot[p] = 1;
    }
  }

  for (int t = 0; t < nt; t++) {
    if (def_count[t] != 1)
      continue;
    IRQuadCompact *dq = &ir->compact_instructions[def_idx[t]];
    if (dq->op != TCCIR_OP_ASSIGN)
      continue;
    if (tcc_ir_op_dest_is_lval(ir, dq) || tcc_ir_op_dest_btype(ir, dq) != IROP_BTYPE_INT32)
      continue;
    IROperand s = tcc_ir_op_get_src1(ir, dq);
    if (s.tag != IROP_TAG_IMM32 || s.is_lval || irop_is_sym(s) || irop_is_local(s) || irop_is_llocal(s))
      continue;
    IRLiveInterval *iv = &ir->temporary_variables_live_intervals[t];
    /* An -Os shared constant (os_const_share): the reload is the point. */
    if (iv->no_remat)
      continue;
    iv->remat_kind = 1;
    if (ir->remat_imm_size == remat_cap)
    {
      remat_cap = remat_cap ? 2 * remat_cap : 16;
      ir->remat_imm = tcc_realloc(ir->remat_imm, sizeof(int32_t) * 2 * remat_cap);
    }
    ir->remat_imm[2 * ir->remat_imm_size] = t;
    ir->remat_imm[2 * ir->remat_imm_size + 1] = irop_get_imm32(s);
    ir->remat_imm_size++;

    /* Do NOT drop the def: rematerialization only happens for the one
     * machine_op operand shape (spilled + need_lval value read, see
     * machine_op.c) — a PARAM src or a plain binop src2 of the spilled temp
     * takes the slot/frame path instead and would read garbage once the
     * def's mov+store is gone (fuzz seed longlong:6393; the LLONG
     * pair classes raised pressure enough to spill the const).  The
     * redundant mov+store for a remat'd spilled constant is noise compared
     * to wrong code. */
    (void)needs_slot;
  }

  tcc_free(needs_slot);
  tcc_free(def_count);
  tcc_free(def_idx);
}

static int ra_split_flag_reader(TccIrOp op)
{
  return ir_op_has(op, IR_HZ_FLAGS_READ);
}

static int ra_split_flag_setter(TccIrOp op)
{
  return ir_op_has(op, IR_HZ_FLAGS_SET);
}

/* A copy lowers to MOV/LDR/STR; a 16-bit MOVS would clobber the flags, so no
 * copy goes where a later flag reader still needs them. */
static int ra_split_flags_live_before(TCCIRState *ir, int i)
{
  int n = ir->next_instruction_index;
  for (int k = i; k < n; k++) {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if (k > i && q->is_jump_target)
      return 0;
    if (ra_split_flag_reader(q->op))
      return 1;
    if (ra_split_flag_setter(q->op))
      return 0;
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_RETURNVALUE || q->op == TCCIR_OP_RETURNVOID)
      return 0;
  }
  return 0;
}

/* Ops a split value must not appear in: operands beyond dest/src1/src2/accum,
 * operands the op also writes, register pairs, or positions the backend pins. */
static int ra_split_op_excluded(TccIrOp op)
{
  switch (op) {
  case TCCIR_OP_LOAD_POSTINC: case TCCIR_OP_STORE_POSTINC: case TCCIR_OP_INLINE_ASM:
  case TCCIR_OP_ASM_INPUT: case TCCIR_OP_ASM_OUTPUT: case TCCIR_OP_CALLSEQ_BEGIN:
  case TCCIR_OP_CALLARG_REG: case TCCIR_OP_CALLARG_STACK: case TCCIR_OP_CALLSEQ_END:
  case TCCIR_OP_SWITCH_TABLE: case TCCIR_OP_SWITCH_LOAD: case TCCIR_OP_IJUMP:
  case TCCIR_OP_BLOCK_COPY: case TCCIR_OP_VLA_ALLOC: case TCCIR_OP_VLA_SP_SAVE:
  case TCCIR_OP_VLA_SP_RESTORE: case TCCIR_OP_SETJMP: case TCCIR_OP_LONGJMP:
  case TCCIR_OP_NL_SETJMP: case TCCIR_OP_NL_LONGJMP: case TCCIR_OP_BUILTIN_APPLY_ARGS:
  case TCCIR_OP_BUILTIN_APPLY: case TCCIR_OP_BUILTIN_RETURN: case TCCIR_OP_SET_CHAIN:
  case TCCIR_OP_INIT_CHAIN_SLOT: case TCCIR_OP_UMAAL: case TCCIR_OP_UMULL: case TCCIR_OP_SMULL:
  case TCCIR_OP_PACK64: case TCCIR_OP_ZEXT: case TCCIR_OP_BFI: case TCCIR_OP_ADC_USE:
  case TCCIR_OP_ADC_GEN: case TCCIR_OP_SUBC_USE: case TCCIR_OP_SUBC_GEN: case TCCIR_OP_RETURN_ADDRESS:
    return 1;
  default:
    return 0;
  }
}

static int ra_split_is_call(TCCIRState *ir, IRQuadCompact *q)
{
  TccIrOp op = q->op;
  if (((op == TCCIR_OP_FUNCCALLVOID || op == TCCIR_OP_FUNCCALLVAL) && !tcc_ir_call_clobbers_nothing(ir, q)) ||
      op == TCCIR_OP_BUILTIN_APPLY || ir_op_is_implicit_call_ra(op) || op == TCCIR_OP_SETJMP ||
      op == TCCIR_OP_NL_SETJMP)
    return 1;
  if (op == TCCIR_OP_BLOCK_COPY)
    return (int)tcc_ir_op_src2_imm(ir, q) >= TCCIR_BLOCK_COPY_MEMCPY_MIN_BYTES;
  return 0;
}

/* How an operand naming a split candidate reads it, and what the fresh temp's
 * operand becomes.  A promoted VAR is referenced either as a plain vreg or
 * through its spill encoding (STACKOFF, is_local + is_lval = its VALUE); a
 * plain vreg with is_lval dereferences the value.  Returns 0 for shapes a
 * temp cannot stand in for (the var's address, double indirection). */
static int ra_split_use_operand(IROperand s, IROperand *out, int32_t to)
{
  if (irop_is_llocal(s) || s.btype == IROP_BTYPE_STRUCT || s.is_complex)
    return 0;
  IROperand t = s;
  if (irop_is_local(s)) {
    if (!s.is_lval)
      return 0; /* address of the var's home */
    t.is_lval = 0;
  } else if (s.tag != IROP_TAG_VREG)
    return 0;
  t.tag = IROP_TAG_VREG;
  t.is_param = 0;
  t.u.imm32 = 0;
  irop_set_vreg(&t, to);
  if (out)
    *out = t;
  return 1;
}

/* Rename every USE of `from` in q (the slots ra_co_ops reads) to `to`. */
static void ra_split_rename_uses(TCCIRState *ir, IRQuadCompact *q, int32_t from, int32_t to)
{
  IROperand s, t;
  if (irop_config[q->op].has_src1) {
    s = tcc_ir_op_get_src1(ir, q);
    if (irop_has_vreg(s) && !irop_is_immediate(s) && irop_get_vreg(s) == from && ra_split_use_operand(s, &t, to))
      tcc_ir_op_set_src1(ir, q, t);
  }
  if (irop_config[q->op].has_src2) {
    s = tcc_ir_op_get_src2(ir, q);
    if (irop_has_vreg(s) && !irop_is_immediate(s) && irop_get_vreg(s) == from && ra_split_use_operand(s, &t, to))
      tcc_ir_op_set_src2(ir, q, t);
  }
  if (tcc_ir_op_is_mac(q->op)) {
    s = tcc_ir_op_get_accum(ir, q);
    if (irop_has_vreg(s) && !irop_is_immediate(s) && irop_get_vreg(s) == from && ra_split_use_operand(s, &t, to))
      tcc_ir_op_set_accum(ir, q, t);
  }
  if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED) {
    s = tcc_ir_op_get_dest(ir, q);
    if (irop_has_vreg(s) && irop_get_vreg(s) == from && ra_split_use_operand(s, &t, to))
      tcc_ir_op_set_dest(ir, q, t);
  }
}

/* The type of a split copy between candidate `a` and its temp `b`: a word,
 * as one register holds -- on x86_64 a 64-bit value is single-register too
 * (tcc_ir_vreg_type_get), and its copies, both ends marked, move all of it. */
static int ra_split_copy_btype(TCCIRState *ir, int32_t a, int32_t b)
{
#ifdef TCC_TARGET_X86_64
  IRLiveInterval *la = tcc_ir_vreg_live_interval(ir, a), *lb = tcc_ir_vreg_live_interval(ir, b);
  if ((la && (la->is_llong || (la->is_float && la->is_double))) ||
      (lb && (lb->is_llong || (lb->is_float && lb->is_double))))
  {
    tcc_ir_vreg_type_set_64bit(ir, a);
    tcc_ir_vreg_type_set_64bit(ir, b);
    return IROP_BTYPE_INT64;
  }
#else
  (void)ir, (void)a, (void)b;
#endif
  return IROP_BTYPE_INT32;
}

/* Make q, the single-register def of candidate `from`, write `to` instead.  A
 * STORE-form def (a promoted VAR's spill-encoded store, or a temp's in-place
 * store) becomes the ASSIGN it stands for: same dest/src1 layout. */
static void ra_split_rename_def(TCCIRState *ir, IRQuadCompact *q, int32_t from, int32_t to)
{
  IROperand d = tcc_ir_op_get_dest(ir, q);
  if (q->op == TCCIR_OP_STORE) {
    IROperand t;
    memset(&t, 0, sizeof t);
    t.tag = IROP_TAG_VREG;
    t.btype = ra_split_copy_btype(ir, from, to);
    irop_set_vreg(&t, to);
    q->op = TCCIR_OP_ASSIGN;
    tcc_ir_op_set_dest(ir, q, t);
    return;
  }
  irop_set_vreg(&d, to);
  tcc_ir_op_set_dest(ir, q, d);
}

/* Insert the planned copies (sorted by `before`, skip-copies first) into the
 * instruction stream, remapping branch and switch targets. */
static void ra_split_insert(TCCIRState *ir, RaSplitCopy *cp, int ncp)
{
  tcc_ir_label_sync(ir);
  int old_n = ir->next_instruction_index;
  int new_cap = old_n + ncp + 16;
  IRQuadCompact *ni = tcc_hot_mallocz(new_cap * sizeof(IRQuadCompact));
  int *old_to_new = tcc_malloc((old_n + 1) * sizeof(int));
  while (ir->iroperand_pool_count + 2 * ncp > ir->iroperand_pool_capacity) {
    int nc = tcc_ir_pool_capacity_for(ir->iroperand_pool_capacity, ir->iroperand_pool_count + 2 * ncp);
    ir->iroperand_pool = tcc_hot_realloc(ir->iroperand_pool, nc * sizeof(IROperand));
    ir->iroperand_pool_capacity = nc;
  }
  int wp = 0, c = 0;
  for (int i = 0; i <= old_n; i++) {
    int landing = -1;
    int line = i < old_n ? ir->compact_instructions[i].line_num : 0;
    for (; c < ncp && cp[c].before == i; c++) {
      IROperand d, s;
      memset(&d, 0, sizeof d);
      memset(&s, 0, sizeof s);
      irop_set_vreg(&d, cp[c].dest);
      d.tag = IROP_TAG_VREG;
      d.btype = cp[c].btype;
      d.is_unsigned = cp[c].is_unsigned;
      irop_set_vreg(&s, cp[c].src);
      s.tag = IROP_TAG_VREG;
      s.btype = cp[c].btype;
      s.is_unsigned = cp[c].is_unsigned;
      int pb = ir->iroperand_pool_count;
      ir->iroperand_pool[pb] = d;
      ir->iroperand_pool[pb + 1] = s;
      ir->iroperand_pool_count += 2;
      if (cp[c].land && landing < 0)
        landing = wp;
      ni[wp].op = TCCIR_OP_ASSIGN;
      ni[wp].operand_base = pb;
      ni[wp].line_num = line;
      ni[wp].orig_index = tcc_ir_fresh_orig_index(ir);
      wp++;
    }
    if (i == old_n) {
      old_to_new[i] = landing >= 0 ? landing : wp;
      break;
    }
    ni[wp] = ir->compact_instructions[i];
    old_to_new[i] = landing >= 0 ? landing : wp;
    if (landing >= 0 && ni[wp].is_jump_target) {
      ni[wp].is_jump_target = 0;
      ni[landing].is_jump_target = 1;
    }
    wp++;
  }
  for (int i = 0; i < wp; i++) {
    IRQuadCompact *q = &ni[i];
    if (q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF)
      continue;
    IROperand dest = ir->iroperand_pool[q->operand_base];
    int t = (int)irop_get_imm64_ex(ir, dest);
    if (t >= 0 && t <= old_n) {
      dest.u.imm32 = old_to_new[t];
      ir->iroperand_pool[q->operand_base] = dest;
    }
  }
  for (int t = 0; t < ir->num_switch_tables; t++) {
    TCCIRSwitchTable *table = &ir->switch_tables[t];
    for (int ti = 0; ti < table->num_entries; ti++)
      if (table->targets[ti] >= 0 && table->targets[ti] <= old_n)
        table->targets[ti] = old_to_new[table->targets[ti]];
    if (table->default_target >= 0 && table->default_target <= old_n)
      table->default_target = old_to_new[table->default_target];
  }
  tcc_hot_free(ir->compact_instructions);
  ir->compact_instructions = ni;
  ir->compact_instructions_size = new_cap;
  ir->next_instruction_index = wp;
  tcc_ir_frame_scope_remap(ir, old_to_new, old_n, wp);
  tcc_free(old_to_new);
}

static int ra_split_copy_cmp(const void *a, const void *b)
{
  const RaSplitCopy *x = a, *y = b;
  if (x->before != y->before)
    return x->before < y->before ? -1 : 1;
  if (x->land != y->land)
    return x->land - y->land; /* skip-copies (end of the previous block) first */
  /* A loop group's entry copy `T <- V` and a def group's loop-forced write-
   * back `V <- T2` share an insertion point when the loop's entry edge falls
   * through right after the def (before == d+1 == header start): the entry
   * copy reads the value the write-back stores, so it sorts last. */
  if (x->entry != y->entry)
    return x->entry - y->entry;
  return 0;
}

/* The def of candidate `v` at q, or 0 when q does not define it.  2: a
 * STORE-form def (rewritten to ASSIGN when split).  -1: a def shape the split
 * cannot rename (narrow, address, pair, excluded op). */
static int ra_split_def_kind(TCCIRState *ir, IRQuadCompact *q, int32_t v)
{
  if (!irop_config[q->op].has_dest)
    return 0;
  IROperand d = tcc_ir_op_get_dest(ir, q);
  if (!irop_has_vreg(d) || irop_get_vreg(d) != v)
    return 0;
  int vt = TCCIR_DECODE_VREG_TYPE(v);
  if (q->op == TCCIR_OP_STORE) {
    if (irop_get_btype(d) != IROP_BTYPE_INT32 || d.is_complex)
      return -1;
    /* promoted VAR through its spill encoding: STORE StackLoc(V) = V's def */
    if (vt == TCCIR_VREG_TYPE_VAR && d.tag == IROP_TAG_STACKOFF && irop_is_local(d) && d.is_lval && !irop_is_llocal(d))
      return 2;
    /* a temp's in-place def (SSA renaming of a promoted var's slot store) */
    if (vt == TCCIR_VREG_TYPE_TEMP && d.tag == IROP_TAG_VREG && !d.is_lval && !irop_is_local(d) && !irop_is_llocal(d))
      return 2;
    return 0; /* a store THROUGH the value: a use, classified by the caller */
  }
  if (q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC)
    return 0;
  int bt = irop_get_btype(d);
  if (ra_split_op_excluded(q->op) || d.tag != IROP_TAG_VREG || d.is_lval || irop_is_local(d) || irop_is_llocal(d) ||
      d.is_complex || !(bt == IROP_BTYPE_INT32 || bt == IROP_BTYPE_INT8 || bt == IROP_BTYPE_INT16))
    return -1;
  return 1;
}

/* Where a copy can go at the end of the block [start, term], term its JUMP or
 * JUMPIF: before the terminator, or before the flag setter that feeds a
 * conditional one (a 16-bit MOVS would clobber the flags).  *land is set when
 * that point is the block's jump-target start, so every entry runs the copy.
 * -1: no such point. */
static int ra_split_lt_point(TCCIRState *ir, int start, int term, int *land)
{
  int at = term;
  if (ra_split_flags_live_before(ir, at)) {
    at = -1;
    for (int k = term - 1; k >= start; k--) {
      TccIrOp op = ir->compact_instructions[k].op;
      if (ra_split_flag_setter(op)) {
        at = k;
        break;
      }
      if (op != TCCIR_OP_NOP && ra_split_flag_reader(op))
        return -1;
    }
    if (at < 0 || ra_split_flags_live_before(ir, at) || ra_split_flag_reader(ir->compact_instructions[at].op))
      return -1;
  }
  if (ir->compact_instructions[at].is_jump_target) {
    if (at != start)
      return -1;
    *land = 1;
  }
  return at;
}

/* member[] = the natural loop of header h: h and every block that reaches one
 * of its back edges without passing h.  All back edges, not one: a loop with
 * several latches (`continue`) holds the blocks of each, and a split that saw
 * only one latch's blocks would miss a def on another latch's path.  Returns
 * the block count. */
static int ra_loop_members(IRCFG *cfg, int h, uint8_t *member, int *walk)
{
  const int nb = cfg->num_blocks;
  int sp = 0, cnt = 1;
  memset(member, 0, (size_t)nb);
  member[h] = 1;
  for (int pi = 0; pi < cfg->blocks[h].num_preds; pi++) {
    int p = cfg->blocks[h].preds[pi];
    if (p >= 0 && p < nb && !member[p] && tcc_ir_cfg_dominates(cfg, h, p)) {
      member[p] = 1;
      walk[sp++] = p;
      cnt++;
    }
  }
  while (sp > 0) {
    IRBasicBlock *pb = &cfg->blocks[walk[--sp]];
    for (int pi = 0; pi < pb->num_preds; pi++) {
      int p = pb->preds[pi];
      if (p >= 0 && p < nb && !member[p]) {
        member[p] = 1;
        walk[sp++] = p;
        cnt++;
      }
    }
  }
  return cnt;
}

/* Most uses a live-through split may rename: with the store at the split
 * point they cost one block execution each, against at least one reload per
 * iteration of the loop (4x weight, see ra_build_intervals). */
#define RA_LIVE_THROUGH_MAX_RELOADS 3

/* Whether a block ending in OP reaches the next block by falling through.  A
 * switch table or computed jump never does, even when the target it enters
 * is laid out right after it (switch_head puts the first case body there): a
 * loop-entry copy placed "on the fall-through edge" at the header's start is
 * then skipped by the table, whose target moves past it with the header --
 * ghostscript's mem_true24_fill_rectangle stored an unloaded stack argument. */
static int ra_term_falls_through(TccIrOp op)
{
  return op != TCCIR_OP_SWITCH_TABLE && op != TCCIR_OP_IJUMP;
}

/* What ra_split_spilled may split. */
enum {
  RA_SPLIT_ALL,    /* the first round: every group */
  RA_SPLIT_LOOPS,  /* the rescan: loop groups only */
  RA_SPLIT_PARKED, /* a hoisted constant or address found no register: only make
                    * room for it, by the live-through group */
};

/* Whether `v` holds an address or pool constant parked before a loop
 * (opt/ssa/memory/global_addr_hoist.c). */
static int ra_is_hoisted(const TCCIRState *ir, int32_t v)
{
  for (int h = 0; h < ir->hoisted_addr_n; h++)
    if (ir->hoisted_addr[h].vreg == v)
      return 1;
  return 0;
}

/* The instructions [*lmin, *lmax] the loop's blocks lie in, and whether some
 * register the scan hands out is free across all of them. */
static int ra_loop_has_free_reg(const IRCFG *cfg, const uint8_t *member, const SSAInterval *intervals, int count,
                                int *lmin, int *lmax)
{
  *lmin = cfg->num_instrs;
  *lmax = -1;
  for (int bi = 0; bi < cfg->num_blocks; bi++) {
    if (!member[bi])
      continue;
    if (cfg->blocks[bi].start_idx < *lmin)
      *lmin = cfg->blocks[bi].start_idx;
    if (cfg->blocks[bi].end_idx - 1 > *lmax)
      *lmax = cfg->blocks[bi].end_idx - 1;
  }
  uint32_t used = 0, busy = 0;
  for (int i = 0; i < count; i++) {
    const SSAInterval *iv = &intervals[i];
    if (iv->reg_type != LS_REG_TYPE_INT)
      continue;
    uint32_t m = (iv->r0 >= 0 && iv->r0 < 32 ? 1u << iv->r0 : 0) | (iv->r1 >= 0 && iv->r1 < 32 ? 1u << iv->r1 : 0);
    used |= m;
    if (iv->start <= (uint32_t)*lmax && iv->end >= (uint32_t)*lmin)
      busy |= m;
  }
  return (used & ~busy) != 0;
}

/* Returns the number of IR edits (0: IR untouched). */
static int ra_split_spilled(TCCIRState *ir, IRCFG *cfg, SSAInterval *intervals, int count, int max_vreg_pos,
                            const int *call_prefix, int mode)
{
  const int loop_only = mode != RA_SPLIT_ALL;
  int n = ir->next_instruction_index;
  (void)cfg; /* may predate the flat edits after phi resolution; built fresh below */
  if (n <= 0 || !call_prefix)
    return 0;
  if (ir->func_has_label_addr || ir->inline_asm_count > 0 || tcc_ir_calls_returns_twice(ir))
    return 0;

  int tbl = 4 * (max_vreg_pos > 0 ? max_vreg_pos : 1);
  int *cand = tcc_malloc(sizeof(int) * tbl);
  for (int i = 0; i < tbl; i++)
    cand[i] = -1;
  int ncand = 0;
  int32_t *cvreg = tcc_malloc(sizeof(int32_t) * (count > 0 ? count : 1));
#define SPLIT_IDX(vr) (TCCIR_DECODE_VREG_TYPE(vr) * max_vreg_pos + TCCIR_DECODE_VREG_POSITION(vr))
#define SPLIT_CAND(vr) ((vr) >= 0 && SPLIT_IDX(vr) >= 0 && SPLIT_IDX(vr) < tbl ? cand[SPLIT_IDX(vr)] : -1)
  for (int i = 0; i < count; i++) {
    SSAInterval *iv = &intervals[i];
    if (iv->stack_location == 0 || iv->r0 >= 0 || iv->addrtaken || iv->is_volatile ||
        iv->reg_type != LS_REG_TYPE_INT || iv->precolored >= 0)
      continue;
    int t = TCCIR_DECODE_VREG_TYPE(iv->vreg);
    /* PARAMs carry no def instruction (their value arrives at entry), so the
     * def/reload groups cannot split them -- but the loop group below can:
     * an entry-edge `T <- P` reads the param's home slot like any reload.
     * cparam[c] keeps the def/reload groups skipping exactly the candidates
     * the old `is_param` filter excluded. */
    if (t != TCCIR_VREG_TYPE_TEMP && t != TCCIR_VREG_TYPE_VAR && t != TCCIR_VREG_TYPE_PARAM)
      continue;
    IRLiveInterval *li = tcc_ir_vreg_live_interval(ir, iv->vreg);
    // Aggregate parameters name memory; their field loads cannot share one scalar copy.
    if (!li || li->addrtaken || li->is_volatile || li->is_lvalue || li->is_struct ||
        tcc_ir_vreg_is_ignored(ir, iv->vreg))
      continue;
    int idx = SPLIT_IDX(iv->vreg);
    if (idx < 0 || idx >= tbl)
      continue;
    cand[idx] = ncand;
    cvreg[ncand++] = iv->vreg;
  }
  uint8_t *cparam = tcc_mallocz((size_t)ncand);
  for (int c = 0; c < ncand; c++)
    cparam[c] = (TCCIR_DECODE_VREG_TYPE(cvreg[c]) == TCCIR_VREG_TYPE_PARAM);
  /* Members of a graph-coalesced class share their class's slot, so only the
   * loop group may split them: an entry copy reads the slot where the member
   * is live, which the coalescer already guarantees holds the member's value
   * (members never interfere), and nothing else is renamed.  The def/reload
   * groups rename defs and place write-backs, which a shared slot cannot take.
   * A previous round's loop-split temp is never loop-split again: it spilled
   * because the loop itself is over pressure, and another entry copy only
   * moves the same reload.  cloop[c]: loop group only; cnoloop[c]: never. */
  uint8_t *cloop = tcc_mallocz((size_t)ncand);
  uint8_t *cnoloop = tcc_mallocz((size_t)ncand);
  for (int i = 0; i < count; i++) {
    int c = SPLIT_CAND(intervals[i].vreg);
    if (c < 0 || cvreg[c] != intervals[i].vreg)
      continue;
    if (intervals[i].coalesce_to >= 0 || intervals[i].co_member)
      cloop[c] = 1;
    IRLiveInterval *li = tcc_ir_vreg_live_interval(ir, intervals[i].vreg);
    if (li && li->loop_split)
      cnoloop[c] = 1;
  }
  if (ncand == 0) {
    tcc_free(cand);
    tcc_free(cvreg);
    tcc_free(cparam);
    tcc_free(cloop);
    tcc_free(cnoloop);
    return 0;
  }
  /* Live-through candidates (see the live-through group below): values that
   * kept a register, appended after the spilled ones -- c >= nspilled.  Only
   * that group reads them; a coalesced class is out (its slot or register
   * carries several vregs), as is anything the scan pinned. */
  const int nspilled = ncand;
  const int lt_on = TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:loop_split") &&
                    !tcc_ir_opt_pass_disabled("ra:live_through");
  uint32_t *cstart = NULL, *cend = NULL;
  if (lt_on) {
    cstart = tcc_malloc(sizeof(uint32_t) * (count > 0 ? count : 1));
    cend = tcc_malloc(sizeof(uint32_t) * (count > 0 ? count : 1));
    for (int i = 0; i < count; i++) {
      SSAInterval *iv = &intervals[i];
      if (iv->stack_location != 0 || iv->r0 < 0 || iv->r1 >= 0 || iv->addrtaken || iv->is_volatile ||
          iv->reg_type != LS_REG_TYPE_INT || iv->precolored >= 0 || iv->coalesce_to >= 0 || iv->co_member ||
          iv->loop_phi_locked || iv->reg_shared)
        continue;
      int t = TCCIR_DECODE_VREG_TYPE(iv->vreg);
      if (t != TCCIR_VREG_TYPE_TEMP && t != TCCIR_VREG_TYPE_VAR && t != TCCIR_VREG_TYPE_PARAM)
        continue;
      IRLiveInterval *li = tcc_ir_vreg_live_interval(ir, iv->vreg);
      if (!li || li->addrtaken || li->is_volatile || li->is_lvalue || li->is_struct ||
          tcc_ir_vreg_is_ignored(ir, iv->vreg))
        continue;
      int idx = SPLIT_IDX(iv->vreg);
      if (idx < 0 || idx >= tbl || cand[idx] >= 0)
        continue;
      cand[idx] = ncand;
      cstart[ncand] = iv->start;
      cend[ncand] = iv->end;
      cvreg[ncand++] = iv->vreg;
    }
    if (ncand > nspilled) {
      cparam = tcc_realloc(cparam, (size_t)ncand);
      cloop = tcc_realloc(cloop, (size_t)ncand);
      cnoloop = tcc_realloc(cnoloop, (size_t)ncand);
      for (int c = nspilled; c < ncand; c++)
        cparam[c] = TCCIR_DECODE_VREG_TYPE(cvreg[c]) == TCCIR_VREG_TYPE_PARAM;
      memset(cloop + nspilled, 0, (size_t)(ncand - nspilled));
      memset(cnoloop + nspilled, 0, (size_t)(ncand - nspilled));
    }
  }
  cfg = tcc_ir_cfg_build(ir);
  if (!cfg || !cfg->instr_to_block || cfg->num_instrs < n) {
    if (cfg)
      tcc_ir_cfg_free(cfg);
    tcc_free(cand);
    tcc_free(cvreg);
    tcc_free(cparam);
    tcc_free(cloop);
    tcc_free(cnoloop);
    tcc_free(cstart);
    tcc_free(cend);
    return 0;
  }
  tcc_ir_cfg_compute_dominators(cfg);

  uint8_t *bad = tcc_mallocz(ncand);
  int *nuse = tcc_mallocz(sizeof(int) * (ncand + 1));
  int *ndef = tcc_mallocz(sizeof(int) * (ncand + 1));

  /* Paired CALL of every FUNCPARAMVAL (see ra_build_intervals). */
  int *param_call = tcc_malloc(sizeof(int) * n);
  {
    int max_cid = -1;
    for (int i = 0; i < n; i++) {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_FUNCCALLVOID || q->op == TCCIR_OP_FUNCCALLVAL) {
        int ccid = TCCIR_DECODE_CALL_ID(tcc_ir_op_src2_imm(ir, q));
        if (ccid > max_cid)
          max_cid = ccid;
      }
    }
    int *next_call = max_cid >= 0 ? tcc_malloc(sizeof(int) * (max_cid + 1)) : NULL;
    for (int k = 0; k <= max_cid; k++)
      next_call[k] = -1;
    for (int i = n - 1; i >= 0; i--) {
      IRQuadCompact *q = &ir->compact_instructions[i];
      param_call[i] = -1;
      if (q->op == TCCIR_OP_FUNCCALLVOID || q->op == TCCIR_OP_FUNCCALLVAL) {
        int ccid = TCCIR_DECODE_CALL_ID(tcc_ir_op_src2_imm(ir, q));
        if (ccid >= 0 && ccid <= max_cid)
          next_call[ccid] = i;
      } else if (q->op == TCCIR_OP_FUNCPARAMVAL && next_call) {
        int cid = TCCIR_DECODE_CALL_ID(tcc_ir_op_src2_imm(ir, q));
        if (cid >= 0 && cid <= max_cid)
          param_call[i] = next_call[cid];
      }
    }
    if (next_call)
      tcc_free(next_call);
  }

  /* Pass 1: count uses and defs; disqualify shapes a temp can't replace. */
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    int excluded = ra_split_op_excluded(q->op);
    IROperand ops[4];
    int no = 0;
    if (irop_config[q->op].has_src1) ops[no++] = tcc_ir_op_get_src1(ir, q);
    if (irop_config[q->op].has_src2) ops[no++] = tcc_ir_op_get_src2(ir, q);
    if (tcc_ir_op_is_mac(q->op)) ops[no++] = tcc_ir_op_get_accum(ir, q);
    for (int k = 0; k < no; k++) {
      if (!irop_has_vreg(ops[k]) || irop_is_immediate(ops[k]))
        continue;
      int c = SPLIT_CAND(irop_get_vreg(ops[k]));
      if (c < 0)
        continue;
      nuse[c]++;
      if (!bad[c] && (excluded || !ra_split_use_operand(ops[k], NULL, 0)))
        bad[c] = 1;
    }
    if (!irop_config[q->op].has_dest)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (!irop_has_vreg(d))
      continue;
    int32_t dv = irop_get_vreg(d);
    int c = SPLIT_CAND(dv);
    if (c < 0)
      continue;
    int dk = ra_split_def_kind(ir, q, dv);
    if (dk > 0) {
      ndef[c]++;
    } else if (dk < 0) {
      bad[c] = 1;
    } else {
      /* A store through the value.  STORE_INDEXED's base is a use for a
       * temp; for a VAR ra_build_intervals reads it as a def, so leave it.
       * A PARAM base is a plain use too (its home slot is only read); only
       * the loop and live-through groups ever see param candidates. */
      int ok = (q->op == TCCIR_OP_STORE &&
                (TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP ||
                 TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_PARAM) && d.is_lval &&
                !irop_is_local(d) && !irop_is_llocal(d) && d.tag == IROP_TAG_VREG) ||
               (q->op == TCCIR_OP_STORE_INDEXED &&
                (TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP ||
                 TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_PARAM) &&
                d.tag == IROP_TAG_VREG && !irop_is_local(d) && !irop_is_llocal(d));
      nuse[c]++;
      if (!ok)
        bad[c] = 1;
    }
  }

  /* Use and def lists in instruction order, bucketed by candidate. */
  int total = 0, dtotal = 0;
  for (int c = 0; c < ncand; c++) {
    int k = nuse[c];
    nuse[c] = total;
    total += k;
    k = ndef[c];
    ndef[c] = dtotal;
    dtotal += k;
  }
  nuse[ncand] = total;
  ndef[ncand] = dtotal;
  RaSplitUse *uses = tcc_malloc(sizeof(RaSplitUse) * (total > 0 ? total : 1));
  int *defs = tcc_malloc(sizeof(int) * (dtotal > 0 ? dtotal : 1));
  int *ufill = tcc_malloc(sizeof(int) * ncand);
  int *dfill = tcc_malloc(sizeof(int) * ncand);
  for (int c = 0; c < ncand; c++) {
    ufill[c] = nuse[c];
    dfill[c] = ndef[c];
  }
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    int e = (q->op == TCCIR_OP_FUNCPARAMVAL && param_call[i] >= 0) ? param_call[i] : i;
    IROperand ops[4];
    int no = 0;
    if (irop_config[q->op].has_src1) ops[no++] = tcc_ir_op_get_src1(ir, q);
    if (irop_config[q->op].has_src2) ops[no++] = tcc_ir_op_get_src2(ir, q);
    if (tcc_ir_op_is_mac(q->op)) ops[no++] = tcc_ir_op_get_accum(ir, q);
    for (int k = 0; k < no; k++) {
      if (!irop_has_vreg(ops[k]) || irop_is_immediate(ops[k]))
        continue;
      int c = SPLIT_CAND(irop_get_vreg(ops[k]));
      if (c < 0)
        continue;
      uses[ufill[c]].instr = i;
      uses[ufill[c]++].eff = e;
    }
    if (!irop_config[q->op].has_dest)
      continue;
    if (!tcc_ir_op_dest_has_vreg(ir, q))
      continue;
    int32_t dv = tcc_ir_op_dest_vreg(ir, q);
    int c = SPLIT_CAND(dv);
    if (c < 0)
      continue;
    int dk = ra_split_def_kind(ir, q, dv);
    if (dk > 0)
      defs[dfill[c]++] = i;
    else if (dk == 0) {
      uses[ufill[c]].instr = i;
      uses[ufill[c]++].eff = e;
    }
  }

  /* maxsrc[t]: furthest backward jump landing on t; jtp: jump-target prefix. */
  int *maxsrc = tcc_mallocz(sizeof(int) * (n + 1));
  int *jtp = tcc_malloc(sizeof(int) * (n + 2));
  jtp[0] = 0;
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    jtp[i + 1] = jtp[i] + (q->is_jump_target ? 1 : 0);
    if (q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF)
      continue;
    int t = (int)tcc_ir_op_dest_imm(ir, q);
    if (t >= 0 && t <= i && i > maxsrc[t])
      maxsrc[t] = i;
  }
  jtp[n + 1] = jtp[n];

  RaSplitCopy *cps = NULL;
  int ncp = 0, cap = 0;
  uint8_t *grouped = tcc_mallocz(total > 0 ? total : 1);
  int dead_stores = 0;

  /* Call-free, and no loop that could leave the range past its end and come back. */
#define SPLIT_REGION_OK(start, e)                                                                                      \
  ({                                                                                                                   \
    int ok_ = (e) >= (start) && call_prefix[(e)] == call_prefix[(start)] && (e) - (start) < 4096;                      \
    for (int t_ = (start); ok_ && t_ <= (e); t_++)                                                                     \
      if (maxsrc[t_] > (e))                                                                                            \
        ok_ = 0;                                                                                                       \
    ok_;                                                                                                               \
  })
  /* No jump target in (a, b]: b is reached from a only by falling through. */
#define SPLIT_STRAIGHT(a, b) (jtp[(b) + 1] - jtp[(a) + 1] == 0)
#define SPLIT_PUSH(b, l, dv, sv, bt, uns)                                                                              \
  do {                                                                                                                 \
    if (ncp == cap) {                                                                                                  \
      cap = cap ? 2 * cap : 64;                                                                                        \
      cps = tcc_realloc(cps, sizeof(RaSplitCopy) * cap);                                                               \
    }                                                                                                                  \
    cps[ncp].before = (b);                                                                                             \
    cps[ncp].land = (l);                                                                                               \
    cps[ncp].dest = (dv);                                                                                              \
    cps[ncp].src = (sv);                                                                                               \
    cps[ncp].btype = (bt) == IROP_BTYPE_INT32 ? ra_split_copy_btype(ir, (dv), (sv)) : (bt);                                                                                             \
    cps[ncp].is_unsigned = (uns);                                                                                      \
    cps[ncp].entry = 0;                                                                                                \
    ncp++;                                                                                                             \
  } while (0)

  /* Loop groups (ra:loop_split): a spilled single-def value whose def lies
   * outside a loop and whose uses fall inside it is the linear scan's ideal
   * victim -- longest range, fewest static uses -- so it spills and every
   * use reloads once per iteration.  Split it at the loop's entry edges
   * instead: one `T <- V` copy per entry edge (land=0, so a branch to the
   * insertion point skips the copy -- in particular the backedge, and T
   * keeps its value across iterations), the in-loop uses renamed to the
   * short temp T, and the scan re-run.  T's range is the loop body, not
   * def-to-last-use, so it is no longer the default eviction victim; V keeps
   * its slot for the uses outside the loop.  This is the boundary case the
   * def/reload groups below cannot express: a def group renames the def
   * itself (T inherits V's full range), a reload group places its copy
   * before a use INSIDE the loop (a reload per iteration), and both need a
   * call-free region while a loop group only needs dominance.
   *
   * Safety: V has no def inside the loop (one def whose block dominates the
   * header, or several all outside the loop), so V holds one value across
   * the loop and an entry copy reads what each in-loop use would; members of
   * a coalesced class qualify too, since the class slot holds a member's own
   * value wherever it is live.  Every entry into the loop goes
   * through the header (checked over all member blocks' preds -- no side
   * entry can reach a renamed use without passing a copy), and every entry
   * edge can host the copy: before the pred's terminator when it is a
   * branch that nothing targets, else before the header itself with the
   * backedge skipping it.  A pred dominated by the header is a second latch
   * (multi-latch loop), not an entry.  Narrow values stay with the def
   * groups.  docs/bugs/ra-evicts-loop-invariant-carriers.md. */
  /* Loop-group flag, read by the def groups below: a candidate whose entry
   * copies still read V must keep V written even when every other use was
   * regrouped onto a temp.  The 2026-10-09 warm census says the pass is a
   * kernel win (load_from_template −829 insns and −835 SP loads per launch,
   * kernel SP loads −800/launch, −0.1-0.2% instructions, zig.c +20 KB -- the
   * accepted trade); TCC_DISABLE_PASS=ra:loop_split turns it off. */
  uint8_t *loop_reads = NULL;
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:loop_split")) {
    const int nb = cfg->num_blocks;
    loop_reads = tcc_mallocz((size_t)ncand);
    typedef struct { int header, count; } RaLoopEntry;
    RaLoopEntry *loops = tcc_malloc(sizeof(RaLoopEntry) * (nb > 0 ? nb : 1));
    uint8_t *member = tcc_mallocz((size_t)nb);
    int *walk = tcc_malloc(sizeof(int) * (nb > 0 ? nb : 1));
    uint8_t *lt_reached = tcc_mallocz((size_t)(nb > 0 ? nb : 1));
    uint8_t *ltdone = tcc_mallocz((size_t)ncand);
    typedef struct { int c, cost, ncd, at, land; uint32_t span; } RaLtPick;
    RaLtPick *picks = tcc_malloc(sizeof(RaLtPick) * (ncand > nspilled ? ncand - nspilled : 1));
    /* one loop per header: a back edge's target, whichever latches reach it */
    int nloops = 0;
    for (int h = 0; h < nb; h++) {
      int is_header = 0;
      for (int pi = 0; pi < cfg->blocks[h].num_preds && !is_header; pi++) {
        int p = cfg->blocks[h].preds[pi];
        is_header = p >= 0 && p < nb && tcc_ir_cfg_dominates(cfg, h, p);
      }
      if (!is_header)
        continue;
      loops[nloops].header = h;
      loops[nloops].count = ra_loop_members(cfg, h, member, walk);
      nloops++;
    }
    /* innermost first: an inner loop claims its uses before an enclosing one */
    for (int i = 1; i < nloops; i++) {
      RaLoopEntry key = loops[i];
      int j = i - 1;
      while (j >= 0 && loops[j].count > key.count) {
        loops[j + 1] = loops[j];
        j--;
      }
      loops[j + 1] = key;
    }
    /* lt_inner[b]: the innermost loop holding block b (-1: none), for the
     * live-through group's cost check */
    int *lt_inner = NULL;
    if (lt_on && ncand > nspilled) {
      lt_inner = tcc_malloc(sizeof(int) * (nb > 0 ? nb : 1));
      for (int b = 0; b < nb; b++)
        lt_inner[b] = -1;
      for (int li = 0; li < nloops; li++) {
        ra_loop_members(cfg, loops[li].header, member, walk);
        for (int b = 0; b < nb; b++)
          if (member[b] && lt_inner[b] < 0)
            lt_inner[b] = li;
      }
    }
    /* Per loop: whether it reloads a value a freed register would keep, and
     * where it lies. */
    uint8_t *lneed = tcc_mallocz((size_t)(nloops > 0 ? nloops : 1));
    int *lrange = tcc_mallocz(2 * sizeof(int) * (nloops > 0 ? nloops : 1));
    for (int li = 0; lt_inner && li < nloops; li++) {
      ra_loop_members(cfg, loops[li].header, member, walk);
      if (ra_loop_has_free_reg(cfg, member, intervals, count, &lrange[2 * li], &lrange[2 * li + 1]))
        continue;
      for (int c = 0; c < nspilled && !lneed[li]; c++)
        if (mode != RA_SPLIT_PARKED || ra_is_hoisted(ir, cvreg[c]))
          for (int k = nuse[c]; k < nuse[c + 1] && !lneed[li]; k++) {
            int ub = cfg->instr_to_block[uses[k].instr];
            lneed[li] = ub >= 0 && member[ub];
          }
    }
    for (int li = 0; li < nloops; li++) {
      int hb = loops[li].header;
      ra_loop_members(cfg, hb, member, walk);
      /* every outside->member edge must enter at the header; a side entry
       * would reach renamed uses without passing any copy */
      int reducible = 1;
      for (int bi = 0; bi < nb && reducible; bi++) {
        if (!member[bi])
          continue;
        for (int pi = 0; pi < cfg->blocks[bi].num_preds; pi++) {
          int p = cfg->blocks[bi].preds[pi];
          if (p >= 0 && p < nb && !member[p] && bi != hb)
            reducible = 0;
        }
      }
      if (!reducible)
        continue;
      IRBasicBlock *hbb = &cfg->blocks[hb];
      int lmin, lmax;
      /* loop_free: some register the scan hands out is free across the whole
       * loop.  Without one the loop itself is over pressure: after the rescan
       * (loop_only) a carrier split alone only makes an entry-copy temp that
       * spills again while the rescan reshuffles which values reload inside
       * the loop (Wyhash.hash's block loop went from 10 to 50 SP accesses),
       * so the loop group waits for the live-through group to free one. */
      int loop_free = ra_loop_has_free_reg(cfg, member, intervals, count, &lmin, &lmax);
      {
        /* An enclosing loop's linear range covers its inner loops' too, so
         * no register is ever free across it; its carriers often live in an
         * inner loop that has one.  Only an innermost loop is judged. */
        for (int lj = 0; lj < nloops && !loop_free; lj++)
          if (loops[lj].header != hb && member[loops[lj].header])
            loop_free = 1;
      }
      int lt_splits = 0;
      /* Live-through group (ra:live_through): the loop has no free register
       * and reads spilled values (need: how many), while a value that is
       * live through the loop but never touched in it keeps a register for
       * the whole loop.  The scan spills whole intervals, so it cannot give
       * that register up: the value's uses elsewhere (another loop) make it
       * the expensive victim.  Split it instead: one copy
       * `M <- V` at a point P before the loop that dominates the loop and
       * every use of V the loop can reach, and those uses read M.  V now ends
       * before the loop; M crosses it carrying only the uses after it -- the
       * cheapest interval at the loop's pressure point, so the rescan spills
       * it (a store at P, a reload after the loop) and the carrier gets the
       * register.
       *
       * P is the nearest common dominator of the header and those uses: the
       * end of that block (before its flag setter when a branch reads the
       * flags), or the loop's entry edges when it is the header itself.
       * Every renamed use is dominated by P, V has one def, which dominates
       * P, and no path from the def reaches a renamed use around P, so M
       * always holds V's value where it is read.  The uses V keeps, and P,
       * lie before the loop in layout order, and M has a use after it --
       * otherwise the linear ranges would still overlap the loop.  The loop
       * group below then splits the carriers, which the freed register can
       * take (the yasld GOT-replay loop kept `entries.len` in a
       * register and reloaded its own bound every iteration). */
      if (lt_inner && !loop_free) {
        int need = 0;
        for (int c = 0; c < nspilled; c++) {
          if (mode == RA_SPLIT_PARKED && !ra_is_hoisted(ir, cvreg[c]))
            continue;
          for (int k = nuse[c]; k < nuse[c + 1]; k++) {
            int ub = cfg->instr_to_block[uses[k].instr];
            if (ub >= 0 && member[ub]) {
              need++;
              break;
            }
          }
        }
        /* entry edges, as for the loop group (computed once per loop) */
        int lt_nentry = 0, lt_entries_ok = 1;
        int lt_ebefore[16], lt_eland[16], lt_eblock[16];
        for (int pi = 0; pi < hbb->num_preds && lt_entries_ok; pi++) {
          int p = hbb->preds[pi];
          if (p < 0 || p >= nb || member[p] || tcc_ir_cfg_dominates(cfg, hb, p))
            continue;
          IRBasicBlock *pb = &cfg->blocks[p];
          int term = pb->end_idx - 1;
          if (term < pb->start_idx || lt_nentry >= 16) {
            lt_entries_ok = 0;
            break;
          }
          TccIrOp top = ir->compact_instructions[term].op;
          int at = -1, land = 0;
          if (top == TCCIR_OP_JUMP || top == TCCIR_OP_JUMPIF)
            at = ra_split_lt_point(ir, pb->start_idx, term, &land);
          else if (pb->end_idx == hbb->start_idx && ra_term_falls_through(top))
            at = hbb->start_idx; /* fall-through; backedge skips (land=0) */
          if (at < 0)
            lt_entries_ok = 0;
          else {
            lt_eblock[lt_nentry] = p;
            lt_ebefore[lt_nentry] = at;
            lt_eland[lt_nentry++] = land;
          }
        }
        int npick = 0;
        for (int c = nspilled; c < ncand && need > 0; c++) {
          int lo = nuse[c], hi = nuse[c + 1];
          if (ltdone[c] || bad[c] || ndef[c + 1] - ndef[c] != !cparam[c] || hi - lo < 1)
            continue;
          if (!(cstart[c] < (uint32_t)lmin && cend[c] > (uint32_t)lmax))
            continue;
          /* a PARAM has its value from entry and is never defined again: the
           * walks below meet no def block */
          int d = cparam[c] ? -1 : defs[ndef[c]], db = d < 0 ? -1 : cfg->instr_to_block[d];
          if (d >= 0 &&
              (db < 0 || member[db] || !tcc_ir_cfg_dominates(cfg, db, hb) ||
              (ir->compact_instructions[d].op != TCCIR_OP_STORE &&
               irop_get_btype(tcc_ir_op_get_dest(ir, &ir->compact_instructions[d])) != IROP_BTYPE_INT32)))
            continue;
          int inloop = 0;
          for (int k = lo; k < hi && !inloop; k++) {
            int ub = cfg->instr_to_block[uses[k].instr];
            inloop = ub < 0 || member[ub] || grouped[k];
          }
          if (inloop)
            continue;
          /* blocks the loop reaches before V is defined again */
          memset(lt_reached, 0, (size_t)nb);
          int sp = 0;
          for (int bi = 0; bi < nb; bi++)
            if (member[bi]) {
              lt_reached[bi] = 1;
              walk[sp++] = bi;
            }
          while (sp > 0) {
            int b = walk[--sp];
            if (b == db)
              continue;
            for (int si = 0; si < cfg->blocks[b].num_succs; si++) {
              int sb = cfg->blocks[b].succs[si];
              if (sb >= 0 && sb < nb && !lt_reached[sb]) {
                lt_reached[sb] = 1;
                walk[sp++] = sb;
              }
            }
          }
          /* NCD of the header and the uses the loop reaches */
          int ncd = hb, ok = 1, nreach = 0;
          for (int k = lo; k < hi && ok; k++) {
            int ui = uses[k].instr, ub = cfg->instr_to_block[ui];
            if (!lt_reached[ub] || (ub == db && ui > d))
              continue;
            if (ub == db) {
              ok = 0; /* read before its def on a path round the loop */
              break;
            }
            nreach++;
            while (ncd >= 0 && !tcc_ir_cfg_dominates(cfg, ncd, ub))
              ncd = cfg->blocks[ncd].idom == ncd ? -1 : cfg->blocks[ncd].idom;
            if (ncd < 0)
              ok = 0;
          }
          if (!ok || nreach == 0 || (d >= 0 && !tcc_ir_cfg_dominates(cfg, db, ncd)))
            continue;
          int at = -1, land = 0;
          if (ncd != hb) {
            IRBasicBlock *nbb = &cfg->blocks[ncd];
            int term = nbb->end_idx - 1;
            TccIrOp top = term >= nbb->start_idx ? ir->compact_instructions[term].op : TCCIR_OP_NOP;
            if (top == TCCIR_OP_JUMP || top == TCCIR_OP_JUMPIF)
              at = ra_split_lt_point(ir, nbb->start_idx, term, &land);
            else if (nbb->end_idx < n && !ra_split_flags_live_before(ir, nbb->end_idx) &&
                     top != TCCIR_OP_SWITCH_TABLE && top != TCCIR_OP_IJUMP && top != TCCIR_OP_RETURNVALUE &&
                     top != TCCIR_OP_RETURNVOID)
              at = nbb->end_idx; /* falls through: before the next block, jumps there skip it */
            if (at < 0 || (ncd == db && at <= d) || at > lmin)
              continue;
          } else {
            if (!lt_entries_ok || lt_nentry == 0)
              continue;
            int late = 0;
            for (int e = 0; e < lt_nentry; e++)
              if (lt_ebefore[e] > lmin || lt_ebefore[e] <= d || lt_inner[lt_eblock[e]] != lt_inner[lt_eblock[0]])
                late = 1;
            if (late)
              continue;
          }
          /* renamed: the uses P dominates; kept: the rest, all before the loop */
          int cost = 0, last = -1, after = 0;
          for (int k = lo; k < hi && ok; k++) {
            int ui = uses[k].instr, ub = cfg->instr_to_block[ui];
            int ren = ncd != hb ? (ub != ncd ? tcc_ir_cfg_dominates(cfg, ncd, ub) : ui >= at)
                                : tcc_ir_cfg_dominates(cfg, hb, ub);
            if (lt_reached[ub] && !(ub == db && ui > d) && !ren)
              ok = 0; /* the loop reaches a use P does not dominate */
            else if (!ren && ui >= lmin)
              ok = 0; /* V would still span the loop */
            else if (ren) {
              if (ui > lmax)
                after = 1;
              if (ui != last)
                cost++;
              last = ui;
              /* M is meant to spill and each renamed use reloads it: none
               * may sit in a loop P is not in (a reload per iteration) */
              if (lt_inner[ub] != lt_inner[ncd != hb ? ncd : lt_eblock[0]])
                ok = 0;
            }
          }
          if (!ok || !after)
            continue;
          if (cost > RA_LIVE_THROUGH_MAX_RELOADS) {
            /* M gives its register to every loop it crosses: worth a reload
             * per renamed use when those loops save more, one reload a trip
             * each (sha_transform's `info`, live through four round loops
             * that each reloaded their round constant). */
            int gain = 0;
            for (int lj = 0; lj < nloops; lj++)
              if (lneed[lj] && lrange[2 * lj] >= lmin && (uint32_t)lrange[2 * lj + 1] < cend[c])
                gain += 4;
            if (cost >= gain)
              continue;
          }
          picks[npick].c = c;
          picks[npick].cost = cost;
          picks[npick].span = cend[c] - cstart[c];
          picks[npick].ncd = ncd;
          picks[npick].at = at;
          picks[npick++].land = land;
        }
        /* cheapest first: fewest renamed uses, then the longest range */
        while (need > 0 && npick > 0) {
          int bi = 0;
          for (int i = 1; i < npick; i++)
            if (picks[i].cost < picks[bi].cost || (picks[i].cost == picks[bi].cost && picks[i].span > picks[bi].span))
              bi = i;
          RaLtPick pk = picks[bi];
          picks[bi] = picks[--npick];
          int32_t M = tcc_ir_vreg_alloc_temp(ir);
          if (M < 0)
            break;
          {
            IRLiveInterval *mli = tcc_ir_vreg_live_interval(ir, M);
            if (mli)
              mli->loop_split = 1; /* the split is the point: never coalesce M back into V */
          }
          int last = -1;
          for (int k = nuse[pk.c]; k < nuse[pk.c + 1]; k++) {
            int ui = uses[k].instr, ub = cfg->instr_to_block[ui];
            int ren = pk.ncd != hb ? (ub != pk.ncd ? tcc_ir_cfg_dominates(cfg, pk.ncd, ub) : ui >= pk.at)
                                   : tcc_ir_cfg_dominates(cfg, hb, ub);
            if (!ren)
              continue;
            grouped[k] = 1;
            if (ui != last) {
              ra_split_rename_uses(ir, &ir->compact_instructions[ui], cvreg[pk.c], M);
              last = ui;
            }
          }
          if (pk.ncd != hb) {
            SPLIT_PUSH(pk.at, pk.land, M, cvreg[pk.c], IROP_BTYPE_INT32, 0);
            cps[ncp - 1].entry = 1;
          } else {
            for (int e = 0; e < lt_nentry; e++) {
              SPLIT_PUSH(lt_ebefore[e], lt_eland[e], M, cvreg[pk.c], IROP_BTYPE_INT32, 0);
              cps[ncp - 1].entry = 1;
            }
          }
          ltdone[pk.c] = 1;
          need--;
          lt_splits++;
        }
      }
      for (int c = 0; c < ncand && mode != RA_SPLIT_PARKED && (!loop_only || loop_free || lt_splits > 0); c++) {
        int lo = nuse[c], hi = nuse[c + 1], dlo = ndef[c], dhi = ndef[c + 1];
        int nd = dhi - dlo;
        /* a def (a PARAM instead has its value from entry: block 0), and
         * at least one use */
        if (c >= nspilled || bad[c] || cnoloop[c] || hi - lo < 1 || (nd == 0 && !cparam[c]))
          continue;
        /* One def must dominate the header; several (a merge, a coalesced
         * class) need only all lie outside the loop: V then cannot change
         * inside it, so the value an entry copy reads is the one every
         * in-loop use would have read. */
        int dok = 1;
        for (int x = dlo; x < dhi && dok; x++) {
          int d = defs[x], db = cfg->instr_to_block[d];
          if (db < 0 || member[db] || (nd == 1 && !tcc_ir_cfg_dominates(cfg, db, hb)))
            dok = 0;
          else if (ir->compact_instructions[d].op != TCCIR_OP_STORE &&
                   irop_get_btype(tcc_ir_op_get_dest(ir, &ir->compact_instructions[d])) != IROP_BTYPE_INT32)
            dok = 0;
        }
        if (!dok)
          continue;
        int any = 0;
        for (int k = lo; k < hi; k++) {
          int ub = cfg->instr_to_block[uses[k].instr];
          if (!grouped[k] && ub >= 0 && member[ub]) {
            any = 1;
            break;
          }
        }
        /* A single in-loop use site is the common carrier shape (the kernel's
         * replay-loop carriers and the pressure repro both have exactly one):
         * the copy replaces that site's reload per ITERATION, so one site is
         * enough dynamically -- but it is also what grows zig.c by +20 KB
         * (many split temps re-spill), which is why the pass is default-off
         * until the kernel warm census picks the default. */
        if (!any)
          continue;
        /* entry edges: preds of the header outside the member set that the
         * header does not itself dominate (those are extra latches) */
        int nentry = 0, entries_ok = 1;
        int ebefore[16];
        for (int pi = 0; pi < hbb->num_preds && entries_ok; pi++) {
          int p = hbb->preds[pi];
          if (p < 0 || p >= nb || member[p] || tcc_ir_cfg_dominates(cfg, hb, p))
            continue;
          IRBasicBlock *pb = &cfg->blocks[p];
          int term = pb->end_idx - 1;
          if (term < pb->start_idx || nentry >= 16) {
            entries_ok = 0;
            break;
          }
          TccIrOp top = ir->compact_instructions[term].op;
          if (top == TCCIR_OP_JUMP || top == TCCIR_OP_JUMPIF) {
            if (ir->compact_instructions[term].is_jump_target)
              entries_ok = 0; /* a branch to the terminator would bypass the copy */
            else
              ebefore[nentry++] = term;
          } else if (pb->end_idx == hbb->start_idx && ra_term_falls_through(top)) {
            ebefore[nentry++] = hbb->start_idx; /* fall-through; backedge skips (land=0) */
          } else {
            entries_ok = 0;
          }
        }
        if (!entries_ok || nentry == 0)
          continue;
        int32_t T = tcc_ir_vreg_alloc_temp(ir);
        if (T < 0)
          break;
        /* The split IS the transformation: without this the graph coalescer
         * sees the entry copy `T <- V`, finds T and V non-interfering (V's
         * last read is that copy when every other use was renamed) and merges
         * them back into one full-range interval -- the split evaporates. */
        {
          IRLiveInterval *tli = tcc_ir_vreg_live_interval(ir, T);
          if (tli)
            tli->loop_split = 1;
        }
        int last = -1;
        for (int k = lo; k < hi; k++) {
          int ub = cfg->instr_to_block[uses[k].instr];
          if (grouped[k] || ub < 0 || !member[ub])
            continue;
          grouped[k] = 1;
          if (uses[k].instr != last) {
            ra_split_rename_uses(ir, &ir->compact_instructions[uses[k].instr], cvreg[c], T);
            last = uses[k].instr;
          }
        }
        for (int e = 0; e < nentry; e++)
        {
          SPLIT_PUSH(ebefore[e], 0, T, cvreg[c], IROP_BTYPE_INT32, 0);
          cps[ncp - 1].entry = 1; /* entry copy: sorts after write-backs at a shared point */
        }
        loop_reads[c] = 1;
      }
    }
    tcc_free(loops);
    tcc_free(member);
    tcc_free(walk);
    tcc_free(lt_reached);
    tcc_free(ltdone);
    tcc_free(picks);
    tcc_free(lt_inner);
    tcc_free(lneed);
    tcc_free(lrange);
  }

  for (int c = 0; c < ncand; c++) {
    int lo = nuse[c], hi = nuse[c + 1], dlo = ndef[c], dhi = ndef[c + 1];
    int nd = dhi - dlo;
    if (loop_only || c >= nspilled || bad[c] || cparam[c] || cloop[c] || nd == 0 || hi - lo < 1)
      continue;
    int32_t V = cvreg[c];
    int single = nd == 1;

    /* A def of V strictly between a and b (linear)? */
#define SPLIT_DEF_BETWEEN(a, b)                                                                                        \
  ({                                                                                                                   \
    int f_ = 0;                                                                                                        \
    for (int x_ = dlo; x_ < dhi && !f_; x_++)                                                                          \
      if (defs[x_] > (a) && defs[x_] < (b))                                                                            \
        f_ = 1;                                                                                                        \
    f_;                                                                                                                \
  })

    /* Def groups: uses the def reaches in a call-free region read a temp the
     * def now writes. */
    for (int x = dlo; x < dhi; x++) {
      int d = defs[x], db = cfg->instr_to_block[d];
      if (db < 0 || d + 1 >= n || ra_split_flags_live_before(ir, d + 1))
        continue;
      int start = ra_split_is_call(ir, &ir->compact_instructions[d]) ? d + 1 : d;
      int members = 0, rest = 0;
      for (int k = lo; k < hi; k++) {
        if (grouped[k])
          continue;
        int ui = uses[k].instr, ub = cfg->instr_to_block[ui];
        int reach = ui > d && ub >= 0 &&
                    (single ? (ub == db || tcc_ir_cfg_dominates(cfg, db, ub))
                            : (SPLIT_STRAIGHT(d, ui) && !SPLIT_DEF_BETWEEN(d, ui)));
        if (reach && SPLIT_REGION_OK(start, uses[k].eff))
          members++;
        else
          rest++;
      }
      if (members == 0)
        continue;
      int32_t T = tcc_ir_vreg_alloc_temp(ir);
      if (T < 0)
        break;
      int last = -1;
      for (int k = lo; k < hi; k++) {
        if (grouped[k])
          continue;
        int ui = uses[k].instr, ub = cfg->instr_to_block[ui];
        int reach = ui > d && ub >= 0 &&
                    (single ? (ub == db || tcc_ir_cfg_dominates(cfg, db, ub))
                            : (SPLIT_STRAIGHT(d, ui) && !SPLIT_DEF_BETWEEN(d, ui)));
        if (!(reach && SPLIT_REGION_OK(start, uses[k].eff)))
          continue;
        grouped[k] = 1;
        if (ui != last) {
          ra_split_rename_uses(ir, &ir->compact_instructions[ui], V, T);
          last = ui;
        }
      }
      /* The spill store of a narrow def extends it into the slot; the copy
       * carries the def's width so it still does. */
      IROperand dop = tcc_ir_op_get_dest(ir, &ir->compact_instructions[d]);
      int dbt = ir->compact_instructions[d].op == TCCIR_OP_STORE ? IROP_BTYPE_INT32 : irop_get_btype(dop);
      int duns = dbt == IROP_BTYPE_INT32 ? 0 : dop.is_unsigned;
      ra_split_rename_def(ir, &ir->compact_instructions[d], V, T);
      if (!single || rest > 0 || (loop_reads && loop_reads[c]))
        SPLIT_PUSH(d + 1, 0, V, T, dbt, duns);
      else
        dead_stores++;
    }

    /* Reload groups: uses after a first use of V in one call-free region share
     * its reload.  Single def: the def dominates the leader and the leader the
     * members.  Several defs: straight-line, no def of V in [leader, member). */
    for (int k = lo; k < hi; k++) {
      if (grouped[k])
        continue;
      int u0 = uses[k].instr, b0 = cfg->instr_to_block[u0];
      if (b0 < 0)
        continue;
      if (single) {
        int d = defs[dlo], db = cfg->instr_to_block[d];
        if (db < 0 || !(b0 == db ? d < u0 : tcc_ir_cfg_dominates(cfg, db, b0)))
          continue;
      }
      if (ra_split_flags_live_before(ir, u0))
        continue;
      int distinct = 0, last = -1;
#define SPLIT_MEMBER(j)                                                                                                \
  ({                                                                                                                   \
    int ui_ = uses[(j)].instr, ub_ = cfg->instr_to_block[ui_];                                                         \
    (j) == k || (ub_ >= 0 && ui_ >= u0 &&                                                                              \
                 (single ? (ub_ == b0 || tcc_ir_cfg_dominates(cfg, b0, ub_))                                           \
                         : (SPLIT_STRAIGHT(u0, ui_) && !SPLIT_DEF_BETWEEN(u0 - 1, ui_))) &&                            \
                 SPLIT_REGION_OK(u0, uses[(j)].eff));                                                                  \
  })
      for (int j = k; j < hi; j++) {
        if (grouped[j] || !SPLIT_MEMBER(j))
          continue;
        if (uses[j].instr != last) {
          distinct++;
          last = uses[j].instr;
        }
      }
      if (distinct < 2)
        continue;
      int32_t T = tcc_ir_vreg_alloc_temp(ir);
      if (T < 0)
        break;
      last = -1;
      for (int j = k; j < hi; j++) {
        if (grouped[j] || !SPLIT_MEMBER(j))
          continue;
        grouped[j] = 1;
        if (uses[j].instr != last) {
          ra_split_rename_uses(ir, &ir->compact_instructions[uses[j].instr], V, T);
          last = uses[j].instr;
        }
      }
#undef SPLIT_MEMBER
      SPLIT_PUSH(u0, 1, T, V, IROP_BTYPE_INT32, 0);
    }
#undef SPLIT_DEF_BETWEEN
  }
#undef SPLIT_REGION_OK
#undef SPLIT_STRAIGHT
#undef SPLIT_PUSH
#undef SPLIT_CAND
#undef SPLIT_IDX

  int changed = ncp + dead_stores;
  if (ncp > 0) {
    tcc_qsort(cps, ncp, sizeof(RaSplitCopy), ra_split_copy_cmp);
    ra_split_insert(ir, cps, ncp);
  }
  tcc_free(cps);
  tcc_free(grouped);
  tcc_free(loop_reads);
  tcc_free(maxsrc);
  tcc_free(jtp);
  tcc_free(uses);
  tcc_free(defs);
  tcc_free(ufill);
  tcc_free(dfill);
  tcc_free(param_call);
  tcc_free(bad);
  tcc_free(nuse);
  tcc_free(ndef);
  tcc_free(cand);
  tcc_free(cvreg);
  tcc_free(cparam);
  tcc_free(cloop);
  tcc_free(cnoloop);
  tcc_free(cstart);
  tcc_free(cend);
  tcc_ir_cfg_free(cfg);
  return changed;
}

/* ── ra:bump_sink ──
 *
 * `*p++ = v` lowers to `T <- P ADD #k; P***DEREF*** <- V; ...; P <- T`: the
 * increment comes first, so P is still live (the store reads it) when T is
 * born, the two interfere, and every iteration ends in `mov P, T`.  Moving the
 * ADD below P's last read in the block lets P die where T is born; the
 * coalescer then gives both one register and ra:store_postinc folds the pair
 * into `strb V,[P],#k`.
 *
 * The ADD is pure, so it may move down past anything that neither reads nor
 * writes T, nor writes P.  The window stays inside one block (no jump target,
 * branch or return), and stops at calls, call setup, asm and every flag setter
 * or reader: a 16-bit ADDS emitted between a CMP and its branch would clobber
 * the flags.  It lands as late as the window allows, directly in front of the
 * instruction that stopped the scan -- for a bottom-tested loop the `P <- T`
 * copy itself, which is the shape ra:store_postinc already matches.
 *
 * A label whose address was taken is an entry the is_jump_target flag does
 * not show (backpatching never marks it; the label follows its anchor
 * instruction by orig_index, not its position).  The window stops at such a
 * label, and a candidate that itself stands at one is not sunk: sinking it
 * would carry the label with it past the instructions that belong after it,
 * so a computed goto would run the ADD it must skip. */
static int ra_bump_operand_hit(IROperand o, int32_t v)
{
  return irop_has_vreg(o) && !irop_is_immediate(o) && irop_get_vreg(o) == v;
}

static int ra_bump_sink(TCCIRState *ir)
{
  const int n = ir->next_instruction_index;
  const uint32_t stop_hz = IR_HZ_BRANCH | IR_HZ_RETURN | IR_HZ_CALL | IR_HZ_CALL_PARAM | IR_HZ_CALL_SEQ |
                           IR_HZ_UPDATES_SRC | IR_HZ_ASM | IR_HZ_VLA | IR_HZ_NONLOCAL | IR_HZ_CHAIN | IR_HZ_TRAP |
                           IR_HZ_FLAGS_SET | IR_HZ_FLAGS_READ;
  int moved = 0;

  /* Label positions, resolved to current indices: entries no jump names.
   * Only address-taken (`&&label`) and asm-goto labels enter by anchor
   * (orig_index), not by position: a plain label's gotos are position-based
   * JUMPs, and the flag transfer below keeps their entry at its position. */
  uint8_t *is_label = NULL;
  if (ir->label_count > 0 && (ir->func_has_label_addr || ir->func_has_asm_goto)) {
    tcc_ir_label_sync(ir);
    is_label = tcc_mallocz(n);
    for (int k = 0; k < ir->label_count; k++) {
      int p = ir->label_pos[IR_LABEL_WORDS * k + 1];
      if (p >= 0 && p < n)
        is_label[p] = 1;
    }
  }

  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (is_label && is_label[i])
      continue;
    if (q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_SUB)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    IROperand s1 = tcc_ir_op_get_src1(ir, q);
    if (d.is_lval || irop_is_local(d) || irop_is_llocal(d) || irop_is_sym(d) || d.is_complex || irop_get_tag(d) != IROP_TAG_VREG)
      continue;
    if (s1.is_lval || irop_is_local(s1) || irop_is_llocal(s1) || irop_is_sym(s1) || s1.is_complex || irop_get_tag(s1) != IROP_TAG_VREG)
      continue;
    if (irop_get_btype(d) != IROP_BTYPE_INT32 || irop_get_btype(s1) != IROP_BTYPE_INT32)
      continue;
    if (!tcc_ir_op_src2_is_imm(ir, q))
      continue;
    int32_t dv = irop_get_vreg(d), pv = irop_get_vreg(s1);
    if (dv < 0 || pv < 0 || dv == pv)
      continue;

    int last_read = -1, stop = n, seen = 0;
    for (int k = i + 1; k < n; k++) {
      IRQuadCompact *kq = &ir->compact_instructions[k];
      if (kq->is_jump_target || (is_label && is_label[k]) || ir_op_has(kq->op, stop_hz) || ra_split_op_excluded(kq->op) ||
          tcc_ir_op_is_mac(kq->op) || ++seen > 64) {
        stop = k;
        break;
      }
      if (kq->op == TCCIR_OP_NOP)
        continue;
      /* Another bump of the same base: each reads P, so each would sink past
       * the other for ever.  The first one stays above. */
      if ((kq->op == TCCIR_OP_ADD || kq->op == TCCIR_OP_SUB) && tcc_ir_op_src1_vreg(ir, kq) == pv) {
        stop = k;
        break;
      }
      int halt = 0, reads = 0;
      IROperand o[4];
      int no = 0;
      if (irop_config[kq->op].has_dest)
        o[no++] = tcc_ir_op_get_dest(ir, kq);
      if (irop_config[kq->op].has_src1)
        o[no++] = tcc_ir_op_get_src1(ir, kq);
      if (irop_config[kq->op].has_src2)
        o[no++] = tcc_ir_op_get_src2(ir, kq);
      if (ir_op_has(kq->op, IROP_A_SLOT3))
        o[no++] = ir->iroperand_pool[kq->operand_base + 3];
      for (int m = 0; m < no && !halt; m++) {
        if (ra_bump_operand_hit(o[m], dv)) {
          halt = 1; /* T read or written: the ADD must stay above */
        } else if (ra_bump_operand_hit(o[m], pv)) {
          if (irop_is_local(o[m]) || irop_is_llocal(o[m]))
            halt = 1; /* a spill-encoded P: not worth reasoning about */
          else if (m == 0 && irop_config[kq->op].has_dest && !o[m].is_lval && kq->op != TCCIR_OP_STORE_INDEXED)
            halt = 1; /* P redefined (a STORE into a plain vreg too): the ADD reads the old value */
          else
            reads = 1;
        }
      }
      if (halt) {
        stop = k;
        break;
      }
      if (reads)
        last_read = k;
    }
    if (last_read < 0)
      continue;

    /* Land at the last non-NOP slot before `stop`, shifting the window up. */
    int to = stop - 1;
    while (to > last_read && ir->compact_instructions[to].op == TCCIR_OP_NOP)
      to--;
    IRQuadCompact add = *q;
    for (int k = i; k < to; k++) {
      IRQuadCompact *dst = &ir->compact_instructions[k];
      IRQuadCompact nxt = ir->compact_instructions[k + 1];
      /* jump-target and alignment marks belong to the position */
      nxt.is_jump_target = dst->is_jump_target;
      nxt.align_target = dst->align_target;
      *dst = nxt;
    }
    {
      IRQuadCompact *dst = &ir->compact_instructions[to];
      add.is_jump_target = dst->is_jump_target;
      add.align_target = dst->align_target;
      *dst = add;
    }
    moved++;
    /* Slot i now holds the window's first instruction, possibly another
     * increment (`*d++ = *s++`).  The moved ADD sits right above the
     * instruction that stopped it, so revisiting it finds nothing to cross. */
    i--;
  }
  tcc_free(is_label);

  /* A walk over a PARAMETER (or any multiply-defined variable) is not renamed
   * by SSA: `*p++` stays `T <- P; P <- T + #k; ...T***DEREF***`, and after the
   * sink above `T <- P; ...T***DEREF***...; P <- T + #k`.  The allocator never
   * coalesces a precolored parameter, so T keeps its own register and every
   * iteration copies P into it.  When T is defined once and every read of it
   * sits in the copy's block up to the instruction that next writes P and
   * reads T, those reads can name P directly; the bump becomes the in-place
   * `P <- P + #k` and the copy goes. */
  const int ntmp = ir->next_temporary_variable;
  if (ntmp > 0) {
    uint16_t *mentions = tcc_mallocz(sizeof(uint16_t) * ntmp);
    for (int i = 0; i < n; i++) {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP)
        continue;
      IROperand o[4];
      int no = 0;
      if (irop_config[q->op].has_dest)
        o[no++] = tcc_ir_op_get_dest(ir, q);
      if (irop_config[q->op].has_src1)
        o[no++] = tcc_ir_op_get_src1(ir, q);
      if (irop_config[q->op].has_src2)
        o[no++] = tcc_ir_op_get_src2(ir, q);
      if (ir_op_has(q->op, IROP_A_SLOT3) || tcc_ir_op_is_mac(q->op))
        o[no++] = ir->iroperand_pool[q->operand_base + 3];
      for (int m = 0; m < no; m++) {
        int32_t v = irop_has_vreg(o[m]) && !irop_is_immediate(o[m]) ? irop_get_vreg(o[m]) : -1;
        if (v >= 0 && TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_TEMP) {
          int t = TCCIR_DECODE_VREG_POSITION(v);
          if (t >= 0 && t < ntmp && mentions[t] < 0xffff)
            mentions[t]++;
        }
      }
    }

    for (int i = 0; i < n; i++) {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op != TCCIR_OP_ASSIGN)
        continue;
      IROperand d = tcc_ir_op_get_dest(ir, q);
      IROperand s1 = tcc_ir_op_get_src1(ir, q);
      if (d.is_lval || irop_is_local(d) || irop_is_llocal(d) || irop_is_sym(d) || d.is_complex || irop_get_tag(d) != IROP_TAG_VREG)
        continue;
      if (s1.is_lval || irop_is_local(s1) || irop_is_llocal(s1) || irop_is_sym(s1) || s1.is_complex || irop_get_tag(s1) != IROP_TAG_VREG)
        continue;
      if (irop_get_btype(d) != IROP_BTYPE_INT32 || irop_get_btype(s1) != IROP_BTYPE_INT32)
        continue;
      int32_t tv = irop_get_vreg(d), pv = irop_get_vreg(s1);
      if (tv < 0 || pv < 0 || tv == pv || TCCIR_DECODE_VREG_TYPE(tv) != TCCIR_VREG_TYPE_TEMP)
        continue;
      int t = TCCIR_DECODE_VREG_POSITION(tv);
      if (t < 0 || t >= ntmp || mentions[t] < 2 || mentions[t] == 0xffff)
        continue;

      /* Count T's reads up to and including P's next write.  A rewritten read
       * takes P's is_param: a stack-passed parameter is read from the
       * caller's argument area only through operands that say so. */
      int reads = 0, ok = 1, seen = 0, end = -1;
      for (int k = i + 1; k < n && ok; k++) {
        IRQuadCompact *kq = &ir->compact_instructions[k];
        if (kq->is_jump_target || ir_op_has(kq->op, stop_hz) || ra_split_op_excluded(kq->op) ||
            tcc_ir_op_is_mac(kq->op) || ++seen > 64)
          break;
        if (kq->op == TCCIR_OP_NOP)
          continue;
        IROperand o[4];
        int no = 0, writes_p = 0;
        if (irop_config[kq->op].has_dest)
          o[no++] = tcc_ir_op_get_dest(ir, kq);
        if (irop_config[kq->op].has_src1)
          o[no++] = tcc_ir_op_get_src1(ir, kq);
        if (irop_config[kq->op].has_src2)
          o[no++] = tcc_ir_op_get_src2(ir, kq);
        if (ir_op_has(kq->op, IROP_A_SLOT3))
          o[no++] = ir->iroperand_pool[kq->operand_base + 3];
        for (int m = 0; m < no; m++) {
          int is_def = m == 0 && irop_config[kq->op].has_dest && !o[m].is_lval && kq->op != TCCIR_OP_STORE_INDEXED;
          if (ra_bump_operand_hit(o[m], tv)) {
            if (is_def || irop_is_local(o[m]) || irop_is_llocal(o[m]))
              ok = 0;
            else
              reads++;
          } else if (ra_bump_operand_hit(o[m], pv)) {
            if (irop_is_local(o[m]) || irop_is_llocal(o[m]))
              ok = 0;
            else if (is_def)
              writes_p = 1;
          }
        }
        if (writes_p) {
          /* Only the walk's own bump, `P <- T op ...`: forwarding other
           * copies of a parameter stretches its precolored range instead. */
          int bump = 0;
          for (int m = 1; m < no; m++)
            bump |= ra_bump_operand_hit(o[m], tv);
          if (bump)
            end = k;
          break;
        }
      }
      if (!ok || end < 0 || reads != mentions[t] - 1)
        continue;

      for (int k = i + 1; k <= end; k++) {
        IRQuadCompact *kq = &ir->compact_instructions[k];
        if (kq->op == TCCIR_OP_NOP)
          continue;
        if (irop_config[kq->op].has_src1) {
          IROperand o = tcc_ir_op_get_src1(ir, kq);
          if (ra_bump_operand_hit(o, tv)) { irop_set_vreg(&o, pv); o.is_param = s1.is_param; tcc_ir_op_set_src1(ir, kq, o); }
        }
        if (irop_config[kq->op].has_src2) {
          IROperand o = tcc_ir_op_get_src2(ir, kq);
          if (ra_bump_operand_hit(o, tv)) { irop_set_vreg(&o, pv); o.is_param = s1.is_param; tcc_ir_op_set_src2(ir, kq, o); }
        }
        if (irop_config[kq->op].has_dest) {
          IROperand o = tcc_ir_op_get_dest(ir, kq);
          if (ra_bump_operand_hit(o, tv)) { irop_set_vreg(&o, pv); o.is_param = s1.is_param; tcc_ir_op_set_dest(ir, kq, o); }
        }
        if (ir_op_has(kq->op, IROP_A_SLOT3)) {
          IROperand *o = &ir->iroperand_pool[kq->operand_base + 3];
          if (ra_bump_operand_hit(*o, tv)) { irop_set_vreg(o, pv); o->is_param = s1.is_param; }
        }
      }
      q->op = TCCIR_OP_NOP;
      mentions[t] = 0;
      /* P's reads moved: T's became P's, the copy's own went. */
      if (TCCIR_DECODE_VREG_TYPE(pv) == TCCIR_VREG_TYPE_TEMP) {
        int pt = TCCIR_DECODE_VREG_POSITION(pv);
        if (pt >= 0 && pt < ntmp && mentions[pt] != 0xffff)
          mentions[pt] = (uint16_t)(mentions[pt] + reads - 1 > 0xfffe ? 0xffff : mentions[pt] + reads - 1);
      }
      moved++;
    }
    tcc_free(mentions);
  }
  return moved;
}

#if PTR_SIZE == 8
/* LP64 address set: one byte per VAR / TEMP / PARAM vreg. */
typedef struct
{
  uint8_t *b[4];
  int n[4];
} RaAddrSet;

static uint8_t *ra_addr_slot(RaAddrSet *a, int32_t vr)
{
  const int t = TCCIR_DECODE_VREG_TYPE(vr), pos = TCCIR_DECODE_VREG_POSITION(vr);
  if (vr < 0 || t < TCCIR_VREG_TYPE_VAR || t > TCCIR_VREG_TYPE_PARAM || pos >= a->n[t])
    return NULL;
  return &a->b[t][pos];
}

static int ra_addr_operand(TCCIRState *ir, RaAddrSet *a, IROperand o)
{
  (void)ir;
  if (irop_is_none(o) || o.is_lval)
    return 0;
  const int tag = irop_get_tag(o);
  if (tag == IROP_TAG_SYMREF || (tag == IROP_TAG_STACKOFF && irop_get_vreg(o) < 0))
    return 1;
  if (tag != IROP_TAG_VREG)
    return 0;
  uint8_t *p = ra_addr_slot(a, irop_get_vreg(o));
  return p && *p;
}

/* LP64: a value holding an address is 64 bits wide whoever created it.  The
 * frontend types its own pointers, but passes create address temps (a CSE'd
 * &sym or frame address, its copies) with the INT32 btype that is a pointer
 * on ARM, and such a temp was spilled through a 4-byte slot, losing the high
 * half.  Collect the values derived from an address -- a non-lvalue symbol or
 * stack offset, LEA -- through copies, pointer arithmetic, selects and phis,
 * then make them 64-bit, every non-lvalue reference INT64 (the backend sizes
 * accesses by it).  A merely 64-bit source does not count: an ASSIGN from a
 * long long is also how a value is narrowed to int. */
static void ra_lp64_widen_addresses(TCCIRState *ir, IRSSAState *ssa, IRCFG *cfg)
{
  RaAddrSet a = {{0}, {0}};
  a.n[TCCIR_VREG_TYPE_VAR] = ir->next_local_variable;
  a.n[TCCIR_VREG_TYPE_TEMP] = ir->next_temporary_variable;
  a.n[TCCIR_VREG_TYPE_PARAM] = ir->next_parameter;
  for (int t = TCCIR_VREG_TYPE_VAR; t <= TCCIR_VREG_TYPE_PARAM; t++)
    a.b[t] = tcc_mallocz((size_t)a.n[t] + 1);

  for (int changed = 1, guard = 0; changed && guard < 16; guard++)
  {
    changed = 0;
    for (int i = 0; i < ir->next_instruction_index; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (!irop_config[q->op].has_dest)
        continue;
      IROperand d = tcc_ir_op_get_dest(ir, q);
      if (irop_get_tag(d) != IROP_TAG_VREG || d.is_lval || d.btype == IROP_BTYPE_STRUCT ||
          d.btype == IROP_BTYPE_FLOAT32 || d.btype == IROP_BTYPE_FLOAT64)
        continue;
      uint8_t *dp = ra_addr_slot(&a, irop_get_vreg(d));
      if (!dp || *dp)
        continue;
      int addr = 0;
      switch (q->op)
      {
      case TCCIR_OP_LEA:
        addr = 1;
        break;
      case TCCIR_OP_ASSIGN:
        if (!irop_is_64bit(d) && irop_is_64bit(tcc_ir_op_get_src1(ir, q)))
          break;
        /* fall through */
      case TCCIR_OP_ADD:
      case TCCIR_OP_SUB:
      case TCCIR_OP_AND:
      case TCCIR_OP_OR:
      case TCCIR_OP_XOR:
      case TCCIR_OP_SELECT:
        addr = ra_addr_operand(ir, &a, tcc_ir_op_get_src1(ir, q)) ||
               (irop_config[q->op].has_src2 && ra_addr_operand(ir, &a, tcc_ir_op_get_src2(ir, q)));
        break;
      default:
        break;
      }
      if (addr)
      {
        *dp = 1;
        changed = 1;
      }
    }
    if (ssa && ssa->block_phis)
      for (int b = 0; b < cfg->num_blocks; b++)
        for (IRPhiNode *phi = ssa->block_phis[b]; phi; phi = phi->next)
        {
          if (phi->btype == IROP_BTYPE_FLOAT32 || phi->btype == IROP_BTYPE_FLOAT64 || phi->btype == IROP_BTYPE_STRUCT)
            continue;
          uint8_t *dp = ra_addr_slot(&a, phi->dest_vreg);
          int addr = dp && *dp;
          for (int pi = 0; pi < phi->num_operands && !addr; pi++)
          {
            uint8_t *op = ra_addr_slot(&a, phi->operands[pi].vreg);
            addr = op && *op;
          }
          if (!addr)
            continue;
          if (phi->btype != IROP_BTYPE_INT64)
          {
            phi->btype = IROP_BTYPE_INT64;
            changed = 1;
          }
          if (dp && !*dp)
            *dp = 1, changed = 1;
          for (int pi = 0; pi < phi->num_operands; pi++)
          {
            uint8_t *op = ra_addr_slot(&a, phi->operands[pi].vreg);
            if (op && !*op)
              *op = 1, changed = 1;
          }
        }
  }

  for (int t = TCCIR_VREG_TYPE_VAR; t <= TCCIR_VREG_TYPE_PARAM; t++)
    for (int pos = 0; pos < a.n[t]; pos++)
      if (a.b[t][pos])
        tcc_ir_vreg_type_set_64bit(ir, TCCIR_ENCODE_VREG(t, pos));

  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    for (int k = 0; k < 3; k++)
    {
      if ((k == 0 && !irop_config[q->op].has_dest) || (k == 1 && !irop_config[q->op].has_src1) ||
          (k == 2 && !irop_config[q->op].has_src2))
        continue;
      IROperand o = k == 0 ? tcc_ir_op_get_dest(ir, q) : k == 1 ? tcc_ir_op_get_src1(ir, q) : tcc_ir_op_get_src2(ir, q);
      if (o.btype != IROP_BTYPE_INT32 || o.is_lval || irop_get_tag(o) != IROP_TAG_VREG)
        continue;
      uint8_t *p = ra_addr_slot(&a, irop_get_vreg(o));
      /* An address is read and written whole.  Any 64-bit vreg is at least
       * written whole: a definition through an INT32 dest (a frontend temp of
       * `n--` on an unsigned long) stored 4 bytes into the 8-byte slot its
       * 64-bit uses read back.  A narrow USE may be a deliberate low-word
       * read (long -> int), so uses keep their btype. */
      int wide64 = 0;
      if (k == 0 && tcc_ir_vreg_is_valid(ir, irop_get_vreg(o)))
      {
        IRLiveInterval *li = tcc_ir_vreg_live_interval(ir, irop_get_vreg(o));
        wide64 = li && li->is_llong && !li->is_float;
      }
      if ((!p || !*p) && !wide64)
        continue;
      o.btype = IROP_BTYPE_INT64;
      if (k == 0)
        tcc_ir_op_set_dest(ir, q, o);
      else if (k == 1)
        tcc_ir_op_set_src1(ir, q, o);
      else
        tcc_ir_op_set_src2(ir, q, o);
    }
  }
  for (int t = TCCIR_VREG_TYPE_VAR; t <= TCCIR_VREG_TYPE_PARAM; t++)
    tcc_free(a.b[t]);
}
#endif

/* x87 long double (x86_64): passes that substitute one operand for another
 * (load_cse's stored value for a load, copy forwarding, ...) build the new
 * operand from the vreg and its btype, dropping irop_is_ldouble -- a 16-byte
 * value then read as a double.  Every such vreg keeps the mark at its
 * definition, so stamp it back on every value use. */
#if LDOUBLE_SIZE == 16 && !TCC_IR_SMALL_QUAD
static int restamp_cmp(const void *a, const void *b)
{
  const int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
  return x < y ? -1 : x > y;
}
#endif

void tcc_ir_restamp_ldouble(TCCIRState *ir)
{
#if LDOUBLE_SIZE == 16 && !TCC_IR_SMALL_QUAD
  const int n = ir->next_instruction_index;
  int cnt = 0, cap = 0;
  int64_t *set = NULL; /* vreg << 2 | ldbl kind */
  for (int pass = 0; pass < 2; pass++)
  {
    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP)
        continue;
      for (int k = 0; k < 3; k++)
      {
        if (!(k == 0 ? irop_config[q->op].has_dest : k == 1 ? irop_config[q->op].has_src1 : irop_config[q->op].has_src2))
          continue;
        IROperand op = k == 0 ? tcc_ir_op_get_dest(ir, q) : k == 1 ? tcc_ir_op_get_src1(ir, q) : tcc_ir_op_get_src2(ir, q);
        const int32_t vr = irop_get_vreg(op);
        if (irop_get_tag(op) != IROP_TAG_VREG || op.is_lval || vr < 0)
          continue;
        if (pass == 0)
        {
          if (!op.ldbl)
            continue;
          if (cnt == cap)
            set = tcc_realloc(set, (cap = cap ? 2 * cap : 16) * sizeof *set);
          set[cnt++] = (int64_t)vr << 2 | op.ldbl;
          continue;
        }
        if (op.ldbl)
          continue;
        int lo = 0, hi = cnt - 1, kind = 0;
        while (lo <= hi)
        {
          const int mid = (lo + hi) / 2;
          const int64_t mv = set[mid] >> 2;
          if (mv == vr)
          {
            kind = (int)(set[mid] & 3);
            break;
          }
          if (mv < vr)
            lo = mid + 1;
          else
            hi = mid - 1;
        }
        if (!kind)
          continue;
        op.ldbl = kind;
        op.is_complex = 1;
        op.btype = IROP_BTYPE_FLOAT64;
        if (k == 0)
          tcc_ir_set_dest(ir, i, op);
        else if (k == 1)
          tcc_ir_set_src1(ir, i, op);
        else
          tcc_ir_set_src2(ir, i, op);
      }
    }
    if (pass == 0)
    {
      if (!cnt)
        break;
      tcc_qsort(set, cnt, sizeof *set, restamp_cmp);
    }
  }
  tcc_free(set);
#else
  (void)ir;
#endif
}

/* Blocks and dominators again, after a rewrite that moved instructions or
 * edges.  The phis are explicit copies by now: no block has any. */
static void ra_rebuild_cfg(TCCIRState *ir, IRCFG **cfg, IRSSAState *ssa)
{
  tcc_ir_cfg_free(*cfg);
  *cfg = tcc_ir_cfg_build(ir);
  tcc_ir_cfg_compute_dominators(*cfg);
  ssa->cfg = *cfg;
  ssa->block_phis = tcc_realloc(ssa->block_phis, (*cfg)->num_blocks * sizeof(IRPhiNode *));
  memset(ssa->block_phis, 0, (*cfg)->num_blocks * sizeof(IRPhiNode *));
}

void tcc_ir_ssa_regalloc(TCCIRState *ir, const RegAllocTarget *target, int spill_base)
{
  IRCFG *cfg = NULL;
  IRSSAState *ssa = NULL;
  if (!ir || !target) return;
  if (!tcc_ir_ssa_prepare(ir, &cfg, &ssa))
    return;
  tcc_ir_ssa_regalloc_ssa(ir, cfg, ssa, target, spill_base);
}

void tcc_ir_ssa_regalloc_ssa(TCCIRState *ir, IRCFG *cfg, IRSSAState *ssa,
                             const RegAllocTarget *target, int spill_base)
{
  if (!ir || !cfg || !ssa || !target) return;
  int ra_ch;
  TCCPassTimer ra2_pt;
  RAPhiStats phi_stats = {0};

  tcc_ir_restamp_ldouble(ir);

  /* Set types from operand btypes (same as tcc_ir_live_analysis).
   * Skip lvalue operands: when is_lval=1 the vreg holds a pointer (32-bit)
   * and the btype describes the pointed-to value, not the pointer itself. */
  for (int i = 0; i < ir->next_instruction_index; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    IROperand dest = tcc_ir_op_get_dest(ir, q);
    if (irop_config[q->op].has_dest && tcc_ir_vreg_is_valid(ir, irop_get_vreg(dest)) && !dest.is_lval) {
      int btype = irop_get_btype(dest);
      if (btype == IROP_BTYPE_FLOAT32 || btype == IROP_BTYPE_FLOAT64)
        tcc_ir_vreg_type_set_fp(ir, irop_get_vreg(dest), 1, btype == IROP_BTYPE_FLOAT64);
      else if (btype == IROP_BTYPE_INT64 || (PTR_SIZE == 8 && btype == IROP_BTYPE_FUNC)) /* LP64: a function value is its address */
        tcc_ir_vreg_type_set_64bit(ir, irop_get_vreg(dest));
      if (dest.is_complex || irop_is_ldouble(dest))
        tcc_ir_vreg_type_set_complex(ir, irop_get_vreg(dest));
#if LDOUBLE_SIZE == 16
      if (irop_is_ldouble(dest) && irop_is_true_complex(dest))
        tcc_ir_vreg_type_set_cx_ldouble(ir, irop_get_vreg(dest));
#endif
    }
#if PTR_SIZE == 8
    /* LP64: the register an lvalue goes through holds a 64-bit address. */
    else if (irop_config[q->op].has_dest && dest.is_lval && irop_get_tag(dest) == IROP_TAG_VREG &&
             tcc_ir_vreg_is_valid(ir, irop_get_vreg(dest)))
      tcc_ir_vreg_type_set_64bit(ir, irop_get_vreg(dest));
#endif
    IROperand src1 = tcc_ir_op_get_src1(ir, q);
    if (irop_config[q->op].has_src1 && tcc_ir_vreg_is_valid(ir, irop_get_vreg(src1)) && !src1.is_lval) {
      int btype = irop_get_btype(src1);
      if (btype == IROP_BTYPE_FLOAT32 || btype == IROP_BTYPE_FLOAT64)
        tcc_ir_vreg_type_set_fp(ir, irop_get_vreg(src1), 1, btype == IROP_BTYPE_FLOAT64);
      else if (btype == IROP_BTYPE_INT64 || (PTR_SIZE == 8 && btype == IROP_BTYPE_FUNC)) /* LP64: a function value is its address */
        tcc_ir_vreg_type_set_64bit(ir, irop_get_vreg(src1));
      if (src1.is_complex || irop_is_ldouble(src1))
        tcc_ir_vreg_type_set_complex(ir, irop_get_vreg(src1));
#if LDOUBLE_SIZE == 16
      if (irop_is_ldouble(src1) && irop_is_true_complex(src1))
        tcc_ir_vreg_type_set_cx_ldouble(ir, irop_get_vreg(src1));
#endif
    }
#if PTR_SIZE == 8
    else if (irop_config[q->op].has_src1 && src1.is_lval && irop_get_tag(src1) == IROP_TAG_VREG &&
             tcc_ir_vreg_is_valid(ir, irop_get_vreg(src1)))
      tcc_ir_vreg_type_set_64bit(ir, irop_get_vreg(src1));
#endif
    IROperand src2 = tcc_ir_op_get_src2(ir, q);
    if (irop_config[q->op].has_src2 && tcc_ir_vreg_is_valid(ir, irop_get_vreg(src2)) && !src2.is_lval) {
      int btype = irop_get_btype(src2);
      if (btype == IROP_BTYPE_FLOAT32 || btype == IROP_BTYPE_FLOAT64)
        tcc_ir_vreg_type_set_fp(ir, irop_get_vreg(src2), 1, btype == IROP_BTYPE_FLOAT64);
      else if (btype == IROP_BTYPE_INT64 || (PTR_SIZE == 8 && btype == IROP_BTYPE_FUNC)) /* LP64: a function value is its address */
        tcc_ir_vreg_type_set_64bit(ir, irop_get_vreg(src2));
      if (src2.is_complex || irop_is_ldouble(src2))
        tcc_ir_vreg_type_set_complex(ir, irop_get_vreg(src2));
#if LDOUBLE_SIZE == 16
      if (irop_is_ldouble(src2) && irop_is_true_complex(src2))
        tcc_ir_vreg_type_set_cx_ldouble(ir, irop_get_vreg(src2));
#endif
    }
#if PTR_SIZE == 8
    else if (irop_config[q->op].has_src2 && src2.is_lval && irop_get_tag(src2) == IROP_TAG_VREG &&
             tcc_ir_vreg_is_valid(ir, irop_get_vreg(src2)))
      tcc_ir_vreg_type_set_64bit(ir, irop_get_vreg(src2));
#endif
  }

  /* Propagate types from phi nodes to their dest AND operand vregs.
   * SSA rename creates new TEMPs that may only appear with INT32 btype
   * in their defining instruction, but the phi btype reflects the
   * original variable's type.  Phi resolution will insert ASSIGN copies
   * with the phi btype, so codegen will expect 64-bit values from these
   * vregs even if their defs used INT32 btype. */
  if (ssa->block_phis) {
    for (int b = 0; b < cfg->num_blocks; b++) {
      for (IRPhiNode *phi = ssa->block_phis[b]; phi; phi = phi->next) {
        int is_fp = (phi->btype == IROP_BTYPE_FLOAT32 || phi->btype == IROP_BTYPE_FLOAT64);
        int is_i64 = (phi->btype == IROP_BTYPE_INT64);
        int is_dbl = (phi->btype == IROP_BTYPE_FLOAT64);
        /* Check original variable type as fallback */
        if (!is_fp && !is_i64 && phi->orig_vreg >= 0 &&
            tcc_ir_vreg_is_valid(ir, phi->orig_vreg)) {
          IRLiveInterval *orig_li = tcc_ir_vreg_live_interval(ir, phi->orig_vreg);
          if (orig_li) {
            if (orig_li->is_llong) is_i64 = 1;
            if (orig_li->is_float) { is_fp = 1; is_dbl = orig_li->is_double; }
          }
        }
        if (!is_fp && !is_i64) continue;

        /* Propagate to dest vreg */
        int32_t dv = phi->dest_vreg;
        if (dv >= 0 && tcc_ir_vreg_is_valid(ir, dv)) {
          if (is_fp) tcc_ir_vreg_type_set_fp(ir, dv, 1, is_dbl);
          if (is_i64) tcc_ir_vreg_type_set_64bit(ir, dv);
        }
        /* Propagate to all operand vregs (phi sources) */
        for (int pi = 0; pi < phi->num_operands; pi++) {
          int32_t ov = phi->operands[pi].vreg;
          if (ov >= 0 && tcc_ir_vreg_is_valid(ir, ov)) {
            if (is_fp) tcc_ir_vreg_type_set_fp(ir, ov, 1, is_dbl);
            if (is_i64) tcc_ir_vreg_type_set_64bit(ir, ov);
          }
        }
      }
    }
  }

#if PTR_SIZE == 8
  ra_lp64_widen_addresses(ir, ssa, cfg);
#endif

  /* Resolve phis BEFORE register allocation: insert ASSIGN copies at
   * predecessor block ends so phi-DSTs and phi-SRCs become regular SSA
   * temps with non-overlapping intervals. Without this, the linear scan
   * sees phi-DST intervals that span the whole loop body alongside their
   * phi-SRC operands' intervals (also spanning the body), creating
   * artificial register pressure across loops. After this pass the IR
   * is no longer in SSA form; ra_build_intervals scans the explicit
   * copies and produces concrete intervals. */
  /* Extensions of values already extended become copies.  Here, while the
   * phis are still explicit and after every pass that rewrites a load or an
   * extension (known_ext.c). */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:known_ext"))
  {
    int ke_changes;
    TCC_PASS_TIMED(ke_changes, "ra:known_ext", tcc_ir_known_ext(ir, ssa));
    if (ke_changes)
      tcc_ir_dump_after_pass(ir, "ra:known_ext");
  }

  ra_phi_resolve_pre_ra_mode = 1;
  tcc_pass_timing_begin(&ra2_pt, "ra2:phis_folds");
  ra_resolve_phis(ir, cfg, ssa, &phi_stats);
  tcc_ir_check_ssa(NULL);
  ra_phi_resolve_pre_ra_mode = 0;
  /* Both arrays were rebuilt with the old ones still in place, so on a large
   * function they landed in slow memory, and fast memory has just come free. */
  tcc_ir_settle(ir);
  /* The one edit that makes a phi disappear: every dump before this one can
   * have phis in it (with -dump-ir-passes=ssa_phi to see them) and no dump
   * after it can, because there is no phi left to show. */
  tcc_ir_dump_after_pass(ir, "ra_resolve_phis");
  if (TCC_OPT(tcc_state, opt_dead_store))
    tcc_ir_analyze_param_nocapture(ir, tcc_state->cur_func_sym);
  dbg_scan_imm_dest(ir,"ra_resolve_phis");

  /* Collapse "TMP <- const; T_phi <- TMP" chains the phi resolver leaves
   * behind in dense switch case bodies. Each fold drops one ASSIGN and one
   * SSA temp from the case body, cutting both the per-case instruction count
   * and the phi-temp live ranges that drive the linear scan into spills. */
  if (!ra_o0_direct(ir))
    ra_fold_phi_const_chain(ir);
  dbg_scan_imm_dest(ir,"ra_fold_phi_const_chain");

  /* Once the per-case bodies are canonicalised to "T_phi <- const; JMP merge",
   * try to rewrite the entire SWITCH_TABLE dispatch into a single SWITCH_LOAD
   * against an inline value table.  Must run after the phi-const fold above
   * (which produces the canonical body shape) and before live-interval
   * construction (which would otherwise see the now-dead case bodies). */
  tcc_ir_opt_switch_to_data(ir);
  dbg_scan_imm_dest(ir,"switch_to_data");

  /* Fold CMP + JUMPIF where both operands resolve to constants within the
   * same basic block. Phi resolution often materializes the entry-path
   * constant of a loop counter right before its bound check; folding the
   * dead skip-loop block removes the carrier-vreg copies it contains and
   * cuts the carriers' live ranges, easing register pressure. */
  ra_fold_const_branches(ir);
  dbg_scan_imm_dest(ir,"ra_fold_const_branches");

  /* const_memcpy_fwd: by this point the SSA opt fold (ssa_opt_fold's
   * bit-complement / SCCP / GVN) has materialised compile-time-constant
   * aggregate values (e.g. pr60502's `*x |= *x ^ {-1,...}` → all-0xFF), and
   * the IR is de-SSA'd flat form.  Rewrite a constant-filled non-escaping
   * stack buffer copied by an aligned AEABI mem* helper into direct wide
   * constant stores to the destination, dropping the buffer + the call.  Must
   * run AFTER the SSA fold (which produces the constants) and BEFORE call
   * prefix / interval construction (which must see the call/stores removed).
   * The codegen STRD-imm peephole then pairs the word stores into `strd`. */
  if (TCC_OPT(tcc_state, optimize) >= 1)
    tcc_ir_opt_const_memcpy_to_dest(ir);

  /* A small by-value struct argument read from a frame slot whose words were
   * just stored (the Zig C backend's `[]T` arguments) becomes one scalar PARAM
   * per word, so the stores, the slot, and the tail-call blocker go.  After
   * phi resolution so the stores' values are plain vregs; needs the CFG rebuilt
   * as it inserts the extra PARAMs (opt/flat/memory/struct_arg_split.c). */
  if (TCC_OPT(tcc_state, optimize) >= 1 && tcc_ir_opt_struct_arg_split(ir) > 0) {
    ra_rebuild_cfg(ir, &cfg, ssa);
  }
  tcc_ir_dump_after_pass(ir, "ra:struct_arg_split");

  /* Park a global address reloaded across calls in a callee-saved register for
   * its whole live range instead of reloading it from the literal pool at each
   * call-separated use.  Runs here — after phi resolution de-SSA'd the IR — so
   * prepending entry materializations can't desync phi resolution; block_phis
   * is emptied, so rebuilding the CFG (which the inserts invalidate) is safe.
   * -O2 only (GCC likewise only parks globals at -O2); the loop variant is
   * LICM and runs with it from -O1.
   * docs/plans/gap_a_ssa_var_index_addr_prop.md (gap ②). */
  /* Before the hoists: a compare constant one step from an encodable one is
   * moved there instead of being parked in a register (cmp_imm_swap.c). */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:cmp_imm_adjust"))
    tcc_ir_opt_cmp_imm_adjust(ir);
  if (tcc_state && (TCC_OPT(tcc_state, optimize) >= 2 || TCC_OPT(tcc_state, opt_licm))) {
    const int park = TCC_OPT(tcc_state, optimize) >= 2;
    int addr_changes = 0;
    /* Before the address hoists, so it matches operands the frontend built
     * (which carry IROP_AUX_NONVOLATILE) rather than bases synthesized by a
     * pass.  Here rather than in the flat pipeline because the two reads it
     * collapses only name the same address temp once GVN has run — see the
     * header of source/opt/flat/memory/deref_operand_cse.c. */
    if (park)
      addr_changes += tcc_ir_opt_deref_operand_cse(ir);
    if (park && !tcc_ir_opt_pass_disabled("ssa:global_addr_hoist"))
      addr_changes += tcc_ir_ssa_opt_global_addr_hoist(ir);
    if (TCC_OPT(tcc_state, opt_licm) && !tcc_ir_opt_pass_disabled("ssa:loop_addr_hoist"))
      addr_changes += tcc_ir_ssa_opt_loop_addr_hoist(ir);
    if (park && !tcc_ir_opt_pass_disabled("ssa:local_addr_cse"))
      addr_changes += tcc_ir_ssa_opt_local_addr_cse(ir);
    /* Same reason these three run here: an indexed access's STACKOFF base is a
     * DIRECT frame reference that slot-based alias analysis reads precisely, so
     * parking it in a register may only happen once every alias-sensitive pass
     * is done (early it miscompiles gcc.c-torture pr51466). */
    if (park && !tcc_ir_opt_pass_disabled("ssa:stackoff_indexed_base_cse"))
      addr_changes += tcc_ir_opt_stackoff_indexed_base_cse(ir);
    /* After the hoists above: the constants they parked are vregs now. */
    if (park && tcc_state->optimize_size && !tcc_ir_opt_pass_disabled("ssa:os_const_share"))
      addr_changes += tcc_ir_ssa_opt_os_const_share(ir);
    if (addr_changes > 0) {
      ra_rebuild_cfg(ir, &cfg, ssa);
    }
  }
  tcc_ir_dump_after_pass(ir, "ssa:global_addr_hoist");

  /* `CMP; t <- SETIF; TEST_ZERO t; JUMPIF` -> `CMP; JUMPIF`, again.  The flat
   * pipeline's setif_fuse runs before SSA, when the Zig C backend's one
   * `bool t` per function is still a single VAR with copies and several
   * reads; SSA renaming gives each check its own single-use temp, and those
   * quartets used to reach codegen as ITE/MOV/MOV/CMP/branch.  Here phis are
   * explicit copies, so the use scan sees every read. */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:setif_fuse"))
  {
    int branch_changes = 0;
    for (int round = 0; round < 8; round++) {
      int c = tcc_ir_opt_bool_diamond_branch(ir);
      if (!c)
        break;
      c += tcc_ir_opt_eliminate_fallthrough(ir);
      c += tcc_ir_opt_jump_threading(ir);
      if (TCC_OPT(tcc_state, opt_dce))
        c += tcc_ir_opt_dce(ir);
      tcc_ir_opt_compact_nops(ir);
      branch_changes += c;
    }
    /* The last redirect's arm dies in the round's own dce, but the JUMP it
     * left behind only becomes a jump-to-next afterwards -- one more cleanup
     * round, or the fuse passes below still see it between a SETIF and its
     * test and decline (the && diamonds of the Zig C backend).  Only when a
     * redirect happened: a diamond-free function must not run these passes
     * here at all (shl32_or codegen reads state the extra compaction
     * invalidates). */
    if (branch_changes > 0) {
      tcc_ir_opt_eliminate_fallthrough(ir);
      tcc_ir_opt_jump_threading(ir);
      if (TCC_OPT(tcc_state, opt_dce))
        tcc_ir_opt_dce(ir);
      tcc_ir_opt_compact_nops(ir);
    }
    /* What SSA's dead-store elimination emptied: a branch over nothing, and
     * between a SETIF and its test the copies of a scalarized struct. */
    if (branch_changes || (!tcc_ir_opt_pass_disabled("ra:jumpif_to_next") && tcc_ir_drop_jumpif_to_next(ir) > 0))
    {
      /* A branch went: the blocks the allocator works on change with it. */
      ra_rebuild_cfg(ir, &cfg, ssa);
    }
    tcc_ir_opt_setif_branch_fuse(ir);
  }
  tcc_ir_dump_after_pass(ir, "ra:setif_fuse");

  /* Promotion exposes new invariants; phis are explicit copies now. */
  RA_FLAT_PASS(ra_ch, "ra:licm", TCC_OPT(tcc_state, opt_licm) && !tcc_ir_opt_pass_disabled("ssa:licm"),
               ssa_opt_licm_late(ir));
  if (ra_ch > 0) {
    ra_rebuild_cfg(ir, &cfg, ssa);
  }

  /* Product + zero-extended words -> UMAAL.  Last of the IR rewrites: every
   * pass before this point is unaware of TCCIR_OP_UMAAL; the allocator and
   * everything after it read its accumulator via tcc_ir_op_is_mac. */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:umaal"))
    ra_fuse_umaal(ir);
  tcc_ir_dump_after_pass(ir, "ra:umaal");

  /* Float product + add/sub -> VFMA/VFMS/VFNMS, where the source lets them
   * contract (opt/ra/fma_fusion.c).  Unseen by every pass before, as UMAAL. */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:fma") && ra_fuse_fma(ir))
    tcc_ir_dump_after_pass(ir, "ra:fma");
  /* Sign-extended halfwords into MUL / MLA -> SMUL<x><y> / SMLA<x><y> (DSP
   * extension), the extensions dropped.  After ra:umaal for the same reason. */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:smulxy") && ra_fuse_smulxy(ir))
    tcc_ir_dump_after_pass(ir, "ra:smulxy");

  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:bump_sink") && ra_bump_sink(ir))
    tcc_ir_dump_after_pass(ir, "ra:bump_sink");

  /* A copied word's load moves down to its store (opt/ra/load_sink.c): SRA
   * leaves a struct copy as all its loads, then all its stores. */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:load_sink") && ra_load_sink(ir))
    tcc_ir_dump_after_pass(ir, "ra:load_sink");

  /* A 64-bit mask test with a zero word reads the other word only; a temp
   * copied into a variable is computed straight into it (opt/ra/load_sink.c). */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:and64_test_half") && ra_and64_test_half(ir))
    tcc_ir_dump_after_pass(ir, "ra:and64_test_half");
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:tmp_into_var") && ra_tmp_into_var(ir))
    tcc_ir_dump_after_pass(ir, "ra:tmp_into_var");

  /* A pure value computed in a loop but read only in a single-predecessor exit
   * block sinks there (opt/ra/exit_sink.c): one instruction per iteration and a
   * register held around the loop for a value needed once.  Changes block
   * boundaries, so the CFG is rebuilt like after ra:branch_thread below. */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:exit_sink") && ra_exit_sink(ir))
  {
    ra_rebuild_cfg(ir, &cfg, ssa);
    tcc_ir_dump_after_pass(ir, "ra:exit_sink");
  }

  /* Edges into a join whose test they already decide go straight to the
   * successor it picks (opt/ra/branch_thread.c).  Before dead_def, which
   * then drops the constant moves only the join read. */
  if (TCC_OPT(tcc_state, optimize) >= 1 && TCC_OPT(tcc_state, opt_jump_threading) && !tcc_ir_opt_pass_disabled("ra:branch_thread") &&
      ra_thread_known_branches(ir))
  {
    ra_rebuild_cfg(ir, &cfg, ssa);
    tcc_ir_dump_after_pass(ir, "ra:branch_thread");
  }

  /* `C <- x; JMP L` into a block that only returns C becomes `RETURNVALUE x`
   * (opt/ra/return_sink.c): no carrier register held from the first arm to
   * the shared return. */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:return_sink") && ra_return_sink(ir))
  {
    ra_rebuild_cfg(ir, &cfg, ssa);
    tcc_ir_dump_after_pass(ir, "ra:return_sink");
  }

  /* Dead definitions must be removed before coalescing erases copies between vregs sharing a register. */
  int cleanup_changes = 0;
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("dead_def") &&
      (cleanup_changes = tcc_ir_dead_def(ir)))
    tcc_ir_dump_after_pass(ir, "dead_def");

  /* Remove dead frame bytes before computing call crossings and live intervals. */
  {
    int dfe_inserted = 0;
    if (TCC_OPT(tcc_state, optimize) >= 1 && tcc_ir_frame_dead_bytes(ir, &dfe_inserted))
    {
      cleanup_changes++;
      if (dfe_inserted)
      {
        /* as after the address hoists above */
        ra_rebuild_cfg(ir, &cfg, ssa);
      }
      tcc_ir_dump_after_pass(ir, "frame_dfe");
      if (!tcc_ir_opt_pass_disabled("dead_def"))
        tcc_ir_dead_def(ir);
    }
  }

  /* Dead result-buffer stores and copies can hide error-tag joins from the earlier threading pass. */
  if (cleanup_changes && TCC_OPT(tcc_state, opt_jump_threading) &&
      !tcc_ir_opt_pass_disabled("ra:branch_thread") && !tcc_ir_opt_pass_disabled("ra:branch_thread_post_frame") &&
      ra_thread_known_branches(ir)) {
    ra_rebuild_cfg(ir, &cfg, ssa);
    tcc_ir_dump_after_pass(ir, "ra:branch_thread_post_frame");
    if (!tcc_ir_opt_pass_disabled("dead_def"))
      tcc_ir_dead_def(ir);
  }
  tcc_ir_check_pass(ir, "dead_def_post_frame");
  tcc_ir_check_alloc(); /* from here on registers, not names, say what a read sees */

  int *call_prefix = NULL;
  SSAInterval *intervals = NULL;
  int interval_count = 0;
  int max_vreg_pos = 0;
  uint64_t dirty_int = 0, dirty_fp = 0;
  int parked_split = 0;
  for (int round = 0;; round++) {
    /* Build call prefix for call-crossing detection */
    call_prefix = ra_build_call_prefix(ir);

    /* Build SSA live intervals */
    intervals = NULL;
    interval_count = 0;
    max_vreg_pos = 0;
    tcc_pass_timing_end(&ra2_pt, -1);
    tcc_pass_timing_begin(&ra2_pt, "ra2:intervals");
    ra_build_intervals(ir, cfg, ssa, &intervals, &interval_count, call_prefix, &max_vreg_pos);
    tcc_pass_timing_end(&ra2_pt, -1);
    tcc_pass_timing_begin(&ra2_pt, "ra2:hints");
    if (!ra_o0_direct(ir))
      ra_build_narrow_weights(ir, target, intervals, interval_count, max_vreg_pos);

    /* Build phi register hints. block_phis is empty after pre-RA resolution,
     * so the phi-based pass is a no-op; the assign-based pass picks up
     * the explicit copies emitted at predecessor block ends. */
    if (!ra_o0_direct(ir))
      ra_build_phi_hints(intervals, interval_count, ssa, cfg, max_vreg_pos);
    if (!ra_o0_direct(ir))
      ra_build_assign_hints(intervals, interval_count, ir, max_vreg_pos);
    if (!ra_o0_direct(ir))
      ra_build_load_param_hints(intervals, interval_count, ir, max_vreg_pos);
    if (!ra_o0_direct(ir))
      ra_build_bfi_hints(intervals, interval_count, ir, max_vreg_pos);
#ifdef TCC_TARGET_X86_64
    if (!ra_o0_direct(ir) && !tcc_ir_opt_pass_disabled("ra:two_address"))
      ra_build_two_address_hints(intervals, interval_count, ir, max_vreg_pos);
#endif
    if (!ra_o0_direct(ir))
      ra_build_outgoing_param_hints(intervals, interval_count, ir, max_vreg_pos);

    /* Graph-based coalescing (accurate liveness + interference) — merges
     * copy-related non-interfering vregs, including multi-predecessor merge-phis
     * the in-scan transfer cannot handle.  Gated by TCC_COALESCE. */
    tcc_pass_timing_end(&ra2_pt, -1);
    tcc_pass_timing_begin(&ra2_pt, "ra2:coalesce_g");
    if (!ra_o0_direct(ir))
      ra_coalesce_graph(ir, intervals, interval_count, max_vreg_pos);
    tcc_pass_timing_end(&ra2_pt, -1);
    tcc_pass_timing_begin(&ra2_pt, "ra2:scan");

    /* Run linear scan */
    dirty_int = 0;
    dirty_fp = 0;
    int n_instr = ir->next_instruction_index;
    int has_call = call_prefix && n_instr > 0 && call_prefix[n_instr] > 0;
    RaAliveInfo alive;
    memset(&alive, 0, sizeof alive);
    if (ra_alive_worth_building(ir, intervals, interval_count))
      ra_alive_build(ir, &alive, max_vreg_pos);
    /* Drop the frame objects nothing references any more so spills go right
     * below the live ones (frame.c).  Here, after the SSA passes: some of them
     * add direct frame references (loop_const_sim's residual stores), and the
     * layout must see every reference the code will make. */
    if (round == 0 && tcc_state && TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("frame_relayout"))
    {
      tcc_ir_frame_relayout(ir, &spill_base);
      /* A word copy the relayout merged (frame.c) took its moves with it:
       * a temporary whose defining load and only use are both gone needs no
       * register any more. */
      for (int i = 0; i < interval_count; i++)
      {
        SSAInterval *iv = &intervals[i];
        if (TCCIR_DECODE_VREG_TYPE(iv->vreg) == TCCIR_VREG_TYPE_TEMP && iv->coalesce_to < 0 && !iv->co_member &&
            iv->start < iv->end && iv->end < (uint32_t)ir->next_instruction_index &&
            ir->compact_instructions[iv->start].op == TCCIR_OP_NOP &&
            ir->compact_instructions[iv->end].op == TCCIR_OP_NOP)
          intervals[i--] = intervals[--interval_count];
      }
    }
    ra_linear_scan(ir, intervals, interval_count, target, spill_base, &dirty_int, &dirty_fp,
                   max_vreg_pos, has_call, &alive);
    ra_alive_free(&alive);
    tcc_pass_timing_end(&ra2_pt, -1);
    tcc_pass_timing_begin(&ra2_pt, "ra2:finish");

    /* Propagate each coalesced member's allocation from its representative (which
     * the scan allocated; members were skipped).  coalesce_to holds the rep's
     * vreg (stable across the scan's qsort); resolve via a vreg->interval search. */
    {
      int any = 0;
      for (int i = 0; i < interval_count && !any; i++)
        if (intervals[i].coalesce_to >= 0) any = 1;
      if (any) {
        /* The first interval of each vreg that is its own representative. */
        const int slots = 4 * max_vreg_pos;
        int *rep = tcc_malloc(sizeof(int) * (slots + 1));
        for (int k = 0; k < slots; k++)
          rep[k] = -1;
#define RA_REP_SLOT(vr) (TCCIR_DECODE_VREG_TYPE(vr) * max_vreg_pos + TCCIR_DECODE_VREG_POSITION(vr))
        for (int j = interval_count - 1; j >= 0; j--)
          if (intervals[j].coalesce_to < 0)
            rep[RA_REP_SLOT(intervals[j].vreg)] = j;
        for (int i = 0; i < interval_count; i++) {
          if (intervals[i].coalesce_to < 0) continue;
          const int j = rep[RA_REP_SLOT(intervals[i].coalesce_to)];
          if (j < 0) continue;
          intervals[i].r0 = intervals[j].r0;
          intervals[i].r1 = intervals[j].r1;
          intervals[i].stack_location = intervals[j].stack_location;
        }
#undef RA_REP_SLOT
        tcc_free(rep);
      }
    }

    /* A hoisted address or constant the scan spilled first gets one try at a
     * register: a value live through its loop but not read there gives up its
     * own (the live-through group of ra_split_spilled). */
    if (!parked_split && ir->hoisted_addr_n && TCC_OPT(tcc_state, optimize) >= 2 &&
        !tcc_ir_opt_pass_disabled("ra:parked_split")) {
      int spilled = 0;
      for (int i = 0; i < interval_count && !spilled; i++)
        spilled = intervals[i].r0 < 0 && intervals[i].stack_location != 0 && ra_is_hoisted(ir, intervals[i].vreg);
      if (spilled) {
        parked_split = 1;
        if (ra_split_spilled(ir, cfg, intervals, interval_count, max_vreg_pos, call_prefix, RA_SPLIT_PARKED) > 0) {
          tcc_free(intervals);
          intervals = NULL;
          tcc_free(call_prefix);
          call_prefix = NULL;
          ra_rebuild_cfg(ir, &cfg, ssa);
          round--; /* not a splitting round either */
          continue;
        }
      }
    }

    /* A hoisted address the scan spilled is worse than none: undo it and
     * allocate again (ra_unhoist_one). */
    if (TCC_OPT(tcc_state, optimize) >= 1 &&
        ra_unhoist_spilled_intervals(ir, intervals, interval_count) > 0) {
      tcc_free(intervals);
      intervals = NULL;
      tcc_free(call_prefix);
      call_prefix = NULL;
      round--; /* not a splitting round; each temp is undone at most once */
      continue;
    }

    /* Spill-driven splitting: rewrite the spilled values' uses, then allocate
     * again from scratch (see ra_split_spilled).  The rescan after the first
     * split evicts new loop carriers (the temps it made take registers), which
     * reload every iteration unless split in turn: a second round, loop groups
     * only -- def/reload groups again just reshuffle pressure (Wyhash.update
     * +4% with them). */
    if (round < 2 && TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("ra:spill_split") &&
        ra_split_spilled(ir, cfg, intervals, interval_count, max_vreg_pos, call_prefix,
                         round > 0 ? RA_SPLIT_LOOPS : RA_SPLIT_ALL) > 0) {
      tcc_free(intervals);
      intervals = NULL;
      tcc_free(call_prefix);
      call_prefix = NULL;
      ra_rebuild_cfg(ir, &cfg, ssa);
      continue;
    }
    break;
  }

  if (TCC_LOG_LS) {
    for (int i = 0; i < interval_count; i++) {
      if (intervals[i].stack_location != 0 &&
          ra_phi_stats_has_participant(&phi_stats, intervals[i].vreg))
        phi_stats.participant_spills++;
    }
    LOG_LS("phi_stats operands=%d parallel_requested=%d parallel_emitted=%d cycle_temporaries=%d participant_spills=%d",
           phi_stats.phi_operands, phi_stats.parallel_requested,
           phi_stats.parallel_emitted, phi_stats.cycle_temporaries,
           phi_stats.participant_spills);
  }

  /* Write results to IR + LS state */
  ra_write_results(ir, intervals, interval_count);
  ir->ls.dirty_registers = dirty_int;
  ir->ls.dirty_float_registers = dirty_fp;

  /* Nothing below reads the SSA intervals, the call prefix, the SSA state or
   * this CFG (ra_refine_live_regs_accurate builds its own): free them now so
   * they do not add to the bitmap/refine allocations, which set the
   * per-function heap peak of large functions. */
  tcc_free(phi_stats.participants);
  tcc_free(intervals);
  if (call_prefix) tcc_free(call_prefix);
  tcc_ir_ssa_free(ssa);
  tcc_ir_cfg_free(cfg);

  /* Phi resolution already happened before ra_build_intervals (above).
   * The instruction stream now has explicit ASSIGN copies; ssa->block_phis
   * is cleared. We just need to build the live_regs bitmap from the
   * intervals the linear scan produced. */
  ra_build_live_regs_bitmap(ir);
  if (!ra_o0_direct(ir))
    ra_refine_live_regs_accurate(ir);

  /* Strip dead phi copies now that allocation and every liveness/scratch
   * bitmap are final.  A phi copy into a never-read temp is dead code whose
   * register the scan may have reused for a value live across the merge; left
   * in, it clobbers that value (seed 198468).  Running it here — after the
   * bitmaps — keeps the allocation identical and only drops dead instructions. */
  if (!ra_o0_direct(ir)) /* no phi copies at -O0 */
    ra_eliminate_dead_reg_copies(ir);

  ra_repair_incomplete_calls(ir);

  ra_unhoist_spilled_addrs(ir);
  if (TCC_OPT(tcc_state, optimize) >= 1)
    ra_remat_spilled_temps(ir);
  ra_mark_rematerializable(ir);

  tcc_pass_timing_end(&ra2_pt, -1);
}
