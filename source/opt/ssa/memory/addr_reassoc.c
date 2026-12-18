/*
 *  TCC IR - SSA address reassociation for constant-offset index groups (ssa:addr_reassoc)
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

/* gsm's long-term predictor reads `dp[k - lambda]` for k = 0..39 in one
 * straight-line block (STEP(0) .. STEP(39)).  Each tap computed its own index
 * and read through it:
 *
 *   T_k <- #k SUB x                 rsb  ip, r3, #k
 *   L_k <- dp LOAD_INDEXED T_k, #1  ldrsh r9, [r4, ip, lsl #1]
 *
 * The taps differ only in the constant, so one base serves them all:
 *
 *   B   <- dp SUB x, LSL #1         sub.w rb, r4, r3, lsl #1    (once)
 *   L_k <- B LOAD_INDEXED #2k       ldrsh r9, [rb, #2k]
 *
 * which drops one instruction per tap and replaces a register-offset access
 * by an immediate-offset one (a cycle cheaper on the Cortex-M33).
 *
 * For every block, LOAD_INDEXED/STORE_INDEXED whose index is `x + c`, `x - c`
 * or `c - x` are grouped by (base, x, scale, sign of x); a group in which at
 * least two such index computations die gets one `B <- base +/- (x << scale)`
 * right before its first member and each member reads [B, #(c << scale)].
 * The offsets must fit the immediate (ARM: -255..4095), and base and x must
 * read the same
 * value at the new instruction as at the members: TEMPs with one definition
 * (their definitions dominate the first member, which reads them through its
 * index), PARAMs never redefined and never address-taken (a write through
 * `&P` is no instruction with P as dest).
 *
 * ILP32: `base + ((x + c) << s)` and `(base + (x << s)) + (c << s)` are the
 * same address modulo 2^32 whatever x is, and the shift rides the base's ADD
 * as a barrel-shift annotation (one `sub.w rb, rbase, rx, lsl #s`).
 *
 * LP64: an int subscript is sign-extended after the add (ZEXT, SHL #32, SAR
 * #32), and sext(x + c) == sext(x) + c needs the 32-bit add not to overflow.
 * That holds for a signed C int add (overflow is undefined), so the add and
 * both its operands must be signed; an unsigned sum (`p[u + 1]`, which may
 * wrap to p[0]) is zero-extended and never matches.  The base is
 * `base +/- (sext(x) << s)`, the sign-extension rebuilt from the first
 * member's (x86_64: movslq, shl, sub once instead of sub + movslq per tap;
 * gsm -10%).
 */

#define USING_GLOBALS

#include "ir.h"
#include "ssa_opt.h"
#include "opt_loop_utils.h"

#define AR_MAX_MEMBERS 64



typedef struct
{
  int32_t base_vr, x_vr, off, tvr;
  int scale, neg;
  IROperand base_op, x_op;
#if PTR_SIZE == 8
  IROperand zext_d, shl_d, shl_n, sar_d, sar_n;
#endif
} ArMember;

typedef struct
{
  int32_t base_vr, x_vr;
  int scale, neg;
  int n;
  int idx[AR_MAX_MEMBERS];
  int32_t off[AR_MAX_MEMBERS];
  int32_t tvr[AR_MAX_MEMBERS];
  ArMember first; /* operand templates: base, x, LP64's sign-extension */
} ArGroup;

static int ar_plain_vreg(IROperand o)
{
  return irop_get_tag(o) == IROP_TAG_VREG && irop_has_vreg(o) && !o.is_lval && !irop_is_local(o) &&
         !irop_is_llocal(o) && !irop_is_const(o);
}

/* Does vr read the same value everywhere it is visible? */
static int ar_stable(IRSSAOptCtx *ctx, const uint8_t *param_def, int nparam, int32_t vr)
{
  int t = TCCIR_DECODE_VREG_TYPE(vr), p = TCCIR_DECODE_VREG_POSITION(vr);
  if (t == TCCIR_VREG_TYPE_TEMP) {
    IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
    return vi && ssa_opt_def_total(vi) == 1;
  }
  if (t == TCCIR_VREG_TYPE_PARAM)
    /* An address-taken PARAM is also written by whatever a pointer to it
     * names — a call's store through &P is no instruction with P as dest —
     * so only a PARAM nobody took the address of is unchanging. */
    return p >= 0 && p < nparam && !param_def[p] && !tcc_ir_vreg_flag_addrtaken_get(ctx->ir, vr);
  return 0;
}

/* The single instruction defining TEMP `vr`, or NULL. */
static IRQuadCompact *ar_def(IRSSAOptCtx *ctx, int32_t vr)
{
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return NULL;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
  if (!vi || ssa_opt_def_total(vi) != 1 || vi->def_instr < 0)
    return NULL;
  return &ctx->ir->compact_instructions[vi->def_instr];
}

