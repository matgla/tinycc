/*
 *  TCC IR - x86_64 sum idiom: a reduction loop becomes one SSE2 helper call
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

/* x86_64 only (docs/plans/x86_64_target.md, "Code quality").  The loop
 *
 *     for (; i < bound; i++) acc += base[i];
 *
 * -- i and acc int variables, base[i] a char, short or int element read at
 * base + i*size and extended to int -- becomes
 *
 *     acc += __tcc_sum_T(base, i, bound); i = bound;
 *
 * with the helpers in lib/x86_64_vsum.S (psadbw / pmaddwd / paddd).  int's
 * addition wraps, so the order of the additions does not matter.
 *
 * Runs on the flat IR right after loop rotation (regalloc_entry.c), on both
 * shapes it leaves:
 *   top-tested     H: CMP i,bound; JUMPIF exit if >=S; body; JMP H
 *   bottom-tested  H: body; CMP i,bound; JUMPIF H if <S   (entry guarded)
 * The body is walked symbolically and must hold exactly the element load
 * (its address and extension), the accumulation and the increment: no store,
 * no call, nothing else; its temps are not read outside the loop; base and
 * bound are not written in it; i and acc are plain (not address-taken,
 * not volatile) int variables.  TCC_DISABLE_PASS=ssa:sum_idiom. */

#define USING_GLOBALS
#include "ir.h"
#include "opt.h"


enum
{
  SK_NONE,
  SK_IV,      /* i, as an int */
  SK_IV64,    /* i widened by ZEXT (the low word is i) */
  SK_IVSHL32, /* i << 32 */
  SK_IVSX,    /* (long)i */
  SK_SCALED,  /* (long)i << a */
  SK_ADDR,    /* base + ((long)i << a) */
  SK_ELEM,    /* the element: size a, loaded extended (b: signed) */
  SK_ELEMSHL, /* the element << (32 - 8 * size) */
  SK_VAL      /* the element extended to int: size a, b: signed */
};

typedef struct
{
  int32_t vr;
  int kind, a, b;
} SiSym;

#define SI_MAX 48

typedef struct
{
  SiSym s[SI_MAX];
  int n;
  IROperand base; /* SK_ADDR / LOAD_INDEXED base */
  int have_base;
} SiState;

static SiSym *si_find(SiState *st, int32_t vr)
{
  for (int k = 0; k < st->n; k++)
    if (st->s[k].vr == vr)
      return &st->s[k];
  return NULL;
}

static int si_set(SiState *st, int32_t vr, int kind, int a, int b)
{
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || si_find(st, vr) || st->n == SI_MAX)
    return 0;
  st->s[st->n].vr = vr, st->s[st->n].kind = kind, st->s[st->n].a = a, st->s[st->n].b = b;
  st->n++;
  return 1;
}

static int si_kind(SiState *st, IROperand o, int *a, int *b)
{
  if (o.tag != IROP_TAG_VREG || o.is_lval)
    return SK_NONE;
  SiSym *s = si_find(st, irop_get_vreg(o));
  if (!s)
    return SK_NONE;
  *a = s->a, *b = s->b;
  return s->kind;
}

/* A variable (VAR vreg) as a value: a plain vreg, or -- before promotion --
 * its slot encoding (STACKOFF, is_lval).  Its vreg, else -1. */
static int32_t si_var_vr(IROperand o)
{
  const int32_t vr = irop_get_vreg(o);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR)
    return -1;
  if ((o.tag == IROP_TAG_VREG && !o.is_lval) || (o.tag == IROP_TAG_STACKOFF && o.is_lval))
    return vr;
  return -1;
}

/* the int variable v as a value operand */
static int si_is_var(IROperand o, int32_t v)
{
  return v >= 0 && si_var_vr(o) == v;
}

