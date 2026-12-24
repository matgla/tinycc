/*
 *  TCC IR - small constant-size mem* call inline expansion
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

/* Small mem* calls become optimizer-visible accesses; see docs/bugs/kernel-memset-clear-loop-and-call-policy.md. */

#define USING_GLOBALS

#include "ir.h"
#include "opt.h"
#include "opt_engine.h"
#include "opt_utils.h"
#include <string.h>

/* Copies and nonzero fills favor size; zero fills through 16 bytes favor executed instructions. */
#define MI_MEMCPY_MAX 4
/* A copy whose destination (or source) is a local reached through its address
 * is a different case: that local exists only to be read back, so the pieces
 * win even when they are not a strict static win - store-load forwarding and
 * dead-slot elimination then delete the slot and the runtime call.  This is
 * how the Zig C backend spells an align(1) eight-byte load/store.  Gated on a
 * single-def `T <- &slot` temp on one end, so a plain pointer-to-pointer copy
 * keeps the call above. */
#define MI_MEMCPY_LOCAL_MAX 8
#define MI_MEMCPY_LOCAL_PIECES 2
#define MI_MEMSET_MAX 8
#define MI_MEMCLR_MAX 16
#define MI_MEMCLR_PIECES 5
#define MI_MEMCPY_PIECES 1
#define MI_MEMSET_PIECES 2
#define MI_MAX_PIECES 10 /* 32 bytes -> at most 8 words + 1 half + 1 byte */

enum
{
  MI_NONE,
  MI_MEMCPY,      /* (dst, src, n) */
  MI_MEMSET,      /* (dst, val, n) */
  MI_MEMSET_AEABI,/* (dst, n, val) */
  MI_MEMCLR       /* (dst, n), fill = 0 */
};

static int mi_classify(const char *nm, int *aligned4)
{
  if (!nm)
    return MI_NONE;
  *aligned4 = 0;
  if (ir_opt_name_in(nm, "__aeabi_memcpy4\0__aeabi_memcpy8\0"))
  {
    *aligned4 = 1;
    return MI_MEMCPY;
  }
  if (ir_opt_name_in(nm, "memcpy\0__aeabi_memcpy\0"))
    return MI_MEMCPY;
  if (!strcmp(nm, "memset"))
    return MI_MEMSET;
  if (ir_opt_name_in(nm, "__aeabi_memset4\0__aeabi_memset8\0"))
  {
    *aligned4 = 1;
    return MI_MEMSET_AEABI;
  }
  if (!strcmp(nm, "__aeabi_memset"))
    return MI_MEMSET_AEABI;
  if (ir_opt_name_in(nm, "__aeabi_memclr4\0__aeabi_memclr8\0"))
  {
    *aligned4 = 1;
    return MI_MEMCLR;
  }
  if (!strcmp(nm, "__aeabi_memclr"))
    return MI_MEMCLR;
  return MI_NONE;
}

/* STACKOFF with a vreg reads that value; real slot addresses need direct accesses. */
static int mi_base_ok(IROperand *base, int *is_stack)
{
  IROperand op = *base;
  int tag = irop_get_tag(op);
  *is_stack = 0;
  if (tag == IROP_TAG_STACKOFF && op.btype == IROP_BTYPE_INT32 && irop_is_vreg_value(op))
  {
    *base = irop_make_vreg(irop_get_vreg(op), op.btype);
    base->is_unsigned = op.is_unsigned;
    base->aux = op.aux;
    return 1;
  }
  if (op.is_lval)
    return 0;
  if (tag == IROP_TAG_VREG)
    return irop_get_vreg(op) >= 0;
  if (tag == IROP_TAG_SYMREF)
    return 1;
  if (tag == IROP_TAG_STACKOFF)
  {
    if (irop_is_llocal(op))
      return 0;
    *is_stack = 1;
    return 1;
  }
  return 0;
}

