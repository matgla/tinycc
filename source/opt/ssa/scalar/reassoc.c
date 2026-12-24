/*
 *  TCC IR - SSA Reassociation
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
#include "ssa_opt.h"
#include "opt_dsl.h"
#include "opt_dsl_ssa.h"
#include "opt/ssa/reassoc.h"
#include "opt/ssa/ssa_opt_helpers.h"
#include "opt_inst_combine.h"

/* ============================================================================
 * Reassociation: reorder associative/commutative operations so that constant
 * operands bubble together, enabling the fold pass to collapse them.
 *
 *   (x + c1) + c2  →  x + (c1 + c2)   [fold handles the c1+c2 part]
 *   (x - c1) + c2  →  x + (c2 - c1)
 *   (x + c1) - c2  →  x + (c1 - c2)
 *   (x OP c1) OP c2 → x OP (c1 OP c2)   for MUL/AND/OR/XOR/SHL/SHR/SAR/ROR
 *
 * Expressed via source/opt/framework: the inner def is the single-use TEMP
 * producer of src1, resolved by PAIR; RETIRE_PAIR forwards the use onto the
 * inner's own src1.  reassoc_add_cancel additionally matches BOTH source
 * producers — PAIR binds the src1 def, the src2 def is resolved by hand.
 * ============================================================================ */

/* Combine the two immediates for `(x inner_op c1) outer_op c2`, choosing the
 * resulting opcode.  Returns 0 (no rewrite) for op pairs that do not reassociate
 * or shift amounts that would overflow 32 bits.  Mirrors the legacy switch. */
static int reassoc_combine(int outer_op, int inner_op, int32_t c1, int32_t c2,
                           int *new_op, int32_t *combined)
{
  *new_op = outer_op;
  /* The merged offset has to be an int32: (x + INT_MAX) + 2 as x + (INT_MIN + 1)
   * overflows where the source does not, and later passes read the sign. */
  if ((outer_op == TCCIR_OP_ADD || outer_op == TCCIR_OP_SUB) && (inner_op == TCCIR_OP_ADD || inner_op == TCCIR_OP_SUB))
  {
    const int64_t net = (inner_op == TCCIR_OP_ADD ? (int64_t)c1 : -(int64_t)c1) +
                        (outer_op == TCCIR_OP_ADD ? (int64_t)c2 : -(int64_t)c2);
    if (net <= INT32_MIN || net > INT32_MAX)
      return 0;
  }
  /* 32-bit wraparound is the intent: compute it unsigned (signed overflow is UB
   * in the compiler), and negate through unsigned too (-INT32_MIN). */
  if (outer_op == TCCIR_OP_ADD && inner_op == TCCIR_OP_ADD) {
    *combined = (int32_t)((uint32_t)c1 + (uint32_t)c2);
  } else if (outer_op == TCCIR_OP_ADD && inner_op == TCCIR_OP_SUB) {
    int32_t v = (int32_t)((uint32_t)c2 - (uint32_t)c1);
    *new_op = v >= 0 ? TCCIR_OP_ADD : TCCIR_OP_SUB;
    *combined = v >= 0 ? v : (int32_t)(0u - (uint32_t)v);
  } else if (outer_op == TCCIR_OP_SUB && inner_op == TCCIR_OP_ADD) {
    int32_t v = (int32_t)((uint32_t)c1 - (uint32_t)c2);
    *new_op = v >= 0 ? TCCIR_OP_ADD : TCCIR_OP_SUB;
    *combined = v >= 0 ? v : (int32_t)(0u - (uint32_t)v);
  } else if (outer_op == TCCIR_OP_SUB && inner_op == TCCIR_OP_SUB) {
    *new_op = TCCIR_OP_SUB;
    *combined = (int32_t)((uint32_t)c1 + (uint32_t)c2);
  } else if (outer_op == inner_op) {
    switch (outer_op) {
    case TCCIR_OP_MUL: *combined = (int32_t)((uint32_t)c1 * (uint32_t)c2); break;
    case TCCIR_OP_AND: *combined = c1 & c2; break;
    case TCCIR_OP_OR:  *combined = c1 | c2; break;
    case TCCIR_OP_XOR: *combined = c1 ^ c2; break;
    case TCCIR_OP_SHL:
    case TCCIR_OP_SHR:
    case TCCIR_OP_SAR:
      if (c1 + c2 >= 32) return 0;
      *combined = c1 + c2;
      break;
    case TCCIR_OP_ROR: *combined = (c1 + c2) & 31; break;
    default: return 0;
    }
  } else {
    return 0;
  }
  return 1;
}

