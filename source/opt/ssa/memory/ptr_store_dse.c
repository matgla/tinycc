/*
 *  TCC IR - SSA TEMP-deref store-store DSE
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
#include "opt_utils.h"
#include "opt_alias.h"
#include "opt_range.h"


/* A store through a pointer is named by the root vreg its address derives from
 * and a constant byte offset: the pointer itself, or single-definition hops of
 * ASSIGN and ADD-constant (`p`, `p + 4`, a copy of either) down to a root that
 * holds one value for the whole function -- a single-definition TEMP or a
 * PARAM nothing redefines.  Two stores with the same root and overlapping
 * offsets write the same bytes whatever vregs name the pointers.
 *
 * The sret pointer of Zig's `return .{ .error = X, .payload = undefined }`
 * is written twice: a zero fill of the whole result, then the real fields.
 * The fill's stores go through `p`, `p + 4`, ... one TEMP each, the fields
 * through `p` with 64-bit indexed stores, so equal-vreg matching sees nothing.
 *
 * An indexed store with a runtime index is placed when the index is a
 * single-definition TEMP: the same root, index vreg and scale name the same
 * element (`p[i] = a; ... p[i] = b`, Zig's bit_set.setRangeValue once its
 * word reload is forwarded).
 *
 * TCC_DISABLE_PASS=ptr_store_dse_affine goes back to matching only 32-bit
 * stores through one and the same single-definition TEMP. */
typedef struct PSDPend { int32_t root; int64_t off; int size; int idx; int32_t idx_vr; int scale; } PSDPend;

enum { PSD_CAP = 32, PSD_HOPS = 8 };

/* The root and offset a pointer vreg holds; 0 when it is not a stable one.
 * The offset is 64 bits: a root near the middle of the address space makes the
 * summed constant offsets wrap past INT_MAX in 32 bits, and two different bytes
 * would compare as the same (docs/bugs/ptr-store-dse-offset-compare-overflows).
 * A difference of 2^32 or more between two such offsets can never satisfy the
 * coverage check anyway, so 64-bit arithmetic tells the wrapped pairs apart. */
static int psd_resolve(IRSSAOptCtx *ctx, const uint8_t *param_redef, int hops, int32_t vr, int32_t *root, int64_t *off)
{
  TCCIRState *ir = ctx->ir;
  int64_t acc = 0;
  for (int hop = 0;; hop++) {
    if (vr < 0)
      return 0;
    if (TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_PARAM) {
      const int pos = TCCIR_DECODE_VREG_POSITION(vr);
      if (!hops || pos > ir->next_parameter || param_redef[pos])
        return 0;
      *root = vr;
      *off = acc;
      return 1;
    }
    IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
    if (!vi || ssa_opt_def_total(vi) != 1)
      return 0;
    IRQuadCompact *dq = vi->def_instr >= 0 ? &ir->compact_instructions[vi->def_instr] : NULL;
    int stop = !hops || hop >= PSD_HOPS || !dq || (dq->op != TCCIR_OP_ASSIGN && dq->op != TCCIR_OP_ADD) ||
               tcc_ir_instr_access_is_volatile(ir, dq);
    IROperand s1 = IROP_NONE;
    if (!stop) {
      s1 = tcc_ir_op_get_src1(ir, dq);
      stop = irop_get_tag(s1) != IROP_TAG_VREG || s1.is_lval || irop_is_local(s1) || irop_is_llocal(s1) || irop_is_sym(s1) ||
             irop_get_vreg(s1) < 0 || tcc_ir_barrel_shift_at(ir, dq);
    }
    if (!stop && dq->op == TCCIR_OP_ADD)
      stop = !tcc_ir_op_src2_is_imm(ir, dq) || tcc_ir_op_src2_is_lval(ir, dq) || tcc_ir_op_src2_is_sym(ir, dq);
    if (stop) {
      *root = vr;
      *off = acc;
      return 1;
    }
    if (dq->op == TCCIR_OP_ADD)
      acc += (int64_t)tcc_ir_op_src2_imm(ir, dq);
    vr = irop_get_vreg(s1);
  }
}

/* The root, offset and width of the bytes store `q` writes; 0 for a store this
 * does not place.  Without `affine`: a 32-bit deref store of a single-definition
 * TEMP only. */