static int si_plain_int_var(TCCIRState *ir, IROperand o)
{
  const int32_t vr = si_var_vr(o);
  if (vr < 0 || o.btype != IROP_BTYPE_INT32)
    return 0;
  IRLiveInterval *iv = tcc_ir_get_live_interval(ir, vr);
  /* (is_lvalue: still in its slot before promotion -- not aliasing) */
  return iv && !iv->addrtaken && !iv->is_volatile && !iv->is_float && !iv->is_llong;
}

/* not written in [lo, hi]: an immediate, an address, or a vreg no
 * instruction there defines */
static int si_invariant(TCCIRState *ir, IROperand o, int lo, int hi)
{
  if (irop_is_none(o))
    return 0;
  const int tag = irop_get_tag(o);
  const int32_t var = si_var_vr(o);
  if (var < 0)
  {
    if (tag == IROP_TAG_STACKOFF || tag == IROP_TAG_SYMREF)
      return !o.is_lval;
    if (irop_is_immediate(o))
      return !o.is_lval;
    if (tag != IROP_TAG_VREG || o.is_lval)
      return 0;
  }
  const int32_t vr = var >= 0 ? var : irop_get_vreg(o);
  if (vr < 0)
    return 0;
  if (var >= 0)
  {
    IRLiveInterval *iv = tcc_ir_get_live_interval(ir, vr);
    if (!iv || iv->addrtaken || iv->is_volatile)
      return 0;
  }
  for (int k = lo; k <= hi; k++)
  {
    const IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
      continue;
    const IROperand d = tcc_ir_op_get_dest(ir, q);
    if (si_var_vr(d) == vr || (!d.is_lval && d.tag == IROP_TAG_VREG && irop_get_vreg(d) == vr))
      return 0;
  }
  return 1;
}

static int si_size_of(int btype)
{
  return btype == IROP_BTYPE_INT8 ? 1 : btype == IROP_BTYPE_INT16 ? 2 : btype == IROP_BTYPE_INT32 ? 4 : 0;
}

static int si_log2(int size)
{
  return size == 1 ? 0 : size == 2 ? 1 : size == 4 ? 2 : -1;
}

static int si_skip_nops(TCCIRState *ir, int k, int step)
{
  while (k >= 0 && k < ir->next_instruction_index && ir->compact_instructions[k].op == TCCIR_OP_NOP)
    k += step;
  return k;
}

/* body [lo, hi]: the element sum of base[i] into acc, i += 1.  Fills the
 * element size/signedness and the base. */
