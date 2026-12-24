/*
 *  TCC IR - SSA CMP constant-offset fold (ssa:cmp_offset_fold)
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

#include "ir.h"
#include "ssa_opt.h"
#include "opt_utils.h"
#include "opt/ssa/cmp_offset_fold.h"
#include "opt/ssa/fold.h"
#include "opt_range.h"
#include <limits.h>

/* Resolve a single-def TEMP to `base ± K` with a single-def TEMP base and int32 K. */
static int co_resolve_base(IRSSAOptCtx *ctx, int32_t vr, int32_t *base_vr, int64_t *k_out)
{
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
  if (!vi || vi->def_count != 1 || vi->def_instr < 0)
    return 0;
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *dq = &ir->compact_instructions[vi->def_instr];
  if (dq->op != TCCIR_OP_ADD && dq->op != TCCIR_OP_SUB)
    return 0;
  if (tcc_ir_barrel_shift_at(ir, dq))
    return 0;
  /* The `A-B = K` substitution assumes the offset add can't wrap (signed-overflow
   * is UB).  An unsigned add wraps by definition (pr28651: `(int)(u+4) < (int)u`,
   * u=INT_MAX), so reject an unsigned-typed offset. */
  if (tcc_ir_op_get_dest(ir, dq).is_unsigned)
    return 0;

  IROperand ds2 = tcc_ir_op_get_src2(ir, dq);
  int64_t k;
  int32_t bvr;
  if (tcc_ir_op_src1_vreg(ir, dq) >= 0 && !tcc_ir_op_src1_is_lval(ir, dq) && irop_is_immediate(ds2))
  {
    k = irop_get_imm64_ex(ir, ds2);
    bvr = tcc_ir_op_src1_vreg(ir, dq);
  }
  else if (dq->op == TCCIR_OP_ADD && irop_get_vreg(ds2) >= 0 && !ds2.is_lval &&
           tcc_ir_op_src1_is_imm(ir, dq))
  {
    k = tcc_ir_op_src1_imm(ir, dq);
    bvr = irop_get_vreg(ds2);
  }
  else
    return 0;

  if (dq->op == TCCIR_OP_SUB)
    k = -k;
  if (k > (int64_t)INT32_MAX || k < (int64_t)INT32_MIN)
    return 0;

  *base_vr = bvr;
  *k_out = k;
  return 1;
}

/* delta = value(vr1) - value(vr2) as a known int32 constant, or return 0. */
static int co_find_delta(IRSSAOptCtx *ctx, int32_t vr1, int32_t vr2, int64_t *delta)
{
  int32_t base;
  int64_t k;
  /* Direct: vr1 = vr2 + K  (vr2 is the base, and must be single-valued). */
  if (co_resolve_base(ctx, vr1, &base, &k) && base == vr2 && k != 0 && ssa_opt_vreg_is_stable(ctx, vr2))
  {
    *delta = k;
    return 1;
  }
  if (co_resolve_base(ctx, vr2, &base, &k) && base == vr1 && k != 0 && ssa_opt_vreg_is_stable(ctx, vr1))
  {
    *delta = -k;
    return 1;
  }
  /* Common base: vr1 = X+K1, vr2 = X+K2 with the same single-valued X. */
  int32_t b1, b2;
  int64_t k1, k2;
  if (co_resolve_base(ctx, vr1, &b1, &k1) && co_resolve_base(ctx, vr2, &b2, &k2) &&
      b1 == b2 && ssa_opt_vreg_is_stable(ctx, b1))
  {
    int64_t d = k1 - k2;
    if (d != 0 && d >= (int64_t)INT32_MIN && d <= (int64_t)INT32_MAX)
    {
      *delta = d;
      return 1;
    }
  }
  return 0;
}

/* Two distinct single-def TEMPs loaded identically in the same basic block
 * with no intervening write/branch/volatile (when gvn/load_cse stops short). */