#if PTR_SIZE == 8
/* LP64: the index of an int subscript is sign-extended, `Z = ZEXT v;
 * S = Z SHL #32; E = S SAR #32`.  Returns v (the 32-bit value) and the
 * three instructions' operands as a template, or -1. */
static int32_t ar_sext_source(IRSSAOptCtx *ctx, int32_t evr, ArMember *m)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *e = ar_def(ctx, evr);
  if (!e || e->op != TCCIR_OP_SAR)
    return -1;
  IROperand en = tcc_ir_op_get_src2(ir, e), es = tcc_ir_op_get_src1(ir, e);
  if (en.tag != IROP_TAG_IMM32 || irop_get_imm64_ex(ir, en) != 32 || !ar_plain_vreg(es))
    return -1;
  IRQuadCompact *sh = ar_def(ctx, irop_get_vreg(es));
  if (!sh || sh->op != TCCIR_OP_SHL)
    return -1;
  IROperand sn = tcc_ir_op_get_src2(ir, sh), ss = tcc_ir_op_get_src1(ir, sh);
  if (sn.tag != IROP_TAG_IMM32 || irop_get_imm64_ex(ir, sn) != 32 || !ar_plain_vreg(ss))
    return -1;
  IRQuadCompact *z = ar_def(ctx, irop_get_vreg(ss));
  if (!z || z->op != TCCIR_OP_ZEXT)
    return -1;
  IROperand v = tcc_ir_op_get_src1(ir, z);
  if (!ar_plain_vreg(v) || irop_is_64bit(v))
    return -1;
  m->zext_d = tcc_ir_op_get_dest(ir, z);
  m->shl_d = tcc_ir_op_get_dest(ir, sh);
  m->shl_n = sn;
  m->sar_d = tcc_ir_op_get_dest(ir, e);
  m->sar_n = en;
  return irop_get_vreg(v);
}
#endif

/* Is the access at k a candidate: index = (sign * x + c), scaled? */
static int ar_member(IRSSAOptCtx *ctx, int k, ArMember *m)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[k];
  int store = q->op == TCCIR_OP_STORE_INDEXED;
  if (!store && q->op != TCCIR_OP_LOAD_INDEXED)
    return 0;
  IROperand *ops = &ir->iroperand_pool[q->operand_base];
  IROperand base = ops[store ? 0 : 1], width = ops[store ? 1 : 0], index = ops[2], sc = ops[3];
  if (!ar_plain_vreg(base) || !ar_plain_vreg(index) || sc.tag != IROP_TAG_IMM32)
    return 0;
  if (width.btype != IROP_BTYPE_INT8 && width.btype != IROP_BTYPE_INT16 && width.btype != IROP_BTYPE_INT32)
    return 0;
  if (width.is_complex || irop_is_64bit(width))
    return 0;
  int s = (int)irop_get_imm64_ex(ir, sc);
  if (s < 0 || s > 3)
    return 0;

  m->base_vr = irop_get_vreg(base);
  m->base_op = base;
  m->scale = s;
  m->tvr = irop_get_vreg(index);
  int32_t v = m->tvr;
#if PTR_SIZE == 8
  v = ar_sext_source(ctx, m->tvr, m);
  if (v < 0)
    return 0;
#endif
  IRQuadCompact *d = ar_def(ctx, v);
  if (!d || (d->op != TCCIR_OP_ADD && d->op != TCCIR_OP_SUB) || tcc_ir_barrel_shift_at(ir, d)) {
    /* `base[x]` itself: offset 0 off the group's base, nothing dies. */
    m->x_vr = v;
    m->x_op = irop_make_vreg(v, IROP_BTYPE_INT32);
    m->neg = 0;
    m->off = 0;
    m->tvr = -1;
    return 1;
  }
  IROperand a = tcc_ir_op_get_src1(ir, d), b = tcc_ir_op_get_src2(ir, d);
  if (irop_is_64bit(a) || irop_is_64bit(b))
    return 0;
#if PTR_SIZE == 8
  /* sext(x + c) == sext(x) + c only when the 32-bit add does not overflow:
   * a signed C int add (overflow is undefined), never an unsigned one. */
  if (tcc_ir_op_get_dest(ir, d).is_unsigned || a.is_unsigned || b.is_unsigned)
    return 0;
#endif
  int64_t c;
  IROperand x;
  if (ar_plain_vreg(a) && b.tag == IROP_TAG_IMM32) {
    x = a;
    c = irop_get_imm64_ex(ir, b);
    if (d->op == TCCIR_OP_SUB)
      c = -c;
    m->neg = 0;
  } else if (a.tag == IROP_TAG_IMM32 && ar_plain_vreg(b)) {
    x = b;
    c = irop_get_imm64_ex(ir, a);
    m->neg = d->op == TCCIR_OP_SUB;
  } else {
    return 0;
  }
  /* Index arithmetic is 32-bit: its constant is a 32-bit value. */
  c = (int32_t)(uint32_t)c;
  int64_t o = c * ((int64_t)1 << s);