/* `(a OP1 c1)` and `(a OP2 c2)` cancel when c1*sign1 + c2*sign2 == 0, sign from
 * ADD (+1) / SUB (-1).  64-bit accumulate to avoid INT_MIN overflow. */
static int reassoc_consts_cancel(int op1, int op2, IROperand imm1, IROperand imm2)
{
  int32_t c1 = irop_get_imm32(imm1);
  int32_t c2 = irop_get_imm32(imm2);
  int s1 = (op1 == TCCIR_OP_ADD) ? 1 : -1;
  int s2 = (op2 == TCCIR_OP_ADD) ? 1 : -1;
  return (int64_t)c1 * s1 + (int64_t)c2 * s2 == 0;
}

/* Does `base` hold the same value at the outer operation as at its producer?
 * A TEMP with at most one definition cannot change (none: an uninitialised
 * value, which cannot change either).  A PARAM that no instruction writes (a
 * store to it is a definition) cannot change either.  Any other base
 * can be redefined between the two operations, and folding the outer operation
 * onto it reads the new value: `t = x + 10; x = 100; t + 5` gave 215 for x = 1. */
static int reassoc_base_unchanged(IRSSAOptCtx *ctx, IROperand base)
{
  TCCIRState *ir = ctx->ir;
  if (irop_get_tag(base) != IROP_TAG_VREG)
    return 1; /* a constant or a symbol address */
  int32_t vr = irop_get_vreg(base);
  /* An address-taken variable changes through a store or a call that writes
   * the storage a pointer to it names -- no definition under its name. */
  if (tcc_ir_vreg_flag_addrtaken_get(ir, vr))
    return 0;
  switch (TCCIR_DECODE_VREG_TYPE(vr)) {
  case TCCIR_VREG_TYPE_TEMP: {
    IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
    return vi && ssa_opt_def_total(vi) <= 1;
  }
  case TCCIR_VREG_TYPE_PARAM:
    for (int k = 0; k < ir->next_instruction_index; k++) {
      IRQuadCompact *q = &ir->compact_instructions[k];
      if (!irop_config[q->op].has_dest)
        continue;
      IROperand d = tcc_ir_op_get_slot(ir, q, 0);
      if (irop_get_tag(d) == IROP_TAG_VREG && !d.is_lval && irop_get_vreg(d) == vr)
        return 0;
    }
    return 1;
  default:
    return 0;
  }
}

/* (x OP c1) OP c2 → x OP (c1 OP c2).  Serves every reassociable binary op; the
 * generator reads q->op at runtime, so one dispatch covers the whole table.
 * Single-use inner def only: this pass runs late (just before RA), so forwarding
 * a multi-use base into the outer op extends the base's live range and spills in
 * large high-pressure blocks (measured: rijndael encrypt/decrypt +15 each, with
 * only synthetic-test wins). */