static int co_same_load(IRSSAOptCtx *ctx, int32_t va, int32_t vb)
{
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  IRSSAVregInfo *via = ssa_opt_vinfo(ctx, va);
  IRSSAVregInfo *vib = ssa_opt_vinfo(ctx, vb);
  int ia, ib, lo, hi;
  IRQuadCompact *qa, *qb;
  IROperand da, db, sa1, sb1;

  if (!via || !vib || via->def_count != 1 || vib->def_count != 1 ||
      via->def_phi_block >= 0 || vib->def_phi_block >= 0 ||
      via->def_instr < 0 || vib->def_instr < 0)
    return 0;
  ia = via->def_instr;
  ib = vib->def_instr;
  if (ia == ib)
    return 1;
  if (cfg && (cfg->instr_to_block[ia] < 0 || cfg->instr_to_block[ia] != cfg->instr_to_block[ib]))
    return 0;
  qa = &ir->compact_instructions[ia];
  qb = &ir->compact_instructions[ib];
  if (qa->op != qb->op || (qa->op != TCCIR_OP_LOAD && qa->op != TCCIR_OP_LOAD_INDEXED))
    return 0;
  if (tcc_ir_instr_access_is_volatile(ir, qa) || tcc_ir_instr_access_is_volatile(ir, qb) ||
      tcc_ir_barrel_shift_at(ir, qa) || tcc_ir_barrel_shift_at(ir, qb))
    return 0;

  da = tcc_ir_op_get_dest(ir, qa);
  db = tcc_ir_op_get_dest(ir, qb);
  if (irop_get_btype(da) != irop_get_btype(db) || da.is_unsigned != db.is_unsigned)
    return 0;
  sa1 = tcc_ir_op_get_src1(ir, qa);
  sb1 = tcc_ir_op_get_src1(ir, qb);
  if (irop_get_btype(sa1) != irop_get_btype(sb1) || sa1.is_unsigned != sb1.is_unsigned)
    return 0;

  if (qa->op == TCCIR_OP_LOAD)
  {
    int32_t pa, pb;
    if (!sa1.is_lval || !sb1.is_lval || sa1.tag != IROP_TAG_VREG || sb1.tag != IROP_TAG_VREG ||
        irop_is_local(sa1) || irop_is_local(sb1) || irop_is_sym(sa1) || irop_is_sym(sb1))
      return 0;
    pa = irop_get_vreg(sa1);
    pb = irop_get_vreg(sb1);
    if (pa < 0 || pa != pb || !ssa_opt_vreg_is_stable(ctx, pa))
      return 0;
  }
  else
  {
    int32_t ba, bb;
    IROperand sa2, sb2;
    if (sa1.is_lval || sb1.is_lval)
      return 0;
    ba = irop_get_vreg(sa1);
    bb = irop_get_vreg(sb1);
    if (ba < 0 || ba != bb || !ssa_opt_vreg_is_stable(ctx, ba))
      return 0;
    sa2 = tcc_ir_op_get_src2(ir, qa);
    sb2 = tcc_ir_op_get_src2(ir, qb);
    if (!irop_is_immediate(sa2) || !irop_is_immediate(sb2) ||
        irop_get_imm64_ex(ir, sa2) != irop_get_imm64_ex(ir, sb2))
      return 0;
  }

  lo = ia < ib ? ia : ib;
  hi = ia < ib ? ib : ia;
  return ir_range_safe(ir, lo, hi, IR_HZ_ALL & ~(IR_HZ_MEM_READ | IR_HZ_SRC_LVAL));
}