/* If op is a TEMP with a single def `LEA T <- &V` (frontend-inlined &var
 * arguments), return the VAR operand in is_lval slot form: the expansion can
 * then access the var's slot directly, ssa:slot_const/promotion see through it,
 * and the LEA dies -> the var stops being address-taken and can promote
 * (20141107-1: the LEA+INDEXED form left an opaque 6-instruction stack dance
 * per inlined checkf site).  Only valid for offset-0 single-piece accesses:
 * a VAR operand cannot carry a byte offset. */
static int mi_resolve_lea_base(TCCIRState *ir, IROperand op, IROperand *out_slot)
{
  int32_t vr;
  int def_idx = -1;
  if (irop_get_tag(op) != IROP_TAG_VREG || op.is_lval)
    return 0;
  vr = irop_get_vreg(op);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    IROperand d;
    if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
      continue;
    if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED ||
        q->op == TCCIR_OP_STORE_POSTINC)
      continue; /* store dest is a use, not a def */
    d = tcc_ir_op_get_dest(ir, q);
    if (d.is_lval)
      continue;
    if (irop_get_vreg(d) == vr)
    {
      if (def_idx >= 0)
        return 0; /* multiple defs */
      def_idx = i;
    }
  }
  if (def_idx < 0)
    return 0;
  {
    IRQuadCompact *dq = &ir->compact_instructions[def_idx];
    IROperand ls;
    if (dq->op != TCCIR_OP_LEA)
      return 0;
    ls = tcc_ir_op_get_src1(ir, dq);
    if (irop_is_llocal(ls))
      return 0;
    /* LEA of a stack slot: hand back the STACKOFF address form -- the caller
     * routes it through the per-piece direct-slot path (offset adjustable). */
    if (irop_get_tag(ls) == IROP_TAG_STACKOFF)
    {
      *out_slot = ls;
      out_slot->is_lval = 0;
      return 2;
    }
    if (irop_get_tag(ls) != IROP_TAG_VREG)
      return 0;
    if (TCCIR_DECODE_VREG_TYPE(irop_get_vreg(ls)) != TCCIR_VREG_TYPE_VAR)
      return 0;
    *out_slot = ls;
    out_slot->is_lval = 1;
    return 1;
  }
}

static int mi_btype(int w)
{
  return w == 4 ? IROP_BTYPE_INT32 : w == 2 ? IROP_BTYPE_INT16 : IROP_BTYPE_INT8;
}

static int mi_btype_size(int bt)
{
  switch (bt)
  {
  case IROP_BTYPE_INT8:
    return 1;
  case IROP_BTYPE_INT16:
    return 2;
  case IROP_BTYPE_INT32:
  case IROP_BTYPE_FLOAT32:
    return 4;
  case IROP_BTYPE_INT64:
  case IROP_BTYPE_FLOAT64:
    return 8;
  default:
    return 0;
  }
}

static int mi_pieces(int n, int offs[MI_MAX_PIECES], int ws[MI_MAX_PIECES])
{
  int cnt = 0, off = 0;
  while (n > 0 && cnt < MI_MAX_PIECES)
  {
    int w = n >= 4 ? 4 : n >= 2 ? 2 : 1;
    offs[cnt] = off;
    ws[cnt] = w;
    cnt++;
    off += w;
    n -= w;
  }
  return n == 0 ? cnt : -1;
}

/* Recycle call quads where possible; insert bounded local copies or clears after argument evaluation otherwise. */
static void mi_emit_at(TCCIRState *ir, int slot, int insert, int op, IROperand dest, IROperand src1, IROperand src2)
{
  IRQuadCompact fresh, *q;
  if (insert)
  {
    memset(&fresh, 0, sizeof(fresh));
    fresh.orig_index = tcc_ir_fresh_orig_index(ir);
    q = &fresh;
  }
  else
    q = &ir->compact_instructions[slot];
  q->op = (TccIrOp)op;
  q->operand_base = (uint32_t)tcc_ir_iroperand_pool_add(ir, dest);
  tcc_ir_iroperand_pool_add(ir, src1);
  tcc_ir_iroperand_pool_add(ir, src2);
  tcc_ir_iroperand_pool_add(ir, irop_make_imm32(-1, 0, IROP_BTYPE_INT32));
  if (insert)
    tcc_ir_insert_instruction_before(ir, slot, q);
}