#define SI_FAIL() return 0
static int si_walk(TCCIRState *ir, int lo, int hi, int32_t iv, int32_t *acc_out, IROperand *acc_op, IROperand *iv_op,
                   int *size, int *sgn, IROperand *base)
{
  SiState st;
  memset(&st, 0, sizeof st);
  int32_t acc = -1;
  int incremented = 0, accumulated = 0;
  for (int k = lo; k <= hi; k++)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (k > lo && q->is_jump_target)
      SI_FAIL();
    const IROperand d = irop_config[q->op].has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    const IROperand s1 = tcc_ir_op_get_src1(ir, q), s2 = tcc_ir_op_get_src2(ir, q);
    const int32_t dv = si_var_vr(d) >= 0 ? si_var_vr(d) : (!d.is_lval && d.tag == IROP_TAG_VREG) ? irop_get_vreg(d) : -1;
    int a1 = 0, b1 = 0, a2 = 0, b2 = 0;
    const int k1 = si_kind(&st, s1, &a1, &b1), k2 = si_kind(&st, s2, &a2, &b2);
    switch (q->op)
    {
    case TCCIR_OP_LOAD:
    case TCCIR_OP_ASSIGN:
    case TCCIR_OP_ZEXT:
      if (dv == iv)
      {
        SI_FAIL();
      }
      if (si_is_var(s1, iv) && !incremented && q->op != TCCIR_OP_ZEXT)
      {
        if (!si_set(&st, dv, SK_IV, 0, 0))
          SI_FAIL();
        continue;
      }
      if (k1 == SK_IV && !s1.is_lval)
      {
        if (!si_set(&st, dv, d.btype == IROP_BTYPE_INT64 ? SK_IV64 : SK_IV, 0, 0))
          SI_FAIL();
        continue;
      }
      /* the element load through its address: *(base + (long)i * size) */
      if (q->op == TCCIR_OP_LOAD && s1.is_lval && s1.tag == IROP_TAG_VREG)
      {
        SiSym *as = si_find(&st, irop_get_vreg(s1));
        const int esz = si_size_of(s1.btype);
        if (!as || as->kind != SK_ADDR || !esz || as->a != si_log2(esz))
          SI_FAIL();
        if (!si_set(&st, dv, SK_ELEM, esz, !s1.is_unsigned))
          SI_FAIL();
        continue;
      }
      SI_FAIL();
    case TCCIR_OP_SHL:
      if (!irop_is_immediate(s2))
        SI_FAIL();
      if ((k1 == SK_IV64 || k1 == SK_IV) && irop_get_imm32(s2) == 32 && d.btype == IROP_BTYPE_INT64)
      {
        if (!si_set(&st, dv, SK_IVSHL32, 0, 0))
          SI_FAIL();
        continue;
      }
      if (k1 == SK_IVSX && irop_get_imm32(s2) >= 1 && irop_get_imm32(s2) <= 2)
      {
        if (!si_set(&st, dv, SK_SCALED, (int)irop_get_imm32(s2), 0))
          SI_FAIL();
        continue;
      }
      if ((k1 == SK_ELEM || k1 == SK_VAL) && a1 < 4 && irop_get_imm32(s2) == 32 - 8 * a1 &&
          d.btype == IROP_BTYPE_INT32)
      {
        if (!si_set(&st, dv, SK_ELEMSHL, a1, b1))
          SI_FAIL();
        continue;
      }
      SI_FAIL();
    case TCCIR_OP_SAR:
    case TCCIR_OP_SHR:
      if (!irop_is_immediate(s2))
        SI_FAIL();
      if (k1 == SK_IVSHL32 && q->op == TCCIR_OP_SAR && irop_get_imm32(s2) == 32)
      {
        if (!si_set(&st, dv, SK_IVSX, 0, 0))
          SI_FAIL();
        continue;
      }
      if (k1 == SK_ELEMSHL && irop_get_imm32(s2) == 32 - 8 * a1)
      {
        if (!si_set(&st, dv, SK_VAL, a1, q->op == TCCIR_OP_SAR))
          SI_FAIL();
        continue;
      }
      SI_FAIL();
    case TCCIR_OP_UBFX:
    case TCCIR_OP_SBFX:
      SI_FAIL();
    case TCCIR_OP_LOAD_INDEXED:
    {
      /* base[(long)i << scale] */
      const IROperand sc = tcc_ir_op_get_scale(ir, q);
      const int esz = si_size_of(d.btype);
      if (k2 != SK_IVSX || !irop_is_immediate(sc) || !esz || irop_get_imm32(sc) != si_log2(esz) ||
          !si_invariant(ir, s1, lo, hi) || st.have_base)
        SI_FAIL();
      st.base = s1, st.have_base = 1;
      if (!si_set(&st, dv, SK_ELEM, esz, !d.is_unsigned))
        SI_FAIL();
      continue;
    }
    case TCCIR_OP_ADD:
    {
      /* the address: base + (long)i [<< a] */
      if (d.btype == IROP_BTYPE_INT64 && dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP &&
          !tcc_ir_barrel_shift_at(ir, q))
      {
        const int idx1 = k1 == SK_IVSX || k1 == SK_SCALED, idx2 = k2 == SK_IVSX || k2 == SK_SCALED;
        if (idx1 != idx2)
        {
          const IROperand b = idx1 ? s2 : s1;
          const int sh = idx1 ? (k1 == SK_SCALED ? a1 : 0) : (k2 == SK_SCALED ? a2 : 0);
          if (!si_invariant(ir, b, lo, hi) || st.have_base)
            SI_FAIL();
          st.base = b, st.have_base = 1;
          if (!si_set(&st, dv, SK_ADDR, sh, 0))
            SI_FAIL();
          continue;
        }
      }
      /* the increment: i = i + 1 */
      if (dv == iv && irop_is_immediate(s2) && irop_get_imm32(s2) == 1 && (si_is_var(s1, iv) || k1 == SK_IV) &&
          !incremented && !tcc_ir_barrel_shift_at(ir, q))
      {
        incremented = 1;
        *iv_op = d;
        continue;
      }
      /* the accumulation: acc = acc + value */
      if (dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_VAR && dv != iv && !accumulated &&
          si_plain_int_var(ir, d))
      {
        const uint8_t bs = tcc_ir_barrel_shift_at(ir, q);
        IROperand other;
        int ko, ao, bo;
        if (si_is_var(s1, dv))
          other = s2, ko = k2, ao = a2, bo = b2;
        else if (si_is_var(s2, dv) && !bs)
          other = s1, ko = k1, ao = a1, bo = b1;
        else
          SI_FAIL();
        (void)other;
        if (bs)
        {
          /* ARM's shifted operand: (elem << 32-8n) LSR/ASR 32-8n */
          const int type = (bs >> 5) & 7, amount = bs & 31;
          if (ko != SK_ELEMSHL || (type != 2 && type != 3) || amount != 32 - 8 * ao)
            SI_FAIL();
          ko = SK_VAL, bo = type == 3;
        }
        if (ko == SK_ELEM)
          ko = SK_VAL;
        if (ko != SK_VAL || d.btype != IROP_BTYPE_INT32)
          SI_FAIL();
        accumulated = 1;
        acc = dv;
        *acc_op = d;
        *size = ao, *sgn = bo;
        continue;
      }
      SI_FAIL();
    }
    default:
      SI_FAIL();
    }
  }
  if (!incremented || !accumulated || !st.have_base)
    SI_FAIL();
  /* the body's temps are its own */
  for (int t = 0; t < st.n; t++)
    for (int k = 0; k < ir->next_instruction_index; k++)
    {
      if (k >= lo && k <= hi)
        continue;
      const IRQuadCompact *q = &ir->compact_instructions[k];
      if (q->op == TCCIR_OP_NOP)
        continue;
      for (int w = 0; w < 4; w++)
      {
        IROperand o = w == 0 ? (irop_config[q->op].has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none())
                      : w == 1 ? tcc_ir_op_get_src1(ir, q)
                      : w == 2 ? tcc_ir_op_get_src2(ir, q)
                               : (q->op == TCCIR_OP_LOAD_INDEXED || q->op == TCCIR_OP_STORE_INDEXED
                                      ? tcc_ir_op_get_scale(ir, q)
                                      : irop_make_none());
        if (!irop_is_none(o) && o.tag == IROP_TAG_VREG && irop_get_vreg(o) == st.s[t].vr)
          SI_FAIL();
      }
    }
  *acc_out = acc;
  *base = st.base;
  return 1;
}