#if PTR_SIZE == 8
  if (o < -(1 << 30) || o > (1 << 30))
    return 0;
#else
  if (o < -255 || o > 4095)
    return 0;
#endif
  m->x_vr = irop_get_vreg(x);
  m->x_op = x;
  m->off = (int32_t)o;
  return 1;
}

int ssa_opt_addr_reassoc(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  if (!cfg)
    return 0;
  int n = ir->next_instruction_index;

  /* Quick reject: no indexed access at all. */
  int any = 0;
  for (int i = 0; i < n && !any; i++)
    any = ir->compact_instructions[i].op == TCCIR_OP_LOAD_INDEXED ||
          ir->compact_instructions[i].op == TCCIR_OP_STORE_INDEXED;
  if (!any)
    return 0;

  int nparam = ir->next_parameter;
  uint8_t *param_def = tcc_mallocz(nparam > 0 ? nparam : 1);
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    /* A STORE_INDEXED's dest is the base it writes through, not a def; a
     * post-increment access does advance its pointer. */
    if (!irop_config[q->op].has_dest || q->op == TCCIR_OP_STORE_INDEXED)
      continue;
    for (int side = 0; side < 2; side++) {
      if (side && q->op != TCCIR_OP_LOAD_POSTINC)
        break;
      IROperand dd = side ? tcc_ir_op_get_src1(ir, q) : tcc_ir_op_get_dest(ir, q);
      if ((dd.is_lval && q->op != TCCIR_OP_STORE_POSTINC) || !irop_has_vreg(dd))
        continue;
      int32_t v = irop_get_vreg(dd);
      if (TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_PARAM) {
        int p = TCCIR_DECODE_VREG_POSITION(v);
        if (p >= 0 && p < nparam)
          param_def[p] = 1;
      }
    }
  }

  ArGroup *groups = NULL;
  int ngroups = 0, cap = 0;
  for (int b = 0; b < cfg->num_blocks; b++) {
    int lo = cfg->blocks[b].start_idx, hi = cfg->blocks[b].end_idx;
    int first_group = ngroups;
    for (int k = lo; k < hi && k < n; k++) {
      ArMember mb;
      if (!ar_member(ctx, k, &mb))
        continue;
      int g = first_group;
      for (; g < ngroups; g++)
        if (groups[g].base_vr == mb.base_vr && groups[g].x_vr == mb.x_vr && groups[g].scale == mb.scale &&
            groups[g].neg == mb.neg)
          break;
      if (g == ngroups) {
        if (ngroups == cap) {
          cap = cap ? cap * 2 : 8;
          groups = tcc_realloc(groups, cap * sizeof *groups);
        }
        groups[g].base_vr = mb.base_vr;
        groups[g].x_vr = mb.x_vr;
        groups[g].scale = mb.scale;
        groups[g].neg = mb.neg;
        groups[g].first = mb;
        groups[g].n = 0;
        ngroups++;
      }
      if (groups[g].n < AR_MAX_MEMBERS) {
        groups[g].idx[groups[g].n] = k;
        groups[g].off[groups[g].n] = mb.off;
        groups[g].tvr[groups[g].n] = mb.tvr;
        groups[g].n++;
      }
    }
    /* A first member that opens its block may be a jump target: the new
     * instruction would sit on the fall-through path only. */
    for (int g = first_group; g < ngroups; g++)
      if (groups[g].idx[0] == lo)
        groups[g].n = 0;
  }

  int changes = 0;
  int32_t *bvr = tcc_mallocz((ngroups > 0 ? ngroups : 1) * sizeof(int32_t));
  for (int g = 0; g < ngroups; g++) {
    ArGroup *gr = &groups[g];
    bvr[g] = -1;
    if (gr->n < 2 || !ar_stable(ctx, param_def, nparam, gr->base_vr) || !ar_stable(ctx, param_def, nparam, gr->x_vr))
      continue;
    /* Worth it when at least two index computations die: every use of the
     * index is a member (GVN shares `x + 2` between a store and a load). */
    int dead = 0;
    for (int m = 0; m < gr->n; m++) {
      int seen = 0, uses = 0;
      for (int j = 0; j < gr->n; j++) {
        if (gr->tvr[j] == gr->tvr[m]) {
          uses++;
          seen |= j < m;
        }
      }
      IRSSAVregInfo *vi = gr->tvr[m] >= 0 ? ssa_opt_vinfo(ctx, gr->tvr[m]) : NULL;
      if (!seen && vi && vi->use_count == uses)
        dead++;
    }
    if (dead < 2)
      continue;
    bvr[g] = tcc_ir_vreg_alloc_temp(ir);
    if (bvr[g] < 0)
      continue;
    /* Rewrite the members now: the insertions below move indices. */
    for (int m = 0; m < gr->n; m++) {
      IRQuadCompact *q = &ir->compact_instructions[gr->idx[m]];
      int store = q->op == TCCIR_OP_STORE_INDEXED;
      IROperand *ops = &ir->iroperand_pool[q->operand_base];
      IROperand nb = ops[store ? 0 : 1];
      irop_set_vreg(&nb, bvr[g]);
      ops[store ? 0 : 1] = nb;
      ops[2] = irop_make_imm32(0, gr->off[m], IROP_BTYPE_INT32);
      ops[3] = irop_make_imm32(0, 0, IROP_BTYPE_INT32);
    }
    changes++;
  }

  /* Insert the bases, last first so the earlier positions stay valid. */
  for (int pass = 0; pass < ngroups; pass++) {
    int best = -1;
    for (int g = 0; g < ngroups; g++)
      if (bvr[g] >= 0 && (best < 0 || groups[g].idx[0] > groups[best].idx[0]))
        best = g;
    if (best < 0)
      break;
    ArGroup *gr = &groups[best];
    int pos = gr->idx[0];
    int line = ir->compact_instructions[pos].line_num;
    IROperand base = gr->first.base_op, x = gr->first.x_op;
    IROperand bd = base;
    irop_set_vreg(&bd, bvr[best]);
    TccIrOp aop = gr->neg ? TCCIR_OP_SUB : TCCIR_OP_ADD;
#if PTR_SIZE == 8
    /* B = base +/- (sext(x) << s), the sign-extension rebuilt from the first
     * member's template (x86_64 lowers ZEXT/SHL/SAR #32 to one movslq).
     * Inserted last first: each insert lands at pos. */
    {
      ArMember *t = &gr->first;
      IROperand z = t->zext_d, sh = t->shl_d, e = t->sar_d, sc = t->sar_d;
      irop_set_vreg(&z, tcc_ir_vreg_alloc_temp(ir));
      irop_set_vreg(&sh, tcc_ir_vreg_alloc_temp(ir));
      irop_set_vreg(&e, tcc_ir_vreg_alloc_temp(ir));
      IROperand addend = e;
      int ninsert = 4;
      if (gr->scale) {
        irop_set_vreg(&sc, tcc_ir_vreg_alloc_temp(ir));
        addend = sc;
        ninsert = 5;
      }
      if (insert_instr_at(ir, pos, aop, bd, base, addend) < 0 ||
          (gr->scale && insert_instr_at(ir, pos, TCCIR_OP_SHL, sc, e, irop_make_imm32(0, gr->scale, IROP_BTYPE_INT32)) < 0) ||
          insert_instr_at(ir, pos, TCCIR_OP_SAR, e, sh, t->sar_n) < 0 ||
          insert_instr_at(ir, pos, TCCIR_OP_SHL, sh, z, t->shl_n) < 0 ||
          insert_instr_at(ir, pos, TCCIR_OP_ZEXT, z, x, irop_make_none()) < 0)
        tcc_error("addr_reassoc: instruction insertion failed");
      for (int k = 0; k < ninsert; k++) {
        tcc_ir_cfg_note_insert(cfg, pos);
        ir->compact_instructions[pos + k].line_num = line;
      }
    }
#else
    /* One instruction: the shift rides src2 as a barrel-shift annotation,
     * `sub.w rb, rbase, rx, lsl #s` (tcc_ir_barrel_shift_fusion has run
     * already, and every later pass reads the annotation). */
    if (insert_instr_at(ir, pos, aop, bd, base, x) < 0)
      tcc_error("addr_reassoc: instruction insertion failed");
    tcc_ir_cfg_note_insert(cfg, pos);
    if (gr->scale) {
      int oi = ir->compact_instructions[pos].orig_index;
      if (oi >= ir->barrel_shifts_len) {
        int nlen = oi + 1 > 2 * ir->barrel_shifts_len ? oi + 1 : 2 * ir->barrel_shifts_len;
        ir->barrel_shifts = tcc_realloc(ir->barrel_shifts, (size_t)nlen);
        memset(ir->barrel_shifts + ir->barrel_shifts_len, 0, (size_t)(nlen - ir->barrel_shifts_len));
        ir->barrel_shifts_len = nlen;
      }
      ir->barrel_shifts[oi] = (uint8_t)((1 << 5) | gr->scale); /* LSL #scale */
    }
#endif
    ir->compact_instructions[pos].line_num = line;
    bvr[best] = -1;
  }

  tcc_free(bvr);
  tcc_free(groups);
  tcc_free(param_def);
  if (changes)
    tcc_ir_ssa_opt_rebuild(ctx);
  return changes;
}