static int mi_result_used(TCCIRState *ir, int ci)
{
  IRQuadCompact *call = &ir->compact_instructions[ci];
  IROperand cd;
  int32_t cdv;
  if (call->op != TCCIR_OP_FUNCCALLVAL)
    return 0;
  cd = tcc_ir_op_get_dest(ir, call);
  cdv = irop_get_vreg(cd);
  if (cdv < 0)
    return 0;
  for (int j = 0; j < ir->next_instruction_index; j++)
  {
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (j == ci || q->op == TCCIR_OP_NOP)
      continue;
    for (int k = 1; k <= 3; k++)
    {
      IROperand op = (k == 1)   ? tcc_ir_op_get_src1(ir, q)
                     : (k == 2) ? tcc_ir_op_get_src2(ir, q)
                                : tcc_ir_op_get_accum(ir, q);
      if (irop_get_vreg(op) == cdv)
        return 1;
    }
    /* an is_lval dest is an address USE (store through the pointer) */
    if (irop_config[q->op].has_dest)
    {
      if (tcc_ir_op_dest_is_lval(ir, q) && tcc_ir_op_dest_vreg(ir, q) == cdv)
        return 1;
    }
  }
  return 0;
}

#ifdef TCC_TARGET_X86_64
/* x86_64: a constant-length memcpy of up to MI_X86_COPY_MAX bytes becomes
 * 8/4/2/1-byte loads, then the stores (so the order never matters), with a
 * used result turned into `dest = dst` -- what gcc's store-by-pieces does,
 * and what gcc.c-torture builtins/memcpy-chk requires under __x86_64__.
 * Unaligned accesses are fine here.  Inserted at the call, so only a call
 * whose PARAMs sit right before it (no argument evaluation in between that
 * could change a PARAM's operand) is taken; stack-slot address bases, whose
 * offsets are abstract until frame layout, keep the call. */
#define MI_X86_COPY_MAX 32
static int mi_x86_base_ok(IROperand op)
{
  if (op.is_lval) /* a pointer read from memory (`memcpy(d, gp, n)`): loaded once */
    return irop_get_tag(op) == IROP_TAG_SYMREF || (irop_get_tag(op) == IROP_TAG_VREG && irop_get_vreg(op) >= 0);
  if (irop_get_tag(op) == IROP_TAG_VREG)
    return irop_get_vreg(op) >= 0;
  return irop_get_tag(op) == IROP_TAG_SYMREF;
}