static void si_put(TCCIRState *ir, int slot, TccIrOp op, IROperand d, IROperand s1, IROperand s2)
{
  IRQuadCompact *q = &ir->compact_instructions[slot];
  const int jt = q->is_jump_target;
#if !TCC_IR_SMALL_QUAD
  const uint32_t line = q->line_num;
#endif
  IRQuadCompact nq;
  memset(&nq, 0, sizeof nq);
  nq.op = op;
  int base = -1, b;
  if (irop_config[op].has_dest)
    base = tcc_ir_iroperand_pool_add(ir, d);
  if (irop_config[op].has_src1)
  {
    b = tcc_ir_iroperand_pool_add(ir, s1);
    if (base < 0)
      base = b;
  }
  if (irop_config[op].has_src2)
  {
    b = tcc_ir_iroperand_pool_add(ir, s2);
    if (base < 0)
      base = b;
  }
  nq.operand_base = base < 0 ? 0 : base;
  nq.is_jump_target = jt;
#if !TCC_IR_SMALL_QUAD
  nq.orig_index = tcc_ir_fresh_orig_index(ir);
  nq.line_num = line;
#endif
  *q = nq;
}

static const char *const si_helper[2][5] = {
    {"__tcc_sum_u8", "__tcc_sum_u16", NULL, "__tcc_sum_i32"},
    {"__tcc_sum_s8", "__tcc_sum_s16", NULL, "__tcc_sum_i32"},
};