/* Two non-lval 32-bit operands guaranteed to evaluate to the same value. */
static int co_operands_match(IRSSAOptCtx *ctx, IROperand a, IROperand b)
{
  int32_t va, vb;
  if (a.is_lval || b.is_lval || irop_is_64bit(a) || irop_is_64bit(b))
    return 0;
  if (irop_get_btype(a) != IROP_BTYPE_INT32 || irop_get_btype(b) != IROP_BTYPE_INT32)
    return 0;
  if (irop_is_sym(a) || irop_is_sym(b))
    return 0;
  if (irop_is_immediate(a) && irop_is_immediate(b))
    return irop_get_imm64_ex(ctx->ir, a) == irop_get_imm64_ex(ctx->ir, b);
  va = irop_get_vreg(a);
  vb = irop_get_vreg(b);
  if (va < 0 || vb < 0)
    return 0;
  if (va == vb && ssa_opt_vreg_is_stable(ctx, va))
    return 1;
  if (TCCIR_DECODE_VREG_TYPE(va) == TCCIR_VREG_TYPE_TEMP &&
      TCCIR_DECODE_VREG_TYPE(vb) == TCCIR_VREG_TYPE_TEMP)
    return co_same_load(ctx, va, vb);
  return 0;
}

static int co_vreg_defined_between(TCCIRState *ir, int def_idx, int use_idx, int32_t vr)
{
  int k;
  for (k = def_idx + 1; k <= use_idx; k++)
  {
    const IRQuadCompact *kq = &ir->compact_instructions[k];
    IROperand d;
    if (kq->op == TCCIR_OP_NOP || !irop_config[kq->op].has_dest)
      continue;
    if (kq->op == TCCIR_OP_STORE_INDEXED)
      continue;
    d = tcc_ir_op_get_dest(ir, kq);
    if (irop_get_vreg(d) == vr && irop_dest_defines_vreg(d))
      return 1;
  }
  return 0;
}

/* Re-reading lval `keep` at `use_idx` instead of `def_idx` preserves semantics
 * when both sit in the same block, `keep` is a non-volatile deref of a pointer
 * unmodified in (def_idx, use_idx], and nothing in (def_idx, use_idx) can write
 * memory or branch. */
static int co_lval_movable_down(IRSSAOptCtx *ctx, IROperand keep, int def_idx, int use_idx)
{
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  IROperand addr;
  int32_t vr;
  int ty;
  if (def_idx >= use_idx)
    return 0;
  if (cfg && (cfg->instr_to_block[def_idx] < 0 ||
              cfg->instr_to_block[def_idx] != cfg->instr_to_block[use_idx]))
    return 0;
  if (keep.tag != IROP_TAG_VREG || irop_is_local(keep) || irop_is_llocal(keep) || irop_is_sym(keep))
    return 0;
  if (tcc_ir_instr_access_is_volatile(ir, &ir->compact_instructions[def_idx]))
    return 0;
  addr = keep;
  addr.is_lval = 0;
  vr = irop_get_vreg(addr);
  if (vr < 0)
    return 0;
  ty = TCCIR_DECODE_VREG_TYPE(vr);
  if (ty != TCCIR_VREG_TYPE_TEMP && ty != TCCIR_VREG_TYPE_PARAM)
    return 0;
  if (ty == TCCIR_VREG_TYPE_TEMP && !ssa_opt_vreg_is_stable(ctx, vr))
    return 0;
  if (!ir_range_safe(ir, def_idx, use_idx, IR_HZ_ALL & ~(IR_HZ_MEM_READ | IR_HZ_SRC_LVAL)))
    return 0;
  return !co_vreg_defined_between(ir, def_idx, use_idx, vr);
}

/* Rewrite `CMP (x ^ y), y` / `CMP y, (x ^ y)` to `CMP x, #0` when every flag
 * reader after `i` tests equality only (Z flag is preserved; C/N/V differ). */