static int mi_x86_expand_memcpy(TCCIRState *ir, int ci)
{
  IROperand dst, src, len;
  if (!ir_opt_get_call_param_operand(ir, ci, 0, &dst) || !ir_opt_get_call_param_operand(ir, ci, 1, &src) ||
      !ir_opt_get_call_param_operand(ir, ci, 2, &len) || !irop_is_plain_imm(len))
    return 0;
  int64_t n = irop_get_imm64_ex(ir, len);
  if (n < 0 || n > MI_X86_COPY_MAX || !mi_x86_base_ok(dst) || (n > 0 && !mi_x86_base_ok(src)))
    return 0;
  int first = ci;
  for (int k = 0; k < 3; k++)
  {
    int pi = ir_opt_get_call_param_index(ir, ci, k);
    if (pi < 0)
      return 0;
    if (pi < first)
      first = pi;
  }
  for (int j = first; j < ci; j++)
  {
    int op = ir->compact_instructions[j].op;
    if (op != TCCIR_OP_NOP && op != TCCIR_OP_FUNCPARAMVAL)
      return 0;
  }
  int offs[2 * MI_X86_COPY_MAX], ws[2 * MI_X86_COPY_MAX], np = 0;
  for (int off = 0, left = (int)n; left > 0;)
  {
    int w = left >= 8 ? 8 : left >= 4 ? 4 : left >= 2 ? 2 : 1;
    offs[np] = off;
    ws[np++] = w;
    off += w;
    left -= w;
  }
  IRQuadCompact *call = &ir->compact_instructions[ci];
  IROperand cd = call->op == TCCIR_OP_FUNCCALLVAL ? tcc_ir_op_get_dest(ir, call) : irop_make_none();
  int used = call->op == TCCIR_OP_FUNCCALLVAL && irop_get_vreg(cd) >= 0 && mi_result_used(ir, ci);

  ir_opt_nop_call_params(ir, ci);
  int at = ci;
  IROperand *bases[2] = {&dst, &src};
  for (int b = 0; b < 2; b++)
  {
    if (!bases[b]->is_lval || (b == 1 && n == 0))
      continue;
    int pv = tcc_ir_get_vreg_temp(ir);
    tcc_ir_set_llong_type(ir, pv);
    IROperand pd = irop_make_vreg(pv, IROP_BTYPE_INT64);
    IROperand ps = *bases[b];
    ps.btype = IROP_BTYPE_INT64;
    mi_emit_at(ir, at++, 1, TCCIR_OP_LOAD, pd, ps, irop_make_none());
    *bases[b] = pd;
  }
  int tv[2 * MI_X86_COPY_MAX];
  for (int k = 0; k < np; k++)
  {
    int bt = ws[k] == 8 ? IROP_BTYPE_INT64 : mi_btype(ws[k]);
    tv[k] = tcc_ir_get_vreg_temp(ir);
    if (ws[k] == 8)
      tcc_ir_set_llong_type(ir, tv[k]);
    IROperand d = irop_make_vreg(tv[k], bt);
    d.is_unsigned = 1;
    mi_emit_at(ir, at++, 1, TCCIR_OP_LOAD_INDEXED, d, src, irop_make_imm32(-1, offs[k], IROP_BTYPE_INT32));
  }
  for (int k = 0; k < np; k++)
  {
    IROperand v = irop_make_vreg(tv[k], ws[k] == 8 ? IROP_BTYPE_INT64 : mi_btype(ws[k]));
    v.is_unsigned = 1;
    mi_emit_at(ir, at++, 1, TCCIR_OP_STORE_INDEXED, dst, v, irop_make_imm32(-1, offs[k], IROP_BTYPE_INT32));
  }
  /* `at` is the call now. */
  if (used)
    mi_emit_at(ir, at, 0, TCCIR_OP_ASSIGN, cd, dst, irop_make_none());
  else
    ir->compact_instructions[at].op = TCCIR_OP_NOP;
  return 1;
}
#endif