OPT_GEN_SSA(reassoc_bin, 0) {
  int new_op = 0;
  int32_t combined = 0;
  MATCH();
  BIND(dest);
  BIND(src2);
  GUARD(
    when(is_imm32(src2));
    and_not(tcc_ir_barrel_shift_at(ir, q)));
  PAIR(.link = IR_PAIR_DEF_OF_SRC1, .op = -1, .single_use = 1);
  PBIND(dest);
  PBIND(src1);
  PBIND(src2);
  GUARD(
    when(is_imm32(psrc2));
    and_not(psrc1.is_lval);
    and_not(irop_is_local(psrc1));
    and_not(irop_is_llocal(psrc1));
    and_not(tcc_ir_barrel_shift_at(ir, &ir->compact_instructions[pidx]));
    /* A signed ADD/SUB is taken not to overflow; one that absorbs an unsigned,
     * wrapping, inner ADD/SUB is not (pr55137). */
    and_not((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && pdest.is_unsigned && !dest.is_unsigned);
    and(reassoc_base_unchanged(ctx, psrc1));
    and(reassoc_combine(q->op, pop, (int32_t)psrc2.u.imm32,
                        (int32_t)src2.u.imm32, &new_op, &combined)));
  RETIRE_PAIR(psrc1, 0);
  REWRITE(set_op(new_op), set_src1_ref(psrc1), set_src2_imm(combined, dest.btype));
}

/* `T = ASSIGN symref(S,+A); T2 = T ± imm` → `T2 = ASSIGN symref(S, A±imm)`.
 * cprop does
 * not forward address constants into arithmetic, so the symref stays behind a
 * single-def TEMP producer.  Fires only when the producer is single-use: then
 * the producer dies and the rewrite is 3 instrs -> 2.  With a shared base the
 * distinct-addend materializations (movw/movt each) cost more than the
 * per-use `adds` they replace — measured: strlen-3/4 test_array_* +25,
 * 20021120-1::foo +118 swing (kill a -115 win) vs only +6 of multi-use fixes.
 * The direct `symref(S,+A) ± imm` operand form is ssa:fold's
 * fold_symref_addend. */
OPT_GEN_SSA(reassoc_symref_def, 0) {
  MATCH();
  BIND(src2);
  GUARD(
    when(q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB);
    and(is_imm32(src2));
    and_not(tcc_ir_barrel_shift_at(ir, q)));
  PAIR(.link = IR_PAIR_DEF_OF_SRC1, .op = TCCIR_OP_ASSIGN, .single_use = 1);
  PBIND(src1);
  GUARD(
    when(irop_get_tag(psrc1) == IROP_TAG_SYMREF && !psrc1.is_lval));
  IRPoolSymref *sr = irop_get_symref_ex(ir, psrc1);
  if (!sr || !sr->sym)
    return 0;
  int64_t na = (int64_t)sr->addend +
               ((q->op == TCCIR_OP_SUB) ? -(int64_t)(int32_t)src2.u.imm32
                                        : (int64_t)(int32_t)src2.u.imm32);
  if (na != (int32_t)na)
    return 0;
  if (ssa_opt_symref_defer_to_indexed_deref(ctx, q, sr, na))
    return 0;
  uint32_t nidx = tcc_ir_pool_add_symref(ir, sr->sym, (int32_t)na, sr->flags);
  IROperand nsrc = irop_make_symref(-1, nidx, 0,
                                    irop_get_btype(psrc1));
  nsrc.is_unsigned = psrc1.is_unsigned;
  RETIRE_PAIR(nsrc, 1);
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_ref(nsrc));
}

/* (a + c) + (a - c) → a + a (and the symmetric orderings): both operands are
 * single-use TEMPs defined by ADD/SUB of the same base by canceling constants. */
OPT_GEN_SSA(reassoc_add_cancel, TCCIR_OP_ADD) {
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);
  GUARD(
    when(src1.tag == IROP_TAG_VREG);
    and(src2.tag == IROP_TAG_VREG);
    and_not(src1.is_lval);
    and_not(src2.is_lval);
    and(TCCIR_DECODE_VREG_TYPE(vreg(src1)) == TCCIR_VREG_TYPE_TEMP);
    and(TCCIR_DECODE_VREG_TYPE(vreg(src2)) == TCCIR_VREG_TYPE_TEMP);
    and_not(tcc_ir_barrel_shift_at(ir, q)));

  PAIR(.link = IR_PAIR_DEF_OF_SRC1, .op = -1, .single_use = 1);
  PBIND(src1);
  PBIND(src2);

  IRSSAVregInfo *vi2 = ssa_opt_vinfo(ctx, vreg(src2));
  GUARD(
    when(vi2 != NULL);
    and(vi2->def_count == 1);
    and(vi2->use_count == 1);
    and(vi2->def_instr >= 0));

  IRQuadCompact *d1 = &ir->compact_instructions[pidx];
  IRQuadCompact *d2 = &ir->compact_instructions[vi2->def_instr];
  IROperand d2s1 = tcc_ir_op_get_src1(ir, d2);
  IROperand d2s2 = tcc_ir_op_get_src2(ir, d2);
  GUARD(
    when(pop == TCCIR_OP_ADD || pop == TCCIR_OP_SUB);
    and(d2->op == TCCIR_OP_ADD || d2->op == TCCIR_OP_SUB);
    and_not(tcc_ir_barrel_shift_at(ir, d1));
    and_not(tcc_ir_barrel_shift_at(ir, d2));
    and(psrc1.tag == IROP_TAG_VREG);
    and(d2s1.tag == IROP_TAG_VREG);
    and_not(psrc1.is_lval);
    and_not(d2s1.is_lval);
    and(irop_is_immediate(psrc2));
    and(irop_is_immediate(d2s2));
    and(vreg(psrc1) == vreg(d2s1));
    and(reassoc_consts_cancel(pop, d2->op, psrc2, d2s2));
    and(reassoc_base_unchanged(ctx, psrc1));
    and(irop_get_btype(psrc1) == irop_get_btype(dest)));

  IROperand a_op = irop_make_vreg(vreg(psrc1), irop_get_btype(dest));
  RETIRE_PAIR(a_op, 0);
  opt_dsl_drop_use(ctx, &src2, i);
  opt_dsl_add_use(ctx, &a_op, i);
  REWRITE(set_src1_ref(a_op), set_src2_ref(a_op));
}