static int co_try_xor_cancel(IRSSAOptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand cmp_s1 = tcc_ir_op_get_src1(ir, q);
  IROperand cmp_s2 = tcc_ir_op_get_src2(ir, q);
  int32_t old_vr1, old_vr2, keep_vr;
  int cand;

  if (!ssa_opt_flags_test_zero_only(ir, i, 0))
    return 0;

  for (cand = 0; cand < 2; cand++)
  {
    IROperand xor_op = (cand == 0) ? cmp_s1 : cmp_s2;
    IROperand other_op = (cand == 0) ? cmp_s2 : cmp_s1;
    int32_t xor_vr;
    IRSSAVregInfo *vi;
    int def_idx;
    IRQuadCompact *xq;
    IROperand xdest, xs[2];
    int k;

    if (xor_op.is_lval || irop_is_64bit(xor_op) || irop_get_btype(xor_op) != IROP_BTYPE_INT32)
      continue;
    xor_vr = irop_get_vreg(xor_op);
    if (xor_vr < 0 || TCCIR_DECODE_VREG_TYPE(xor_vr) != TCCIR_VREG_TYPE_TEMP)
      continue;
    vi = ssa_opt_vinfo(ctx, xor_vr);
    if (!vi || vi->def_count != 1 || vi->def_phi_block >= 0 || vi->def_instr < 0)
      continue;
    def_idx = vi->def_instr;
    xq = &ir->compact_instructions[def_idx];
    if (xq->op != TCCIR_OP_XOR || tcc_ir_barrel_shift_at(ir, xq) ||
        tcc_ir_shift64_dead_half_at(ir, xq) || tcc_ir_zero_half64_at(ir, xq))
      continue;
    xdest = tcc_ir_op_get_dest(ir, xq);
    if (xdest.is_lval || irop_is_64bit(xdest) || irop_get_btype(xdest) != IROP_BTYPE_INT32)
      continue;

    xs[0] = tcc_ir_op_get_src1(ir, xq);
    xs[1] = tcc_ir_op_get_src2(ir, xq);
    for (k = 0; k < 2; k++)
    {
      IROperand keep = xs[1 - k];
      if (!co_operands_match(ctx, xs[k], other_op))
        continue;
      if (irop_is_64bit(keep) || irop_get_btype(keep) != IROP_BTYPE_INT32 ||
          irop_is_immediate(keep) || irop_is_sym(keep))
        continue;
      if (keep.is_lval)
      {
        if (!co_lval_movable_down(ctx, keep, def_idx, i))
          continue;
      }
      else
      {
        int32_t kvr = irop_get_vreg(keep);
        if (kvr < 0 || !ssa_opt_vreg_is_stable(ctx, kvr))
          continue;
      }

      old_vr1 = irop_get_vreg(cmp_s1);
      old_vr2 = irop_get_vreg(cmp_s2);
      if (old_vr1 >= 0)
      {
        IRSSAVregInfo *ovi = ssa_opt_vinfo(ctx, old_vr1);
        if (ovi)
          ssa_opt_remove_use_instr(ovi, i);
      }
      if (old_vr2 >= 0)
      {
        IRSSAVregInfo *ovi = ssa_opt_vinfo(ctx, old_vr2);
        if (ovi)
          ssa_opt_remove_use_instr(ovi, i);
      }
      tcc_ir_set_src1(ir, i, keep);
      tcc_ir_set_src2_imm32(ir, i, 0, IROP_BTYPE_INT32);
      keep_vr = irop_get_vreg(keep);
      if (keep_vr >= 0)
      {
        IRSSAVregInfo *kvi = ssa_opt_vinfo(ctx, keep_vr);
        if (kvi)
          ssa_opt_add_use_instr(kvi, i);
      }
      return 1;
    }
  }
  return 0;
}

static void co_set_reader_cond(TCCIRState *ir, int r, int tok)
{
  IRQuadCompact *q = &ir->compact_instructions[r];
  if (q->op == TCCIR_OP_SELECT)
    ir->iroperand_pool[q->operand_base + 3] = irop_make_imm32(-1, tok, IROP_BTYPE_INT32);
  else
    tcc_ir_set_src1_imm32(ir, r, tok, IROP_BTYPE_INT32);
}