static int psd_store_range(IRSSAOptCtx *ctx, const uint8_t *param_redef, int affine, IRQuadCompact *q, int32_t *root,
                           int64_t *off, int *size, int32_t *idx_vr, int *scale)
{
  TCCIRState *ir = ctx->ir;
  *idx_vr = -1;
  *scale = 0;
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  if (irop_is_local(dest) || irop_is_llocal(dest) || irop_is_sym(dest))
    return 0;
  const int32_t pvr = irop_get_vreg(dest);
  if (pvr < 0 || irop_get_tag(dest) != IROP_TAG_VREG)
    return 0;
  int64_t base_off = 0;
  int btype;
  if (q->op == TCCIR_OP_STORE) {
    if (!dest.is_lval)
      return 0;
    btype = irop_get_btype(dest);
  } else {
    if (!affine || dest.is_lval)
      return 0;
    IROperand sc = tcc_ir_op_get_scale(ir, q);
    if (irop_get_tag(sc) != IROP_TAG_IMM32 || tcc_ir_op_src2_is_lval(ir, q) || tcc_ir_op_src2_is_sym(ir, q))
      return 0;
    const int shift = irop_get_imm32(sc);
    if (shift < 0 || shift > 3)
      return 0;
    if (tcc_ir_op_src2_is_imm(ir, q))
      /* The shift wraps in 32 bits as the address does; widen only after. */
      base_off = (int32_t)((uint32_t)tcc_ir_op_src2_imm(ir, q) << shift); /* a negative offset too */
    else {
      IROperand ix = tcc_ir_op_get_src2(ir, q);
      const int32_t iv = irop_get_vreg(ix);
      IRSSAVregInfo *ivi = iv >= 0 ? ssa_opt_vinfo(ctx, iv) : NULL;
      if (irop_get_tag(ix) != IROP_TAG_VREG || TCCIR_DECODE_VREG_TYPE(iv) != TCCIR_VREG_TYPE_TEMP || irop_is_local(ix) ||
          irop_is_llocal(ix) || !ivi || ssa_opt_def_total(ivi) != 1)
        return 0;
      *idx_vr = iv;
      *scale = shift;
    }
    btype = irop_get_btype(tcc_ir_op_get_src1(ir, q));
  }
  if (!affine && btype != IROP_BTYPE_INT32 && btype != IROP_BTYPE_FLOAT32)
    return 0;
  const int w = ir_opt_store_btype_size_bytes(btype);
  if (w <= 0)
    return 0;
  int64_t o;
  if (!psd_resolve(ctx, param_redef, affine, pvr, root, &o))
    return 0;
  *off = o + base_off;
  *size = w;
  return 1;
}

/* A plain PARAM/VAR operand is a read of its home slot when that object was
 * address-taken.  It can therefore alias a pending store through &object,
 * even though it is not an lval memory operand. */
static int psd_plain_addrtaken_read(IRSSAOptCtx *ctx, IROperand s)
{
  if (s.is_lval || s.tag != IROP_TAG_VREG)
    return 0;
  int32_t vr = irop_get_vreg(s);
  if (vr < 0)
    return 0;
  int type = TCCIR_DECODE_VREG_TYPE(vr);
  return (type == TCCIR_VREG_TYPE_PARAM || type == TCCIR_VREG_TYPE_VAR) &&
         tcc_ir_vreg_flag_addrtaken_get(ctx->ir, vr);
}