int tcc_ir_opt_x86_sum_idiom(TCCIRState *ir)
{
  if (ir->func_has_label_addr || ir->func_has_asm_goto || ir->inline_asm_count > 0)
    return 0;
  int changes = 0;
  for (int j = 0; j < ir->next_instruction_index; j++)
  {
    IRQuadCompact *bq = &ir->compact_instructions[j];
    if (bq->op != TCCIR_OP_JUMP && bq->op != TCCIR_OP_JUMPIF)
      continue;
    const int h = (int)tcc_ir_op_dest_imm(ir, bq);
    if (h < 0 || h >= j)
      continue;
    int lo, hi, exit_to = -1, first_slot, last_slot;
    IRQuadCompact *cq;
    if (bq->op == TCCIR_OP_JUMPIF)
    {
      /* bottom-tested: body; CMP i,bound; JUMPIF H if <S */
      const int c = si_skip_nops(ir, j - 1, -1);
      if (c <= h || tcc_ir_op_src1_imm(ir, bq) != TOK_LT)
        continue;
      cq = &ir->compact_instructions[c];
      lo = h, hi = c - 1, first_slot = h, last_slot = j;
    }
    else
    {
      /* top-tested: H: CMP i,bound; JUMPIF exit if >=S; body; JMP H */
      const int e = si_skip_nops(ir, h + 1, 1);
      if (ir->compact_instructions[h].op != TCCIR_OP_CMP || e >= j ||
          ir->compact_instructions[e].op != TCCIR_OP_JUMPIF ||
          tcc_ir_op_src1_imm(ir, &ir->compact_instructions[e]) != TOK_GE)
        continue;
      exit_to = (int)tcc_ir_op_dest_imm(ir, &ir->compact_instructions[e]);
      if (exit_to <= j)
        continue;
      cq = &ir->compact_instructions[h];
      lo = e + 1, hi = j - 1, first_slot = e + 1, last_slot = j;
    }
    if (cq->op != TCCIR_OP_CMP)
      continue;
    const IROperand ivo = tcc_ir_op_get_src1(ir, cq), bound = tcc_ir_op_get_src2(ir, cq);
    if (!si_plain_int_var(ir, ivo) || !si_invariant(ir, bound, lo, hi) || irop_is_none(bound) ||
        (bound.tag == IROP_TAG_VREG && bound.btype != IROP_BTYPE_INT32))
      continue;
    if (exit_to < 0)
    {
      /* Bottom-tested shape requires a matching entry guard before h so a
       * do-while entered with i >= bound keeps its first trip. */
      const int gj = si_skip_nops(ir, h - 1, -1);
      const int gc = gj > 0 ? si_skip_nops(ir, gj - 1, -1) : -1;
      if (gc < 0 || ir->compact_instructions[gj].op != TCCIR_OP_JUMPIF ||
          ir->compact_instructions[gc].op != TCCIR_OP_CMP)
        continue;
      const IROperand gb = tcc_ir_op_get_src2(ir, &ir->compact_instructions[gc]);
      const int same_bound = irop_is_immediate(bound)
                                 ? (irop_is_immediate(gb) && irop_get_imm64_ex(ir, gb) == irop_get_imm64_ex(ir, bound))
                                 : (irop_get_vreg(gb) == irop_get_vreg(bound));
      if (tcc_ir_op_src1_imm(ir, &ir->compact_instructions[gj]) != TOK_GE ||
          (int)tcc_ir_op_dest_imm(ir, &ir->compact_instructions[gj]) <= j ||
          irop_get_vreg(tcc_ir_op_get_src1(ir, &ir->compact_instructions[gc])) != irop_get_vreg(ivo) ||
          !same_bound)
        continue;
      /* No jump may enter at the CMP / back-branch slots we overwrite. */
      int bad_entry = 0;
      for (int k = hi + 1; k <= last_slot && !bad_entry; k++)
        if (ir->compact_instructions[k].is_jump_target)
          bad_entry = 1;
      if (bad_entry)
        continue;
    }
    else
    {
      /* No jump may enter the first body slot, bypassing the entry guard. */
      const int body_first = si_skip_nops(ir, lo, 1);
      int bad_entry = 0;
      for (int k = lo; k <= body_first && k <= hi && !bad_entry; k++)
        if (ir->compact_instructions[k].is_jump_target)
          bad_entry = 1;
      if (bad_entry)
        continue;
    }
    const int32_t iv = irop_get_vreg(ivo);
    int32_t acc;
    IROperand acc_op, iv_op, base;
    int size = 0, sgn = 0;
    if (!si_walk(ir, lo, hi, iv, &acc, &acc_op, &iv_op, &size, &sgn, &base))
      continue;
    const int need = exit_to >= 0 ? 7 : 6;
    if (last_slot - first_slot + 1 < need)
      continue;
    const char *name = si_helper[sgn][size == 4 ? 3 : size - 1];
    if (!name)
      continue;

    /* acc += helper(base, i, bound); i = bound; [JMP exit] -- written over the
     * loop's own slots, the rest NOPs */
    const int call_id = ir->next_call_id++;
    Sym *helper = external_global_sym(tok_alloc_const(name), &func_old_type);
    const int32_t rv = tcc_ir_get_vreg_temp(ir);
    const IROperand r = irop_make_vreg(rv, IROP_BTYPE_INT32);
    IROperand ivv = ivo, accv = acc_op;
    base.is_lval = 0;
    int s = first_slot;
    si_put(ir, s++, TCCIR_OP_FUNCPARAMVAL, irop_make_none(), base,
           irop_make_imm32(-1, TCCIR_ENCODE_PARAM(call_id, 0), IROP_BTYPE_INT32));
    si_put(ir, s++, TCCIR_OP_FUNCPARAMVAL, irop_make_none(), ivv,
           irop_make_imm32(-1, TCCIR_ENCODE_PARAM(call_id, 1), IROP_BTYPE_INT32));
    si_put(ir, s++, TCCIR_OP_FUNCPARAMVAL, irop_make_none(), bound,
           irop_make_imm32(-1, TCCIR_ENCODE_PARAM(call_id, 2), IROP_BTYPE_INT32));
    si_put(ir, s++, TCCIR_OP_FUNCCALLVAL, r,
           irop_make_symref(-1, tcc_ir_pool_add_symref(ir, helper, 0, 0), 0, IROP_BTYPE_FUNC),
           irop_make_imm32(-1, TCCIR_ENCODE_CALL(call_id, 3), IROP_BTYPE_INT32));
    si_put(ir, s++, TCCIR_OP_ADD, accv, accv, r);
    si_put(ir, s++, TCCIR_OP_ASSIGN, iv_op, bound, irop_make_none());
    if (exit_to >= 0)
      si_put(ir, s++, TCCIR_OP_JUMP, irop_make_imm32(-1, exit_to, IROP_BTYPE_INT32), irop_make_none(),
             irop_make_none());
    for (; s <= last_slot; s++)
      ir->compact_instructions[s].op = TCCIR_OP_NOP;
    (void)acc;
    changes++;
  }
  return changes;
}