/* Is every use of `vr` other than instruction `skip` the address of a memory
 * access (a dereferenced operand, a plain LOAD/STORE address, or the base of
 * an indexed access at a constant offset)?  Such a use folds the producer's
 * constant into its displacement once the producer is single-use. */
static int reassoc_only_address_uses(IRSSAOptCtx *ctx, int32_t vr, int skip, int *last_use)
{
  TCCIRState *ir = ctx->ir;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
  if (!vi || vi->use_count < 2 || vi->def_instr < 0 || !ctx->cfg)
    return 0;
  const int blk = ctx->cfg->instr_to_block[skip];
  if (ctx->cfg->instr_to_block[vi->def_instr] != blk)
    return 0;
  for (int u = 0; u < vi->use_count; u++) {
    if (vi->uses[u].kind != SSA_USE_INSTR)
      return 0;
    int k = vi->uses[u].idx;
    if (k == skip)
      continue;
    /* In the block: reassoc_addr_chain bounds x's new life by index. */
    if (k < vi->def_instr || ctx->cfg->instr_to_block[k] != blk)
      return 0;
    if (k > *last_use)
      *last_use = k;
    IRQuadCompact *uq = &ir->compact_instructions[k];
    if (uq->op == TCCIR_OP_LOAD_INDEXED || uq->op == TCCIR_OP_STORE_INDEXED) {
      IROperand *ops = &ir->iroperand_pool[uq->operand_base];
      int store = uq->op == TCCIR_OP_STORE_INDEXED;
      if (irop_get_vreg(ops[store ? 0 : 1]) != vr || ops[store ? 0 : 1].is_lval || ops[2].tag != IROP_TAG_IMM32 ||
          irop_get_vreg(ops[store ? 1 : 0]) == vr)
        return 0;
      continue;
    }
    /* Every slot naming vr must dereference it. */
    for (int slot = 0; slot < 3; slot++) {
      if (slot == 0 ? !irop_config[uq->op].has_dest : slot == 1 ? !irop_config[uq->op].has_src1 : !irop_config[uq->op].has_src2)
        continue;
      IROperand o = tcc_ir_op_get_slot(ir, uq, slot);
      if (irop_get_tag(o) != IROP_TAG_VREG || irop_get_vreg(o) != vr)
        continue;
      if (!o.is_lval || irop_is_local(o) || irop_is_llocal(o))
        return 0;
    }
    if (uq->op == TCCIR_OP_MLA || tcc_ir_op_is_mac(uq->op))
      return 0;
  }
  return 1;
}

/* `T1 <- x ADD #c1` read as an address (`*p++` three times in a row is
 * `T1 = p + 1`, `T2 = T1 + 1`, `p' = T2 + 1`, each read through) and also
 * extended: `T2 <- T1 ADD #c2` becomes `T2 <- x ADD #(c1+c2)`, so T1 is left
 * with its address uses only and folds into their displacement
 * (`ldrb [p, #1]` instead of `adds; ldrb [t]`).  reassoc_bin needs T1
 * single-use; here its other uses are all memory addresses.
 *
 * Folding those uses onto x extends x's life, which out of SSA must not
 * overlap a value that later replaces x through a phi (the two share a
 * register: jpeg's `*outptr++ = a; *outptr++ = b;` stored b through
 * [outptr', #1] after outptr' = outptr + 2).  So T1, its uses and this
 * instruction share a block, and no value flowing into x's phi is defined
 * between T1 and the last of them. */