int tcc_ir_ssa_opt_ptr_store_dse(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  int n = ir->next_instruction_index;
  if (n <= 0)
    return 0;
  PSDPend pend[PSD_CAP];
  int np = 0;
  int changes = 0;
  const int affine = !tcc_ir_opt_pass_disabled("ptr_store_dse_affine");

  uint8_t *is_target = tcc_mallocz((size_t)(n + 7) / 8);
  /* PARAM vregs some instruction writes: not a stable root. */
  uint8_t *param_redef = tcc_mallocz((size_t)ir->next_parameter + 1);
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_IJUMP || q->op == TCCIR_OP_SWITCH_TABLE ||
        q->op == TCCIR_OP_INLINE_ASM) {
      tcc_free(param_redef);
      tcc_free(is_target);
      return 0;
    }
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) {
      int t = (int)tcc_ir_op_dest_imm(ir, q);
      if (t >= 0 && t < n)
        is_target[t / 8] |= (uint8_t)(1 << (t % 8));
    }
    /* (a STORE whose dest is the parameter itself -- not an lvalue through
     * it -- writes the parameter: x86_64's `p++` of a 64-bit pointer
     * parameter is `T <- P + 1; P <- T [STORE]`, and with P taken for stable
     * the two pointers of `*out++ = j; *out++ = j;` were one address, the
     * first store dead -- MiBench pgp's base-64 decoder) */
    if (irop_config[q->op].has_dest && q->op != TCCIR_OP_STORE_INDEXED &&
        (q->op != TCCIR_OP_STORE || !tcc_ir_op_get_dest(ir, q).is_lval)) {
      const int32_t dv = irop_get_vreg(tcc_ir_op_get_dest(ir, q));
      if (dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_PARAM) {
        const int pos = TCCIR_DECODE_VREG_POSITION(dv);
        if (pos <= ir->next_parameter)
          param_redef[pos] = 1;
      }
    }
  }

  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (is_target[i / 8] & (1 << (i % 8)))
      np = 0;
    if (q->op == TCCIR_OP_NOP)
      continue;

    /* Check every source, including a store's value: a plain read of an
     * address-taken PARAM/VAR may observe a pending store through &object. */
    IROperand read_ops[3];
    int nread_ops = 0;
    if (irop_config[q->op].has_src1)
      read_ops[nread_ops++] = tcc_ir_op_get_src1(ir, q);
    if (irop_config[q->op].has_src2)
      read_ops[nread_ops++] = tcc_ir_op_get_src2(ir, q);
    if (q->op == TCCIR_OP_MLA)
      read_ops[nread_ops++] = tcc_ir_op_get_accum(ir, q);
    for (int k = 0; k < nread_ops; k++) {
      if (read_ops[k].is_lval || psd_plain_addrtaken_read(ctx, read_ops[k])) {
        np = 0;
        break;
      }
    }

    if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED) {
      IROperand src = tcc_ir_op_get_src1(ir, q);
      /* Every volatile store happens: pico-sdk's pio_sm_clear_fifos writes the
       * same bit twice to the XOR alias (toggle FJOIN_RX on, then off), and
       * dropping the first left the TX FIFO joined away -- the RP2350's SDIO
       * commands overflowed it and the card never answered. */
      if (src.is_lval || tcc_ir_instr_access_is_volatile(ir, q)) {
        np = 0;
        continue;
      }
      int32_t root, idx_vr;
      int64_t off;
      int size, scale;
      if (psd_store_range(ctx, param_redef, affine, q, &root, &off, &size, &idx_vr, &scale)) {
        /* Earlier stores this one covers entirely are dead. */
        for (int k = 0; k < np;) {
          if (pend[k].root == root && pend[k].idx_vr == idx_vr && pend[k].scale == scale && off <= pend[k].off &&
              pend[k].off + pend[k].size <= off + size) {
            ssa_opt_nop_instr(ctx, pend[k].idx);
            changes++;
            pend[k] = pend[--np];
          } else
            k++;
        }
        if (np == PSD_CAP)
          pend[0] = pend[--np];
        pend[np].root = root;
        pend[np].off = off;
        pend[np].size = size;
        pend[np].idx = i;
        pend[np].idx_vr = idx_vr;
        pend[np].scale = scale;
        np++;
      }
      continue;
    }

    /* Deny by default: any op with a hazard of its own (a call, __builtin_apply,
     * setjmp/longjmp, a branch or return, a memory read, VLA, chain and call-sequence
     * ops, ...) may read *p.  Only flag traffic and prefetch hints are harmless. */
    if (ir_op_has(q->op, IR_HZ_FROM_OP & ~(IR_HZ_FLAGS_SET | IR_HZ_FLAGS_READ | IR_HZ_HINT))) {
      np = 0;
      continue;
    }
  }
  tcc_free(param_redef);
  tcc_free(is_target);
  return changes;
}

/* ---- silent stores through a pointer ------------------------------------
 *
 * A store of the value a load just read through the same address changes no
 * memory: `w = p[i]; p[i] = w | m` once m folds to 0, which is what Zig's
 * bit_set.setRangeValue's second half becomes expanded with value == false
 * (a reload of the masks pointer, a reload of the word and a store, three
 * instructions per TmpPageAllocator.free).  The store goes when the two name
 * the address with the same operands, nothing between them may write memory,
 * branch, or redefine those operands, and no other path enters at the store.
 * The loads it fed then die with it. */

/* The address operands of a load or store: the deref operand of a plain one,
 * base / index / scale of an indexed one, and the width of the access. */
typedef struct PSSAddr
{
  IROperand base, index;
  int32_t scale;
  int btype;
} PSSAddr;