/* A 32-bit constant operand: an immediate, or the TEMP holding one (cprop
 * leaves it there when the CMP's other side is no constant). */
static int co_const32(IRSSAOptCtx *ctx, IROperand op, uint32_t *out)
{
  TCCIRState *ir = ctx->ir;
  if (op.is_lval || irop_is_64bit(op) || irop_get_btype(op) != IROP_BTYPE_INT32)
    return 0;
  if (!irop_is_immediate(op))
  {
    int32_t vr = irop_get_vreg(op);
    if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
      return 0;
    IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
    if (!vi || vi->def_count != 1 || vi->def_phi_block >= 0 || vi->def_instr < 0)
      return 0;
    IRQuadCompact *dq = &ir->compact_instructions[vi->def_instr];
    if (dq->op != TCCIR_OP_ASSIGN)
      return 0;
    op = tcc_ir_op_get_src1(ir, dq);
    if (op.is_lval || irop_is_64bit(op) || !irop_is_immediate(op))
      return 0;
  }
  if (irop_is_sym(op))
    return 0;
  *out = (uint32_t)irop_get_imm64_ex(ir, op);
  return 1;
}

/* `CMP (x / d), #c` compares x itself: the quotient is below m exactly when x
 * is below m*d.  A variable divisor only for m == 1, where no product is
 * needed.  `x >> k` is the division by 1 << k. */