OPT_GEN_SSA(reassoc_addr_chain, 0) {
  int new_op = 0;
  int32_t combined = 0;
  int last_use = i;
  MATCH();
  BIND(dest);
  BIND(src2);
  GUARD(
    when(q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB);
    and(is_imm32(src2));
    and_not(irop_is_64bit(dest));
    and_not(tcc_ir_barrel_shift_at(ir, q)));
  PAIR(.link = IR_PAIR_DEF_OF_SRC1, .op = -1);
  PBIND(dest);
  PBIND(src1);
  PBIND(src2);
  GUARD(
    when(pop == TCCIR_OP_ADD || pop == TCCIR_OP_SUB);
    and(is_imm32(psrc2));
    and(irop_get_tag(psrc1) == IROP_TAG_VREG);
    and_not(psrc1.is_lval);
    and_not(irop_is_local(psrc1));
    and_not(irop_is_llocal(psrc1));
    and_not(irop_is_64bit(pdest));
    and_not(tcc_ir_barrel_shift_at(ir, &ir->compact_instructions[pidx]));
    and_not(pdest.is_unsigned && !dest.is_unsigned);
    and(reassoc_only_address_uses(ctx, vreg(pdest), i, &last_use));
    and(reassoc_combine(q->op, pop, (int32_t)psrc2.u.imm32,
                        (int32_t)src2.u.imm32, &new_op, &combined)));
  /* x must still hold its value here: one definition (a TEMP). */
  IRSSAVregInfo *xvi = ssa_opt_vinfo(ctx, vreg(psrc1));
  if (TCCIR_DECODE_VREG_TYPE(vreg(psrc1)) != TCCIR_VREG_TYPE_TEMP || !xvi || ssa_opt_def_total(xvi) != 1)
    return 0;
  /* Once T1's address uses fold onto x, x lives until the last of them (and
   * this instruction).  A phi-defined x must not overlap a value that flows
   * back into its own phi (out of SSA they share a register): none of those
   * may be defined between T1 and there. */
  if (xvi->def_phi_block >= 0) {
    if (!ctx->ssa || !ctx->ssa->block_phis)
      return 0;
    for (IRPhiNode *phi = ctx->ssa->block_phis[xvi->def_phi_block]; phi; phi = phi->next) {
      if (phi->dest_vreg != vreg(psrc1))
        continue;
      for (int o = 0; o < phi->num_operands; o++) {
        int32_t ov = phi->operands[o].vreg;
        if (ov < 0 || TCCIR_DECODE_VREG_TYPE(ov) != TCCIR_VREG_TYPE_TEMP)
          continue; /* a constant or an entry value: defined before the loop */
        IRSSAVregInfo *ovi = ssa_opt_vinfo(ctx, ov);
        if (!ovi || (ovi->def_instr > pidx && ovi->def_instr <= last_use))
          return 0;
      }
    }
  }
  RETIRE_PAIR(psrc1, 0);
  REWRITE(set_op(new_op), set_src1_ref(psrc1), set_src2_imm(combined, dest.btype));
}

/* ADD/SUB try the symref-def collapse first (it consumes an ASSIGN producer,
 * which reassoc_bin's ADD/SUB-immediate chain cannot see), then the generic
 * constant merge. */
static int reassoc_addsub_dispatch(IRSSAOptCtx *ctx, int i)
{
  int r = opt_dsl_dispatch_reassoc_symref_def(ctx, i);
  if (r)
    return r;
  r = opt_dsl_dispatch_reassoc_bin(ctx, i);
  if (r)
    return r;
  return opt_dsl_dispatch_reassoc_addr_chain(ctx, i);
}

int ssa_opt_reassoc(IRSSAOptCtx *ctx)
{
  OPT_SSA_SWITCH_WALK(ctx, i, op,
    case TCCIR_OP_ADD: {
      int r = opt_dsl_dispatch_reassoc_add_cancel(ctx, i);
      _comb_changes += r ? r : reassoc_addsub_dispatch(ctx, i);
      break;
    }
    case TCCIR_OP_SUB:
      _comb_changes += reassoc_addsub_dispatch(ctx, i);
      break;
    case TCCIR_OP_MUL: case TCCIR_OP_AND: case TCCIR_OP_OR: case TCCIR_OP_XOR:
    case TCCIR_OP_SHL: case TCCIR_OP_SHR: case TCCIR_OP_SAR: case TCCIR_OP_ROR:
      _comb_changes += opt_dsl_dispatch_reassoc_bin(ctx, i);
      break;
  );
}