static int pss_addr(TCCIRState *ir, IRQuadCompact *q, int is_store, PSSAddr *a, IROperand *value)
{
  memset(a, 0, sizeof(*a));
  if (q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_STORE)
  {
    a->base = is_store ? tcc_ir_op_get_dest(ir, q) : tcc_ir_op_get_src1(ir, q);
    *value = is_store ? tcc_ir_op_get_src1(ir, q) : tcc_ir_op_get_dest(ir, q);
    if (!a->base.is_lval)
      return 0;
    a->btype = irop_get_btype(a->base);
  }
  else
  {
    a->base = is_store ? tcc_ir_op_get_dest(ir, q) : tcc_ir_op_get_src1(ir, q);
    *value = is_store ? tcc_ir_op_get_src1(ir, q) : tcc_ir_op_get_dest(ir, q);
    a->index = tcc_ir_op_get_src2(ir, q);
    IROperand sc = tcc_ir_op_get_scale(ir, q);
    if (a->base.is_lval || irop_get_tag(sc) != IROP_TAG_IMM32 || a->index.is_lval || irop_is_sym(a->index) ||
        (irop_get_tag(a->index) != IROP_TAG_VREG && irop_get_tag(a->index) != IROP_TAG_IMM32))
      return 0;
    a->scale = irop_get_imm32(sc);
    a->btype = irop_get_btype(*value);
  }
  /* A pointer held in a vreg, read as a value. */
  return irop_get_tag(a->base) == IROP_TAG_VREG && irop_get_vreg(a->base) >= 0 && !irop_is_local(a->base) &&
         !irop_is_llocal(a->base) && !irop_is_sym(a->base) && !value->is_lval && !tcc_ir_barrel_shift_at(ir, q) &&
         !tcc_ir_shift64_dead_half_at(ir, q) && !tcc_ir_zero_half64_at(ir, q);
}

static int pss_same_operand(IROperand x, IROperand y)
{
  if (irop_get_tag(x) != irop_get_tag(y) || irop_get_vreg(x) != irop_get_vreg(y) || x.is_lval != y.is_lval)
    return 0;
  return irop_get_tag(x) != IROP_TAG_IMM32 || irop_get_imm32(x) == irop_get_imm32(y);
}

/* Does instruction q define vreg vr? */
static int pss_defines(TCCIRState *ir, IRQuadCompact *q, int32_t vr)
{
  if (vr < 0 || !irop_config[q->op].has_dest)
    return 0;
  IROperand d = tcc_ir_op_get_dest(ir, q);
  return !d.is_lval && irop_get_vreg(d) == vr;
}

int tcc_ir_ssa_opt_ptr_silent_store(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  const int n = ir->next_instruction_index;
  int changes = 0;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *st = &ir->compact_instructions[i];
    if ((st->op != TCCIR_OP_STORE && st->op != TCCIR_OP_STORE_INDEXED) || tcc_ir_instr_access_is_volatile(ir, st))
      continue;
    PSSAddr sa, la;
    IROperand sv, lv;
    if (!pss_addr(ir, st, 1, &sa, &sv))
      continue;
    const int32_t vr = irop_get_vreg(sv);
    if (vr < 0 || irop_get_tag(sv) != IROP_TAG_VREG || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
      continue;
    IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
    if (!vi || ssa_opt_def_total(vi) != 1 || vi->def_instr < 0 || vi->def_instr >= i)
      continue;
    const int ld = vi->def_instr;
    IRQuadCompact *lq = &ir->compact_instructions[ld];
    if (lq->op != (st->op == TCCIR_OP_STORE ? TCCIR_OP_LOAD : TCCIR_OP_LOAD_INDEXED) ||
        tcc_ir_instr_access_is_volatile(ir, lq) || !pss_addr(ir, lq, 0, &la, &lv))
      continue;
    if (!pss_same_operand(sa.base, la.base) || sa.btype != la.btype || irop_get_btype(lv) != irop_get_btype(sv) ||
        (st->op == TCCIR_OP_STORE_INDEXED && (!pss_same_operand(sa.index, la.index) || sa.scale != la.scale)))
      continue;
    /* Nothing between may write memory, leave the run, or let another path
     * arrive at the store. */
    if (!ir_range_safe(ir, ld, i,
                       IR_HZ_ALL & ~(IR_HZ_MEM_READ | IR_HZ_SRC_LVAL | IR_HZ_FLAGS_SET | IR_HZ_FLAGS_READ | IR_HZ_HINT)) ||
        st->is_jump_target)
      continue;
    const int32_t bv = irop_get_vreg(sa.base), iv = irop_get_tag(sa.index) == IROP_TAG_VREG ? irop_get_vreg(sa.index) : -1;
    int redefined = 0;
    for (int k = ld + 1; k < i && !redefined; k++)
    {
      IRQuadCompact *q = &ir->compact_instructions[k];
      redefined = q->op != TCCIR_OP_NOP && (pss_defines(ir, q, bv) || pss_defines(ir, q, iv) || pss_defines(ir, q, vr));
    }
    if (redefined)
      continue;
    ssa_opt_nop_instr(ctx, i);
    changes++;
  }
  return changes;
}