static int co_try_quotient(IRSSAOptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  IROperand s1 = tcc_ir_op_get_src1(ir, &ir->compact_instructions[i]);
  IROperand s2 = tcc_ir_op_get_src2(ir, &ir->compact_instructions[i]);
  uint32_t c;
  int swapped = co_const32(ctx, s1, &c);
  if (!swapped && !co_const32(ctx, s2, &c))
    return 0;
  IROperand qop = swapped ? s2 : s1, cop = swapped ? s1 : s2;
  if (qop.is_lval || irop_is_64bit(qop) || irop_get_btype(qop) != IROP_BTYPE_INT32)
    return 0;
  int32_t qvr = irop_get_vreg(qop);
  if (qvr < 0 || TCCIR_DECODE_VREG_TYPE(qvr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  IRSSAVregInfo *qvi = ssa_opt_vinfo(ctx, qvr);
  if (!qvi || qvi->def_count != 1 || qvi->def_phi_block >= 0 || qvi->def_instr < 0 || qvi->use_count != 1)
    return 0;
  IRQuadCompact *dq = &ir->compact_instructions[qvi->def_instr];
  if ((dq->op != TCCIR_OP_UDIV && dq->op != TCCIR_OP_SHR) || tcc_ir_barrel_shift_at(ir, dq) ||
      tcc_ir_shift64_dead_half_at(ir, dq) || tcc_ir_zero_half64_at(ir, dq))
    return 0;
  IROperand x = tcc_ir_op_get_src1(ir, dq), d = tcc_ir_op_get_src2(ir, dq);
  if (x.is_lval || irop_is_64bit(x) || irop_get_btype(x) != IROP_BTYPE_INT32 || irop_is_immediate(x) ||
      irop_is_sym(x))
    return 0;
  int32_t xvr = irop_get_vreg(x), dvr = -1;
  if (xvr < 0 || !ssa_opt_vreg_is_stable(ctx, xvr))
    return 0;
  if (d.is_lval || irop_is_64bit(d) || irop_get_btype(d) != IROP_BTYPE_INT32 || irop_is_sym(d))
    return 0;
  uint32_t divisor = 0;
  if (co_const32(ctx, d, &divisor))
  {
    if (dq->op == TCCIR_OP_SHR)
    {
      if (divisor < 1 || divisor > 31)
        return 0;
      divisor = 1u << divisor;
    }
    else if (divisor == 0)
      return 0;
  }
  else
  {
    dvr = irop_get_vreg(d);
    if (dq->op != TCCIR_OP_UDIV || dvr < 0 || !ssa_opt_vreg_is_stable(ctx, dvr))
      return 0;
  }

  int r = ssa_opt_flags_sole_reader(ir, i);
  if (r < 0)
    return 0;
  IRQuadCompact *rq = &ir->compact_instructions[r];
  int tok = rq->op == TCCIR_OP_SELECT ? (int)irop_get_imm64_ex(ir, ir->iroperand_pool[rq->operand_base + 3])
                                      : (int)tcc_ir_op_src1_imm(ir, rq);
  if (swapped)
    tok = tok == TOK_ULT ? TOK_UGT : tok == TOK_UGT ? TOK_ULT : tok == TOK_UGE ? TOK_ULE
          : tok == TOK_ULE ? TOK_UGE : tok;

  /* the test as `q < m` (ge == 0) or `q >= m` */
  uint64_t m;
  int ge;
  switch (tok)
  {
  case TOK_ULT: m = c, ge = 0; break;
  case TOK_UGE: m = c, ge = 1; break;
  case TOK_ULE: m = (uint64_t)c + 1, ge = 0; break;
  case TOK_UGT: m = (uint64_t)c + 1, ge = 1; break;
  case TOK_EQ: m = c ? 0 : 1, ge = 0; break;
  case TOK_NE: m = c ? 0 : 1, ge = 1; break;
  default: return 0;
  }
  if (m == 0 || m > UINT32_MAX || (dvr >= 0 && m != 1))
    return 0;
  IROperand rhs = d;
  if (dvr < 0)
  {
    uint64_t bound = m * divisor;
    if (bound > UINT32_MAX)
      return 0;
    rhs = irop_make_imm32(-1, (int32_t)(uint32_t)bound, IROP_BTYPE_INT32);
  }
  rhs.is_unsigned = 1;

  ssa_opt_remove_use_instr(qvi, i);
  int32_t cvr = irop_get_vreg(cop);
  IRSSAVregInfo *cvi = cvr >= 0 ? ssa_opt_vinfo(ctx, cvr) : NULL;
  if (cvi)
    ssa_opt_remove_use_instr(cvi, i);
  tcc_ir_set_src1(ir, i, x);
  tcc_ir_set_src2(ir, i, rhs);
  co_set_reader_cond(ir, r, ge ? TOK_UGE : TOK_ULT);
  IRSSAVregInfo *xvi = ssa_opt_vinfo(ctx, xvr);
  if (xvi)
    ssa_opt_add_use_instr(xvi, i);
  IRSSAVregInfo *dvi = dvr >= 0 ? ssa_opt_vinfo(ctx, dvr) : NULL;
  if (dvi)
    ssa_opt_add_use_instr(dvi, i);
  return 1;
}

int ssa_opt_cmp_offset_fold(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  int n = ir->next_instruction_index;
  int changes = 0;

  for (int i = 0; i + 1 < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_CMP)
      continue;
    if (tcc_ir_barrel_shift_at(ir, q) || tcc_ir_shift64_dead_half_at(ir, q) || tcc_ir_zero_half64_at(ir, q))
      continue;
    if (co_try_xor_cancel(ctx, i) || co_try_quotient(ctx, i))
    {
      changes++;
      continue;
    }
    IRQuadCompact *next = &ir->compact_instructions[i + 1];
    int is_jumpif = (next->op == TCCIR_OP_JUMPIF);
    int is_select = (next->op == TCCIR_OP_SELECT);
    int is_setif = (next->op == TCCIR_OP_SETIF);
    if (!is_jumpif && !is_select && !is_setif)
      continue;

    IROperand src2 = tcc_ir_op_get_src2(ir, q);
    if (tcc_ir_op_src1_is_lval(ir, q) || src2.is_lval)
      continue;
    int32_t vr1 = tcc_ir_op_src1_vreg(ir, q);
    int32_t vr2 = irop_get_vreg(src2);
    if (vr1 < 0 || vr2 < 0 || vr1 == vr2)
      continue;

    int64_t delta;
    if (!co_find_delta(ctx, vr1, vr2, &delta))
      continue;

    IROperand cond_op = is_select ? ir->iroperand_pool[next->operand_base + 3]
                                  : tcc_ir_op_get_src1(ir, next);
    int tok = (int)irop_get_imm64_ex(ir, cond_op);
    int is_signed_cmp = (tok == 0x9c || tok == 0x9d || tok == 0x9e || tok == 0x9f);
    int is_eq_ne = (tok == 0x94 || tok == 0x95);
    if (!is_signed_cmp && !is_eq_ne)
      continue;
    /* An order needs the offset add not to wrap; under -fwrapv `x - 1 < x` is false for INT_MIN.
     * Equality does not: x + K != x for every non-zero int32 K, wrapped or not. */
    if (is_signed_cmp && tcc_state && TCC_OPT(tcc_state, opt_wrapv))
      continue;
    int result = evaluate_compare_condition(delta, 0, tok);
    if (result < 0)
      continue;

    if (is_jumpif)
    {
      IROperand jdst = tcc_ir_op_get_dest(ir, next);
      if (result)
      {
        q->op = TCCIR_OP_NOP;
        next->op = TCCIR_OP_JUMP;
        tcc_ir_set_dest(ir, i + 1, jdst);
        if (cfg && i + 2 < cfg->num_instrs)
        {
          int ft = i + 2;
          while (ft < cfg->num_instrs && ir->compact_instructions[ft].op == TCCIR_OP_NOP)
            ft++;
          if (ft < cfg->num_instrs)
          {
            int jdst_idx = (int)jdst.u.imm32;   /* target may index past instr_to_block */
            int tgt_block = (jdst_idx >= 0 && jdst_idx < cfg->num_instrs)
                              ? cfg->instr_to_block[jdst_idx] : -1;
            int ft_block = cfg->instr_to_block[ft];
            if (ft_block != tgt_block)
              ssa_drop_phi_edge(ctx, cfg->instr_to_block[i + 1], ft_block);
          }
        }
      }
      else
      {
        int t = (int)jdst.u.imm32;
        int tblk = (cfg && t >= 0 && t < cfg->num_instrs) ? cfg->instr_to_block[t] : -1;
        q->op = TCCIR_OP_NOP;
        next->op = TCCIR_OP_NOP;
        if (cfg && tblk >= 0)
          ssa_drop_phi_edge(ctx, cfg->instr_to_block[i + 1], tblk);
      }
    }
    else if (is_select) /* dest = cond ? then : else */
    {
      IROperand chosen = tcc_ir_op_get_src1_or_2(ir, next, !result);
      q->op = TCCIR_OP_NOP;
      next->op = TCCIR_OP_ASSIGN;
      tcc_ir_set_src1(ir, i + 1, chosen);
      tcc_ir_set_src2_none(ir, i + 1);
    }
    else /* SETIF: dest = (cond) as 0/1 */
    {
      IROperand set_dest = tcc_ir_op_get_dest(ir, next);
      q->op = TCCIR_OP_NOP;
      next->op = TCCIR_OP_ASSIGN;
      tcc_ir_set_src1_imm32(ir, i + 1, result, IROP_BTYPE_INT32);
      tcc_ir_op_set_dest(ir, next, set_dest);
    }

    IRSSAVregInfo *v1 = ssa_opt_vinfo(ctx, vr1);
    if (v1)
      ssa_opt_remove_use_instr(v1, i);
    IRSSAVregInfo *v2 = ssa_opt_vinfo(ctx, vr2);
    if (v2)
      ssa_opt_remove_use_instr(v2, i);
    changes++;
  }

  if (changes > 0)
    changes += ssa_opt_prune_unreachable_phis(ctx);

  return changes;
}