static int mi_try_expand(TCCIRState *ir, int ci, int kind, int aligned4)
{
  IROperand dst, p1, p2, src;
  int has1, has2;
  int64_t nn, val = 0;
  int offs[MI_MAX_PIECES], ws[MI_MAX_PIECES];
  int np;
  int dst_stk = 0, src_stk = 0;
  int dst_var = 0, src_var = 0;
  int local_copy = 0;
  IROperand dst_varop, src_varop;

  if (!ir_opt_get_call_param_operand(ir, ci, 0, &dst))
    return 0;
  has1 = ir_opt_get_call_param_operand(ir, ci, 1, &p1);
  has2 = ir_opt_get_call_param_operand(ir, ci, 2, &p2);

  memset(&src, 0, sizeof(src));
  switch (kind)
  {
  case MI_MEMCPY:
    if (!has1 || !has2 || !irop_is_plain_imm(p2))
      return 0;
    src = p1;
    nn = irop_get_imm64_ex(ir, p2);
    if (nn < 0 || nn > MI_MEMCPY_LOCAL_MAX)
      return 0;
    if (nn > MI_MEMCPY_MAX)
    {
      /* Beyond the strict ceiling, only accept a copy that ends in a local
       * reached through its address: one of the two ends must resolve to a
       * slot through a single-def `T <- &slot` temp (see mi_resolve_lea_base).
       * Such a local exists only to be read back, so the pieces win even when
       * they are not a strict static win - store-load forwarding and dead-slot
       * elimination delete the slot and the runtime call.  This is how the
       * Zig C backend spells an align(1) eight-byte load/store. */
      IROperand slot;
      if (mi_resolve_lea_base(ir, dst, &slot) != 2 && mi_resolve_lea_base(ir, p1, &slot) != 2)
        return 0;
      local_copy = 1;
    }
    if (nn > 0 && !mi_base_ok(&src, &src_stk))
      return 0;
    break;
  case MI_MEMSET:
    if (!has1 || !has2 || !irop_is_plain_imm(p1) || !irop_is_plain_imm(p2))
      return 0;
    val = irop_get_imm64_ex(ir, p1);
    nn = irop_get_imm64_ex(ir, p2);
    if (nn < 0 || nn > MI_MEMCLR_MAX)
      return 0;
    break;
  case MI_MEMSET_AEABI:
    if (!has1 || !has2 || !irop_is_plain_imm(p1) || !irop_is_plain_imm(p2))
      return 0;
    nn = irop_get_imm64_ex(ir, p1);
    val = irop_get_imm64_ex(ir, p2);
    if (nn < 0 || nn > MI_MEMCLR_MAX)
      return 0;
    break;
  case MI_MEMCLR:
    if (!has1 || !irop_is_plain_imm(p1))
      return 0;
    nn = irop_get_imm64_ex(ir, p1);
    if (nn < 0 || nn > MI_MEMCLR_MAX)
      return 0;
    break;
  default:
    return 0;
  }

  if (kind != MI_MEMCPY && (val & 0xff) != 0 && nn > MI_MEMSET_MAX)
    return 0;

  if (nn > 0 && !mi_base_ok(&dst, &dst_stk))
    return 0;
  if (mi_result_used(ir, ci))
    return 0;

  np = mi_pieces((int)nn, offs, ws);
  if (np < 0)
    return 0;
  int small_clear = kind != MI_MEMCPY && (val & 0xff) == 0;
  int piece_limit = kind == MI_MEMCPY ? (local_copy ? MI_MEMCPY_LOCAL_PIECES : MI_MEMCPY_PIECES)
                                    : (small_clear ? MI_MEMCLR_PIECES : MI_MEMSET_PIECES);
  if (np > piece_limit)
    return 0;
  /* STACKOFF offsets are abstract slot IDs remapped by frame allocation --
   * NEVER do arithmetic on them, and never rebuild them: reuse the original
   * operand verbatim (only is_lval/btype/width flags changed).  Hence every
   * direct-slot access requires a single offset-0 piece; multi-piece stack
   * cases decline (a STACKOFF INDEXED base would read the slot VALUE). */
  if ((dst_stk || src_stk) && np > 1)
    return 0;
  /* Bases that are single-def `LEA T <- &slot` temps resolve to the slot
   * (offset-0 single piece only, for the same reason). */
  if (np == 1 && !dst_stk)
  {
    int r = mi_resolve_lea_base(ir, dst, &dst_varop);
    if (r == 2)
    {
      dst = dst_varop;
      dst_stk = 1;
    }
    else if (r == 1)
    {
      /* A VAR-vreg store overwrites the whole register; decline partial pieces. */
      if ((int)nn != mi_btype_size(irop_get_btype(dst_varop)))
        return 0;
      dst_var = 1;
    }
  }
  if (np == 1 && kind == MI_MEMCPY && nn > 0 && !src_stk)
  {
    int r = mi_resolve_lea_base(ir, src, &src_varop);
    if (r == 2)
    {
      src = src_varop;
      src_stk = 1;
    }
    else if (r == 1)
    {
      /* A VAR-vreg load reads the whole register; decline partial pieces. */
      if ((int)nn != mi_btype_size(irop_get_btype(src_varop)))
        return 0;
      src_var = 1;
    }
  }

  /* Collect the call's own quad slots (params + CALL) to recycle in place.
   * Foreign instructions may sit inside the span (LEAs and other argument
   * evaluation interleave with PARAM quads); the expansion only fills slots
   * AFTER the last foreign instruction, so every def feeding the bases — and
   * any store that could alias them — still executes before the copy. */
  int slots[4];
  int n_slots = 0;
  {
    int pidx[3] = {-1, -1, -1};
    int n_params = (kind == MI_MEMCLR) ? 2 : 3;
    int lo = ci;
    int last_foreign = -1;
    int all_slots[4];
    int n_all = 0;
    for (int k = 0; k < n_params; k++)
    {
      pidx[k] = ir_opt_get_call_param_index(ir, ci, k);
      if (pidx[k] < 0)
        return 0;
      if (pidx[k] < lo)
        lo = pidx[k];
    }
    for (int j = lo; j <= ci; j++)
    {
      IRQuadCompact *jq = &ir->compact_instructions[j];
      if (jq->op == TCCIR_OP_NOP)
        continue;
      if (j == ci || j == pidx[0] || j == pidx[1] || j == pidx[2])
      {
        if (n_all >= 4)
          return 0;
        all_slots[n_all++] = j;
        continue;
      }
      last_foreign = j;
    }
    /* Usable slots sit after the last foreign instruction; params before it
     * are NOPed by ir_opt_nop_call_params at commit (no mutation here — the
     * expansion may still decline below). */
    for (int k = 0; k < n_all; k++)
      if (all_slots[k] > last_foreign)
        slots[n_slots++] = all_slots[k];
  }
  {
    int quads_needed = (kind == MI_MEMCPY) ? 2 * np : np;
    int target[2 * MI_MAX_PIECES];
    int insert = 0;
    if (quads_needed <= n_slots)
    {
      for (int k = 0; k < quads_needed; k++)
        target[k] = slots[n_slots - quads_needed + k];
    }
    else if (local_copy || small_clear)
    {
      /* Argument evaluation must precede all stores; insert when recycling cannot fit the bounded expansion. */
      insert = 1;
      for (int k = 0; k < quads_needed; k++)
        target[k] = ci + k;
    }
    else
      return 0;

    /* mem* arguments carry no alignment guarantee (aeabi 4/8 variants
     * excepted), but codegen's LDRD/STRD peepholes assume INT32 indexed
     * accesses are C-aligned.  The UNDERALIGN hint keeps them from pairing
     * word pieces into LDRD/STRD, which ALWAYS fault on unaligned addresses
     * on ARMv7-M/v8-M -- exactly why gcc emits plain ldr/ldr/str/str for
     * memcpy(char*,char*,8).  The hint rides on dest/value operands as well
     * as the bases: base-materialization passes (global_base_share et al.)
     * rebuild base operands and would drop an aux carried only there. */
    if (!aligned4)
    {
      dst.aux |= IROP_AUX_UNDERALIGN;
      src.aux |= IROP_AUX_UNDERALIGN;
    }

    /* NOP everything, then emit at the target positions built above: the
     * LAST quads_needed slots, or the call position for an inserted local-
     * slot copy. */
    ir_opt_nop_call_params(ir, ci);
    ir->compact_instructions[ci].op = TCCIR_OP_NOP;
    int pi = 0;

    if (kind == MI_MEMCPY)
    {
      /* groups of two pieces: ld,ld,st,st */
      for (int g = 0; g < np; g += 2)
      {
        int gend = (g + 1 < np) ? g + 2 : g + 1;
        int tv[2];
        for (int k = g; k < gend; k++)
        {
          IROperand d;
          tv[k - g] = tcc_ir_get_vreg_temp(ir);
          d = irop_make_vreg(tv[k - g], mi_btype(ws[k]));
          d.is_unsigned = 1;
          if (src_stk || src_var)
          {
            IROperand slot = irop_retype_scalar(src_stk ? src : src_varop, mi_btype(ws[k]));
            slot.is_lval = 1;
            slot.is_unsigned = 1;
            mi_emit_at(ir, target[pi++], insert, TCCIR_OP_LOAD, d, slot,
                       irop_make_imm32(-1, 0, IROP_BTYPE_INT32));
          }
          else
          {
            if (!aligned4)
              d.aux |= IROP_AUX_UNDERALIGN;
            mi_emit_at(ir, target[pi++], insert, TCCIR_OP_LOAD_INDEXED, d, src,
                       irop_make_imm32(-1, offs[k], IROP_BTYPE_INT32));
          }
        }
        for (int k = g; k < gend; k++)
        {
          IROperand v = irop_make_vreg(tv[k - g], mi_btype(ws[k]));
          v.is_unsigned = 1;
          if (dst_stk || dst_var)
          {
            IROperand slot = irop_retype_scalar(dst_stk ? dst : dst_varop, mi_btype(ws[k]));
            slot.is_lval = 1;
            slot.is_unsigned = 1;
            mi_emit_at(ir, target[pi++], insert, TCCIR_OP_STORE, slot, v,
                       irop_make_imm32(-1, 0, IROP_BTYPE_INT32));
          }
          else
          {
            if (!aligned4)
              v.aux |= IROP_AUX_UNDERALIGN;
            mi_emit_at(ir, target[pi++], insert, TCCIR_OP_STORE_INDEXED, dst, v,
                       irop_make_imm32(-1, offs[k], IROP_BTYPE_INT32));
          }
        }
      }
    }
    else
    {
      uint32_t b = (uint32_t)(val & 0xff);
      uint32_t word = b * 0x01010101u;
      for (int k = 0; k < np; k++)
      {
        uint32_t pv = ws[k] == 4 ? word : ws[k] == 2 ? (word & 0xffffu) : b;
        IROperand v = irop_make_imm32(-1, (int32_t)pv, mi_btype(ws[k]));
        if (dst_stk || dst_var)
        {
          IROperand slot = irop_retype_scalar(dst_stk ? dst : dst_varop, mi_btype(ws[k]));
          slot.is_lval = 1;
          slot.is_unsigned = 1;
          mi_emit_at(ir, target[pi++], insert, TCCIR_OP_STORE, slot, v,
                     irop_make_imm32(-1, 0, IROP_BTYPE_INT32));
        }
        else
        {
          if (!aligned4)
            v.aux |= IROP_AUX_UNDERALIGN;
          mi_emit_at(ir, target[pi++], insert, TCCIR_OP_STORE_INDEXED, dst, v,
                     irop_make_imm32(-1, offs[k], IROP_BTYPE_INT32));
        }
      }
    }
  }
  return 1;
}

TCC_DBG_ENV_FLAG(mi_disabled, "TCC_NO_MEM_INLINE")

int tcc_ir_opt_mem_inline(TCCIRState *ir)
{
  int changes = 0;

  if (mi_disabled() || tcc_ir_opt_pass_disabled("mem_inline"))
    return 0;
  if (tcc_state->no_builtin_funcs & NO_BUILTIN_MEMFUNCS)
    return 0;

  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    Sym *callee;
    int kind;
    if (q->op != TCCIR_OP_FUNCCALLVAL && q->op != TCCIR_OP_FUNCCALLVOID)
      continue;
    callee = tcc_ir_op_src1_sym(ir, q);
    if (!callee)
      continue;
    int aligned4 = 0;
    kind = mi_classify(ir_opt_helper_table_name(callee), &aligned4);
    if (kind == MI_NONE)
      continue;
#ifdef TCC_TARGET_X86_64
    if (kind == MI_MEMCPY && mi_x86_expand_memcpy(ir, i))
    {
      changes++;
      continue;
    }
#endif
    changes += mi_try_expand(ir, i, kind, aligned4);
  }
  return changes;
}
