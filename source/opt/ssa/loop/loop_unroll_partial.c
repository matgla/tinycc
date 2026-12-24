/*
 *  TCC IR - SSA loop: partial unrolling of counted loops with a runtime trip count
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

/* Shapes, the trip-count arithmetic and the cost model: docs/optimizations/loop_unroll_partial.md */

#define USING_GLOBALS

#include "ir.h"
#include "ssa_opt.h"
#include "opt_loop_utils.h"
#include "loop_cand.h"
#include "opt_utils.h"
#include "opt_xform.h"
#include "memory/unique_ptr.h"

#define PU_MAX_BODY 48
#define PU_MAX_BIV 4
#define PU_MAX_TEMPS 48
#define PU_MAX_SPAN 160
#define PU_MAX_STEP (1 << 16)

#ifdef TCC_TARGET_X86_64
#define PU_BODY_X4 6
#define PU_BODY_X2 16
#define PU_MAX_LIVE_IN 10
#define PU_FN_BUDGET 512
#define PU_EXACT_ONLY 0
#define PU_FREE_BIV_COPIES 0
#else
#define PU_FREE_BIV_COPIES 1 /* `T <- p + #c; *T` is one [p, #c] access */
#define PU_EXACT_ONLY 0
#define PU_BODY_X4 0
#define PU_BODY_X2 3
#define PU_MAX_LIVE_IN 4
#define PU_FN_BUDGET 128
#endif

TCC_DBG_ENV_INT(pu_factor_env, "TCC_UNROLL_FACTOR", 0)
TCC_DBG_ENV_FLAG(pu_trace, "TCC_UNROLL_TRACE")
TCC_DBG_ENV_INT(pu_body_env, "TCC_UNROLL_BODY", PU_BODY_X2)
TCC_DBG_ENV_INT(pu_live_env, "TCC_UNROLL_LIVE", PU_MAX_LIVE_IN)
TCC_DBG_ENV_INT(pu_exact_env, "TCC_UNROLL_EXACT", PU_EXACT_ONLY)

typedef struct PuBiv
{
  int32_t vr;
  int64_t step;
  int def; /* the instruction writing v */
  int copy; /* `T0 <- v` before the def (T0 = v at the iteration's start), or -1 */
  int add; /* `T1 <- v|T0 +- #imm` when the def is `v <- T1` (T1 = start + step), or -1 */
  int copy_dead, add_dead; /* skipped in the copies: read only by the chain and the exit test */
  int32_t t0, t1; /* the copy's and the add's TEMPs, or -1 */
  IROperand dest; /* the def's dest: also a value read of v */
  IROperand imm; /* the step's immediate */
} PuBiv;

typedef struct PuLoop
{
  int start, end;
  int top; /* `[pre;] CMP; JUMPIF exit; body; JUMP start` (else `body; CMP; JUMPIF start`) */
  int cmp, jif, back, exit;
  int body_lo, body_hi; /* one trip: [body_lo, body_hi] minus cmp and jif (a top-tested header's pre-test part) */
  int pre; /* a top-tested header has instructions before its test */
  PuBiv biv[PU_MAX_BIV];
  int nbiv, ctl;
  int iv_src1; /* the control IV is the CMP's src1 */
  int tst_op; /* CMP or TEST_ZERO (against 0) */
  int alias; /* the test reads 0: the IV, 1: its copy T0, 2: its add's T1 */
  int64_t e; /* `iv + e` is the value a test in front of the first trip would read */
  int legacy; /* the IV itself in a CMP, no pre-test part: the first round's shapes */
  IROperand n;
  int cond; /* continue while `iv cond n` */
  int ncopy; /* body instructions each copy repeats */
  int ncost; /* ncopy for the cost model, without the BIV copies a copy turns into an address offset (ARM) */
  int32_t temps[PU_MAX_TEMPS];
  int ntemps;
} PuLoop;

static IROperand pu_imm(int64_t v, int bt)
{
  return irop_make_imm32(-1, (int32_t)v, bt);
}

static int pu_next_real(TCCIRState *ir, int i, int end)
{
  while (i <= end && ir->compact_instructions[i].op == TCCIR_OP_NOP)
    i++;
  return i;
}

static int pu_prev_real(TCCIRState *ir, int i, int start)
{
  while (i >= start && ir->compact_instructions[i].op == TCCIR_OP_NOP)
    i--;
  return i;
}

/* Operand slots of Q: 0 dest, 1 src1, 2 src2, 3 the fourth pool slot.  Returns a presence mask. */
static int pu_slots(TCCIRState *ir, IRQuadCompact *q, IROperand o[4])
{
  int m = 0, k = q->operand_base;
  if (irop_config[q->op].has_dest)
    o[0] = ir->iroperand_pool[k++], m |= 1;
  if (irop_config[q->op].has_src1)
    o[1] = ir->iroperand_pool[k++], m |= 2;
  if (irop_config[q->op].has_src2)
    o[2] = ir->iroperand_pool[k++], m |= 4;
  if (ir_op_has(q->op, IROP_A_SLOT3))
    o[3] = ir->iroperand_pool[q->operand_base + 3], m |= 8;
  return m;
}

static int pu_body_op_ok(int op)
{
  switch (op)
  {
  case TCCIR_OP_ADD: case TCCIR_OP_SUB: case TCCIR_OP_MUL: case TCCIR_OP_MLA:
  case TCCIR_OP_UMULL: case TCCIR_OP_SMULL: case TCCIR_OP_DIV: case TCCIR_OP_UDIV:
  case TCCIR_OP_UMOD: case TCCIR_OP_IMOD: case TCCIR_OP_PDIV:
  case TCCIR_OP_AND: case TCCIR_OP_OR: case TCCIR_OP_XOR: case TCCIR_OP_SHL:
  case TCCIR_OP_SAR: case TCCIR_OP_SHR: case TCCIR_OP_ROR:
  case TCCIR_OP_CMP: case TCCIR_OP_SETIF: case TCCIR_OP_TEST_ZERO: case TCCIR_OP_SELECT:
  case TCCIR_OP_LOAD: case TCCIR_OP_STORE: case TCCIR_OP_ASSIGN: case TCCIR_OP_LEA:
  case TCCIR_OP_LOAD_INDEXED: case TCCIR_OP_STORE_INDEXED:
  case TCCIR_OP_UBFX: case TCCIR_OP_SBFX: case TCCIR_OP_BFI: case TCCIR_OP_ZEXT:
  case TCCIR_OP_FADD: case TCCIR_OP_FSUB: case TCCIR_OP_FMUL: case TCCIR_OP_FDIV:
  case TCCIR_OP_FNEG: case TCCIR_OP_FCMP: case TCCIR_OP_FMIN: case TCCIR_OP_FMAX:
  case TCCIR_OP_CVT_FTOF: case TCCIR_OP_CVT_ITOF: case TCCIR_OP_CVT_FTOI:
  case TCCIR_OP_CLZ: case TCCIR_OP_RBIT: case TCCIR_OP_REV: case TCCIR_OP_REV16:
    return 1;
  }
  return 0;
}

static int pu_int_btype_ok(int bt)
{
#if PTR_SIZE == 8
  return bt == IROP_BTYPE_INT32 || bt == IROP_BTYPE_INT64;
#else
  return bt == IROP_BTYPE_INT32;
#endif
}

static int pu_biv_find(const PuLoop *L, int32_t vr)
{
  for (int b = 0; b < L->nbiv; b++)
    if (L->biv[b].vr == vr)
      return b;
  return -1;
}

static int pu_temp_find(const PuLoop *L, int32_t vr)
{
  for (int t = 0; t < L->ntemps; t++)
    if (L->temps[t] == vr)
      return t;
  return -1;
}

/* Defining instructions of vr in [lo, hi]; *last gets the last one. */
static int pu_defs_in(TCCIRState *ir, int32_t vr, int lo, int hi, int *last)
{
  int n = 0;
  for (int i = lo; i <= hi; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (irop_get_vreg(d) == vr && irop_dest_defines_vreg(d))
      n++, *last = i;
  }
  return n;
}

static int pu_ctl_insn(const PuLoop *L, int i)
{
  return L->top && (i == L->cmp || i == L->jif);
}

/* v may be a BIV: a register-width VAR, TEMP or parameter, not volatile, its address not taken. */
static int pu_biv_var_ok(TCCIRState *ir, IROperand d)
{
  int32_t v = irop_get_vreg(d);
  if (v < 0 || !irop_dest_defines_vreg(d) || !pu_int_btype_ok(irop_get_btype(d)) ||
      tcc_ir_operand_names_volatile_var(ir, d))
    return 0;
  int t = TCCIR_DECODE_VREG_TYPE(v);
  if (t != TCCIR_VREG_TYPE_VAR && t != TCCIR_VREG_TYPE_TEMP && t != TCCIR_VREG_TYPE_PARAM)
    return 0;
  /* Read through a pointer, the copies would see the BIV's value before the one add of k*step. */
  return t == TCCIR_VREG_TYPE_TEMP || !ir_opt_vreg_address_taken_between(ir, v, 0, ir->next_instruction_index - 1);
}

/* TEMP t is `t <- v` (ASSIGN or LOAD of v's value), its one def in the loop, in the trip before index hi. */
static int pu_copy_of(TCCIRState *ir, const PuLoop *L, int32_t t, int32_t v, int bt, int hi, int *at)
{
  int last;
  if (TCCIR_DECODE_VREG_TYPE(t) != TCCIR_VREG_TYPE_TEMP || pu_defs_in(ir, t, L->start, L->end, &last) != 1 ||
      last >= hi || last < L->body_lo || pu_ctl_insn(L, last))
    return 0;
  IRQuadCompact *cq = &ir->compact_instructions[last];
  if (cq->op != TCCIR_OP_ASSIGN && cq->op != TCCIR_OP_LOAD)
    return 0;
  IROperand cs = tcc_ir_op_get_src1(ir, cq);
  if (irop_get_vreg(cs) != v || !irop_is_vreg_value(cs) || irop_get_btype(cs) != bt)
    return 0;
  *at = last;
  return 1;
}

/* `ADD/SUB d, s, #imm` with s a register value of d's type; the signed step in *step. */
static int pu_step_add(TCCIRState *ir, IRQuadCompact *q, int64_t *step)
{
  if ((q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_SUB) || tcc_ir_barrel_shift_at(ir, q))
    return 0;
  IROperand d = tcc_ir_op_get_dest(ir, q), s1 = tcc_ir_op_get_src1(ir, q), s2 = tcc_ir_op_get_src2(ir, q);
  if (!irop_is_immediate(s2) || !irop_is_vreg_value(s1) || irop_get_btype(s1) != irop_get_btype(d))
    return 0;
  int64_t imm = irop_get_imm64_ex(ir, s2);
  *step = q->op == TCCIR_OP_ADD ? imm : -imm;
  return *step != 0;
}

/* The one def of v in the loop, at i, steps it by a constant:
 *   A: `v <- v +- #imm`
 *   B: `T0 <- v; ...; v <- T0 +- #imm`
 *   C: `[T0 <- v;] T1 <- v|T0 +- #imm; ...; v <- T1`  (ASSIGN or a register STORE) */
static int pu_match_biv(TCCIRState *ir, PuLoop *L, int i, PuBiv *b)
{
  IRQuadCompact *q = &ir->compact_instructions[i];
  if (!irop_config[q->op].has_dest)
    return 0;
  IROperand d = tcc_ir_op_get_dest(ir, q);
  if (!pu_biv_var_ok(ir, d))
    return 0;
  int32_t v = irop_get_vreg(d);
  int bt = irop_get_btype(d), last;
  if (pu_defs_in(ir, v, L->start, L->end, &last) != 1)
    return 0;
  memset(b, 0, sizeof *b);
  b->vr = v;
  b->def = i;
  b->copy = b->add = -1;
  b->t0 = b->t1 = -1;
  b->dest = d;
  int at = i; /* the add */
  if (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_STORE)
  {
    IROperand s1 = tcc_ir_op_get_src1(ir, q);
    int32_t t1 = irop_get_vreg(s1);
    if (t1 < 0 || TCCIR_DECODE_VREG_TYPE(t1) != TCCIR_VREG_TYPE_TEMP || !irop_is_vreg_value(s1) ||
        irop_get_btype(s1) != bt || pu_defs_in(ir, t1, L->start, L->end, &at) != 1 || at >= i ||
        at < L->body_lo || pu_ctl_insn(L, at))
      return 0;
    b->add = at;
    b->t1 = t1;
  }
  IRQuadCompact *aq = &ir->compact_instructions[at];
  if (!pu_step_add(ir, aq, &b->step) || irop_get_btype(tcc_ir_op_get_dest(ir, aq)) != bt)
    return 0;
  b->imm = tcc_ir_op_get_src2(ir, aq);
  int32_t sv = irop_get_vreg(tcc_ir_op_get_src1(ir, aq));
  if (sv == v)
    return 1;
  if (!pu_copy_of(ir, L, sv, v, bt, at, &b->copy))
    return 0;
  b->t0 = sv;
  return 1;
}

/* Reads of TEMP t in one trip, but by the chain instructions the copies drop. */
static int pu_temp_reads(TCCIRState *ir, const PuLoop *L, int32_t t)
{
  int reads = 0;
  for (int k = L->body_lo; k <= L->body_hi; k++)
  {
    IRQuadCompact *uq = &ir->compact_instructions[k];
    if (uq->op == TCCIR_OP_NOP || pu_ctl_insn(L, k))
      continue;
    int skipped = 0;
    for (int b = 0; b < L->nbiv; b++)
      skipped |= L->biv[b].def == k || (L->biv[b].add == k && L->biv[b].add_dead);
    if (skipped)
      continue;
    IROperand o[4];
    int m = pu_slots(ir, uq, o);
    for (int s = 0; s < 4; s++)
      if ((m >> s & 1) && irop_get_vreg(o[s]) == t && !(s == 0 && irop_dest_defines_vreg(o[0])))
        reads++;
  }
  return reads;
}

/* Which chain instructions the copies drop: the def always, the add and the copy when only the chain
 * (and the exit test, which the rewrite rebuilds from the IV) reads their TEMPs. */
static void pu_chain_skips(TCCIRState *ir, PuLoop *L)
{
  for (int b = 0; b < L->nbiv; b++)
  {
    PuBiv *bv = &L->biv[b];
    bv->add_dead = bv->add >= 0 && pu_temp_reads(ir, L, bv->t1) == 0;
    bv->copy_dead = bv->copy >= 0 && pu_temp_reads(ir, L, bv->t0) == 0;
  }
}

static int pu_skipped(const PuLoop *L, int i)
{
  for (int b = 0; b < L->nbiv; b++)
    if (L->biv[b].def == i || (L->biv[b].copy == i && L->biv[b].copy_dead) ||
        (L->biv[b].add == i && L->biv[b].add_dead))
      return 1;
  return 0;
}

/* A loop-invariant bound: an immediate, or a register value not written in the loop. */
static int pu_invariant(TCCIRState *ir, const PuLoop *L, IROperand o)
{
  if (irop_is_immediate(o))
    return irop_get_tag(o) == IROP_TAG_IMM32 || irop_get_tag(o) == IROP_TAG_I64;
  int32_t vr = irop_get_vreg(o);
  int last;
  return vr >= 0 && irop_is_vreg_value(o) && !o.is_complex && !tcc_ir_operand_names_volatile_var(ir, o) &&
         !ir_opt_vreg_address_taken_between(ir, vr, L->start, L->end) &&
         !tcc_ir_vreg_flag_addrtaken_get(ir, vr) &&
         pu_defs_in(ir, vr, L->start, L->end, &last) == 0;
}

static int pu_cond_ok(int cond, int64_t step)
{
  if (cond == TOK_NE)
    return 1;
  if (step > 0)
    return cond == TOK_LT || cond == TOK_LE || cond == TOK_ULT || cond == TOK_ULE;
  return cond == TOK_GT || cond == TOK_GE || cond == TOK_UGT || cond == TOK_UGE;
}

/* Every operand naming a BIV or a body TEMP is one this pass can rewrite; collects the TEMPs. */
static int pu_scan_body(TCCIRState *ir, PuLoop *L, int *live_in)
{
  int32_t seen[PU_MAX_TEMPS];
  struct Sym *syms[PU_MAX_TEMPS];
  int nseen = 0, nsyms = 0;
  L->ntemps = 0;
  L->ncopy = 0;
  L->ncost = 0;
  for (int i = L->body_lo; i <= L->body_hi; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || pu_ctl_insn(L, i))
      continue;
    if (!pu_body_op_ok(q->op))
      return 0;
    if (ir_op_has(q->op, IROP_A_SLOT3) &&
        !(irop_config[q->op].has_dest && irop_config[q->op].has_src1 && irop_config[q->op].has_src2))
      return 0;
    if (!pu_skipped(L, i))
    {
      L->ncopy++;
      int biv_copy = 0;
      for (int b = 0; b < L->nbiv; b++)
        biv_copy |= L->biv[b].copy == i;
      L->ncost += !(PU_FREE_BIV_COPIES && biv_copy);
    }
    /* Copies keep volatile accesses in order and count, so the first round's shapes unroll them (a volatile
     * store loop is bench float_math); the count-down and pointer shapes leave such a loop as written. */
    if (!L->legacy && tcc_ir_instr_access_is_volatile(ir, q))
      return 0;
    IROperand o[4];
    int m = pu_slots(ir, q, o);
    int defines = (m & 1) && irop_dest_defines_vreg(o[0]);
    if (q->op == TCCIR_OP_STORE && defines && TCCIR_DECODE_VREG_TYPE(irop_get_vreg(o[0])) == TCCIR_VREG_TYPE_VAR &&
        ir_xform_operand_reads_memory(o[1]))
      return 0;
    for (int s = 0; s < 4; s++)
    {
      if (!(m >> s & 1))
        continue;
      if (!L->legacy && tcc_ir_operand_names_volatile_var(ir, o[s]))
        return 0;
      int32_t vr = irop_get_vreg(o[s]);
      if (vr < 0 && irop_get_tag(o[s]) == IROP_TAG_SYMREF)
      {
        /* A symbol's address is a register once hoisted. */
        IRPoolSymref *sr = irop_get_symref_ex(ir, o[s]);
        int known = !sr || !sr->sym;
        for (int k = 0; k < nsyms && !known; k++)
          known = syms[k] == sr->sym;
        if (!known && nsyms < PU_MAX_TEMPS)
          syms[nsyms++] = sr->sym;
      }
      if (vr < 0)
        continue;
      if (irop_is_llocal(o[s]))
        return 0;
      int b = pu_biv_find(L, vr);
      if (b >= 0)
      {
        if (L->biv[b].def == i)
          continue;
        if (s == 0 && defines)
          return 0;
        if (!irop_is_vreg_value(o[s]) && !(irop_get_tag(o[s]) == IROP_TAG_VREG && o[s].is_lval))
          return 0;
        continue;
      }
      if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
      {
        int known = 0;
        for (int k = 0; k < nseen && !known; k++)
          known = seen[k] == vr;
        if (!known && nseen < PU_MAX_TEMPS)
          seen[nseen++] = vr;
        continue;
      }
      int t = pu_temp_find(L, vr);
      if (s == 0 && defines)
      {
        if (t >= 0 || L->ntemps >= PU_MAX_TEMPS)
          return 0;
        int last;
        if (pu_defs_in(ir, vr, L->start, L->end, &last) != 1)
          return 0;
        L->temps[L->ntemps++] = vr;
        continue;
      }
      if (t < 0)
      {
        int last;
        if (pu_defs_in(ir, vr, L->start, L->end, &last) != 0)
          return 0; /* read before its def: carried round the back edge */
        int known = 0;
        for (int k = 0; k < nseen && !known; k++)
          known = seen[k] == vr;
        if (!known && nseen < PU_MAX_TEMPS)
          seen[nseen++] = vr;
      }
    }
  }
  *live_in = nseen + nsyms + L->nbiv;
  return L->ncopy > 0;
}

/* No body TEMP is named outside the loop.  Inside it only the exit test may read one, an IV alias the
 * rewrite reads through the IV instead (pu_match). */
static int pu_temps_local(TCCIRState *ir, const PuLoop *L)
{
  if (!L->ntemps)
    return 1;
  const int n = ir->next_instruction_index;
  for (int i = 0; i < n; i++)
  {
    if (i >= L->start && i <= L->end)
      continue;
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    IROperand o[4];
    int m = pu_slots(ir, q, o);
    for (int s = 0; s < 4; s++)
      if ((m >> s & 1) && irop_get_vreg(o[s]) >= 0 && pu_temp_find(L, irop_get_vreg(o[s])) >= 0)
        return 0;
  }
  return 1;
}

static int pu_same_operand(TCCIRState *ir, IROperand a, IROperand b)
{
  if (irop_is_immediate(a) || irop_is_immediate(b))
    return irop_is_immediate(a) && irop_is_immediate(b) && irop_get_imm64_ex(ir, a) == irop_get_imm64_ex(ir, b);
  return irop_get_vreg(a) >= 0 && irop_get_vreg(a) == irop_get_vreg(b) && irop_is_vreg_value(a) &&
         irop_is_vreg_value(b);
}

/* A bottom-tested loop entered only by falling through a guard `CMP a,b; JUMPIF !cond exit`. */
static int pu_has_guard(TCCIRState *ir, const PuLoop *L)
{
  int gj = pu_prev_real(ir, L->start - 1, 0);
  if (gj < 1 || ir->compact_instructions[gj].op != TCCIR_OP_JUMPIF)
    return 0;
  int gc = pu_prev_real(ir, gj - 1, 0);
  if (gc < 0 || ir->compact_instructions[gc].op != TCCIR_OP_CMP)
    return 0;
  const int n = ir->next_instruction_index;
  int gt = pu_next_real(ir, (int)tcc_ir_op_dest_imm(ir, &ir->compact_instructions[gj]), n - 1);
  if (gt != pu_next_real(ir, L->exit, n - 1))
    return 0;
  IRQuadCompact *lc = &ir->compact_instructions[L->cmp], *g = &ir->compact_instructions[gc];
  IROperand la = tcc_ir_op_get_src1(ir, lc), lb = tcc_ir_op_get_src2(ir, lc);
  IROperand ga = tcc_ir_op_get_src1(ir, g), gb = tcc_ir_op_get_src2(ir, g);
  int lcond = (int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[L->jif]);
  int gcond = (int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[gj]);
  if (pu_same_operand(ir, la, ga) && pu_same_operand(ir, lb, gb))
    ;
  else if (pu_same_operand(ir, la, gb) && pu_same_operand(ir, lb, ga))
    gcond = swap_cond_token(gcond);
  else
    return 0;
  if (gcond != invert_cond_token(lcond))
    return 0;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if ((q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) && i != L->back &&
        (int)tcc_ir_op_dest_imm(ir, q) == L->start)
      return 0;
  }
  for (int t = 0; t < ir->num_switch_tables; t++)
  {
    const TCCIRSwitchTable *tbl = &ir->switch_tables[t];
    for (int j = -1; j < tbl->num_entries; j++)
      if ((j < 0 ? tbl->default_target : tbl->targets[j]) == L->start)
        return 0;
  }
  return 1;
}

/* The exit test reads X, BIV b's value or one of its aliases (pu_match_biv) defined before the test. */
static int pu_ctl_operand(const PuLoop *L, IROperand x, int bt, int *alias)
{
  int32_t vr = irop_get_vreg(x);
  if (vr < 0 || !irop_is_vreg_value(x))
    return -1;
  for (int b = 0; b < L->nbiv; b++)
  {
    const PuBiv *bv = &L->biv[b];
    if (irop_get_btype(bv->dest) != bt)
      continue;
    if (vr == bv->vr)
      return *alias = 0, b;
    if (vr == bv->t0 && bv->copy < L->cmp)
      return *alias = 1, b;
    if (vr == bv->t1 && bv->add < L->cmp)
      return *alias = 2, b;
  }
  return -1;
}

static int pu_match(TCCIRState *ir, IRCFG *cfg, int header_b, LcsSpan *sp, PuLoop *L)
{
  memset(L, 0, sizeof *L);
  L->start = sp->start;
  L->end = sp->end;
  if (sp->header != sp->start || L->end - L->start > PU_MAX_SPAN)
    return 0;
  int f = pu_next_real(ir, L->start, L->end), l = pu_prev_real(ir, L->end, L->start);
  if (f >= l || ir->compact_instructions[l].no_unroll)
    return 0;
  IRQuadCompact *lq = &ir->compact_instructions[l];
  int body_b;
  if (lq->op == TCCIR_OP_JUMPIF && (int)tcc_ir_op_dest_imm(ir, lq) == L->start)
  {
    L->back = L->jif = l;
    L->cmp = pu_prev_real(ir, l - 1, L->start);
    if (L->cmp <= f ||
        (ir->compact_instructions[L->cmp].op != TCCIR_OP_CMP && ir->compact_instructions[L->cmp].op != TCCIR_OP_TEST_ZERO))
      return 0;
    L->body_lo = L->start;
    L->body_hi = L->cmp - 1;
    L->exit = l + 1;
    body_b = header_b;
    if (cfg->instr_to_block[L->cmp] != header_b)
      return 0;
  }
  else if (lq->op == TCCIR_OP_JUMP && (int)tcc_ir_op_dest_imm(ir, lq) == L->start)
  {
    /* The header block ends in the exit branch; what precedes its test runs on every trip, the last too. */
    L->top = 1;
    L->back = l;
    L->jif = pu_prev_real(ir, cfg->blocks[header_b].end_idx - 1, L->start);
    if (L->jif <= f || L->jif >= l || ir->compact_instructions[L->jif].op != TCCIR_OP_JUMPIF)
      return 0;
    L->cmp = pu_prev_real(ir, L->jif - 1, L->start);
    if (L->cmp < f ||
        (ir->compact_instructions[L->cmp].op != TCCIR_OP_CMP && ir->compact_instructions[L->cmp].op != TCCIR_OP_TEST_ZERO))
      return 0;
    L->pre = L->cmp > f;
    L->exit = (int)tcc_ir_op_dest_imm(ir, &ir->compact_instructions[L->jif]);
    if (L->exit >= L->start && L->exit <= L->end)
      return 0;
    L->body_lo = L->start;
    L->body_hi = l - 1;
    body_b = -1;
  }
  else
    return 0;
  for (int i = L->body_lo; i <= L->body_hi; i++)
  {
    if (ir->compact_instructions[i].op == TCCIR_OP_NOP || pu_ctl_insn(L, i))
      continue;
    int b = cfg->instr_to_block[i];
    if (L->top && i < L->cmp)
    {
      if (b != header_b)
        return 0;
      continue;
    }
    if (body_b < 0)
      body_b = b;
    if (b != body_b || (L->top && b == header_b))
      return 0;
  }
  if (body_b < 0)
    return 0;

  IRQuadCompact *cq = &ir->compact_instructions[L->cmp];
  if (tcc_ir_barrel_shift_at(ir, cq))
    return 0;
  L->tst_op = cq->op;
  IROperand ca = tcc_ir_op_get_src1(ir, cq);
  int bt = irop_get_btype(ca);
  IROperand cb = cq->op == TCCIR_OP_TEST_ZERO ? pu_imm(0, bt) : tcc_ir_op_get_src2(ir, cq);
  if (!pu_int_btype_ok(bt) || (!irop_is_immediate(cb) && irop_get_btype(cb) != bt))
    return 0;
  if (irop_is_immediate(cb))
  {
    int64_t cv = irop_get_imm64_ex(ir, cb);
    if (cv != (int32_t)cv)
      return 0;
  }
  for (int i = L->body_lo; i <= L->body_hi && L->nbiv < PU_MAX_BIV; i++)
  {
    if (ir->compact_instructions[i].op == TCCIR_OP_NOP || pu_ctl_insn(L, i))
      continue;
    PuBiv b;
    if (pu_match_biv(ir, L, i, &b) && pu_biv_find(L, b.vr) < 0)
      L->biv[L->nbiv++] = b;
  }
  pu_chain_skips(ir, L);
  if ((L->ctl = pu_ctl_operand(L, ca, bt, &L->alias)) >= 0)
    L->iv_src1 = 1, L->n = cb;
  else if (cq->op == TCCIR_OP_CMP && (L->ctl = pu_ctl_operand(L, cb, bt, &L->alias)) >= 0)
    L->iv_src1 = 0, L->n = ca;
  if (L->ctl < 0 || !pu_invariant(ir, L, L->n))
    return 0;
  int jc = (int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[L->jif]);
  if (cq->op == TCCIR_OP_TEST_ZERO && jc != TOK_EQ && jc != TOK_NE)
    return 0;
  int c = L->top ? invert_cond_token(jc) : jc;
  L->cond = L->iv_src1 ? c : swap_cond_token(c);
  const PuBiv *cv = &L->biv[L->ctl];
  int64_t s = cv->step;
  int64_t as = s < 0 ? -s : s;
  if (!pu_cond_ok(L->cond, s) || as > PU_MAX_STEP || is_power_of_2(as) < 0)
    return 0;
  /* The tested value is the trip's starting IV plus tdelta; e moves it in front of the first trip. */
  int64_t tdelta = L->alias == 1 ? 0 : L->alias == 2 ? s : L->cmp > cv->def ? s : 0;
  L->e = L->top ? tdelta : tdelta - s;
  L->legacy = L->alias == 0 && cq->op == TCCIR_OP_CMP && !L->pre;
  /* A bottom test of the value before the step: `iv - s` may wrap, which only `!=` tolerates. */
  if (L->e && !L->top && L->cond != TOK_NE)
    return 0;
  return 1;
}

/* The control IV's value on entry when an ASSIGN of an immediate reaches the loop on every path. */
static int pu_init_const(TCCIRState *ir, const PuLoop *L, int64_t *val)
{
  const PuBiv *cv = &L->biv[L->ctl];
  int init = -1;
  for (int j = L->start - 1, seen = 0; j >= 0 && seen < 12; j--)
  {
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (q->op == TCCIR_OP_NOP)
      continue;
    seen++;
    if (q->op == TCCIR_OP_JUMP)
      return 0;
    if (irop_config[q->op].has_dest && tcc_ir_op_dest_vreg(ir, q) == cv->vr)
    {
      if (q->op != TCCIR_OP_ASSIGN || !tcc_ir_op_src1_is_imm(ir, q) ||
          !irop_dest_defines_vreg(tcc_ir_op_get_dest(ir, q)))
        return 0;
      init = j;
      break;
    }
    if (q->is_jump_target)
      return 0;
  }
  if (init < 0)
    return 0;
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if ((q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF) || i == L->back)
      continue;
    int t = (int)tcc_ir_op_dest_imm(ir, q);
    if (t > init && t <= L->start)
      return 0;
  }
  for (int t = 0; t < ir->num_switch_tables; t++)
  {
    const TCCIRSwitchTable *tbl = &ir->switch_tables[t];
    for (int j = -1; j < tbl->num_entries; j++)
    {
      int tg = j < 0 ? tbl->default_target : tbl->targets[j];
      if (tg > init && tg <= L->start)
        return 0;
    }
  }
  *val = tcc_ir_op_src1_imm(ir, &ir->compact_instructions[init]);
  return 1;
}

/* Exact trip count of a loop whose IV starts at a constant and runs to an immediate bound; -1 if unknown. */
static int64_t pu_const_trips(TCCIRState *ir, const PuLoop *L)
{
  const PuBiv *cv = &L->biv[L->ctl];
  int64_t i0;
  if (irop_get_btype(cv->dest) != IROP_BTYPE_INT32 || !irop_is_immediate(L->n) || !pu_init_const(ir, L, &i0))
    return -1;
  i0 = (int64_t)(uint32_t)((uint32_t)i0 + (uint32_t)L->e); /* the value a test in front of the first trip reads */
  int64_t n = irop_get_imm64_ex(ir, L->n), s = cv->step, as = s < 0 ? -s : s;
  int uns = L->cond == TOK_ULT || L->cond == TOK_ULE || L->cond == TOK_UGT || L->cond == TOK_UGE;
  int64_t a = uns ? (int64_t)(uint32_t)i0 : (int64_t)(int32_t)i0;
  int64_t b = uns ? (int64_t)(uint32_t)n : (int64_t)(int32_t)n;
  int64_t hi = uns ? (int64_t)UINT32_MAX : INT32_MAX, lo = uns ? 0 : INT32_MIN;
  int64_t t;
  switch (L->cond)
  {
  case TOK_LT: case TOK_ULT: t = a < b ? (b - a + as - 1) / as : 0; break;
  case TOK_LE: case TOK_ULE: t = b == hi ? -1 : a <= b ? (b - a) / as + 1 : 0; break;
  case TOK_GT: case TOK_UGT: t = a > b ? (a - b + as - 1) / as : 0; break;
  case TOK_GE: case TOK_UGE: t = b == lo ? -1 : a >= b ? (a - b) / as + 1 : 0; break;
  case TOK_NE:
    t = as == 1 ? (int64_t)(uint32_t)(s > 0 ? (uint32_t)n - (uint32_t)i0 : (uint32_t)i0 - (uint32_t)n) : -1;
    break;
  default: t = -1;
  }
  return t > 0 ? t : -1;
}

static int pu_factor(int ncopy)
{
  int env = pu_factor_env();
  if (env == 1)
    return 0;
  if (env == 2 || env == 4)
    return ncopy <= PU_MAX_BODY / env ? env : 0;
  if (ncopy <= PU_BODY_X4)
    return 4;
  if (ncopy <= pu_body_env())
    return 2;
  return 0;
}

/* Emission cursor over the NOP slots the rewrite claimed. */
typedef struct PuOut
{
  TCCIRState *ir;
  int pos, end;
  int line;
} PuOut;

static int pu_emit(PuOut *w, TccIrOp op, IROperand d, IROperand s1, IROperand s2)
{
  if (w->pos > w->end)
    tcc_ice("loop_unroll_partial: slot estimate too small");
  int at = w->pos++;
  write_instr_at_nop(w->ir, at, op, d, s1, s2);
  w->ir->compact_instructions[at].line_num = w->line;
  return at;
}

static IROperand pu_temp(TCCIRState *ir, int bt)
{
  return irop_make_vreg(tcc_ir_vreg_alloc_temp(ir), bt);
}

static void pu_jumpif(PuOut *w, int target, int cond)
{
  pu_emit(w, TCCIR_OP_JUMPIF, irop_make_imm32(-1, target, IROP_BTYPE_INT32),
          irop_make_imm32(-1, cond, IROP_BTYPE_INT32), irop_make_none());
}

/* Leaves for target unless `x cond n` (the loop's own test, on x). */
static void pu_test_exit(PuOut *w, const PuLoop *L, IROperand x, int target)
{
  if (L->tst_op == TCCIR_OP_TEST_ZERO)
  {
    pu_emit(w, TCCIR_OP_TEST_ZERO, irop_make_none(), x, irop_make_none());
    pu_jumpif(w, target, TOK_EQ);
    return;
  }
  pu_emit(w, TCCIR_OP_CMP, irop_make_none(), x, L->n);
  pu_jumpif(w, target, invert_cond_token(L->cond));
}

/* A read of BIV b's value OFF further on: `X <- v +- #imm` and the BIV copy fold the offset, else a temp. */
static IROperand pu_biv_read(PuOut *w, const PuBiv *b, IROperand o, int64_t off)
{
  if (!off)
    return o;
  int bt = irop_get_btype(b->dest);
  IROperand t = pu_temp(w->ir, bt);
  pu_emit(w, TCCIR_OP_ADD, t, b->dest, pu_imm(off, irop_get_btype(b->imm)));
  if (irop_is_vreg_value(o))
  {
    t.is_unsigned = o.is_unsigned;
    return t;
  }
  irop_set_vreg(&o, irop_get_vreg(t));
  return o;
}

static void pu_emit_copy(PuOut *w, const PuLoop *L, int c, const int32_t *temp_map)
{
  TCCIRState *ir = w->ir;
  for (int i = L->body_lo; i <= L->body_hi; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || pu_ctl_insn(L, i) || pu_skipped(L, i))
      continue;
    IROperand o[4];
    int m = pu_slots(ir, q, o);
    int op = q->op;
    int orig = q->orig_index;
    w->line = q->line_num;
    int folded = 0;
    for (int s = 0; s < 4; s++)
    {
      if (!(m >> s & 1))
        continue;
      int32_t vr = irop_get_vreg(o[s]);
      if (vr < 0)
        continue;
      int t = pu_temp_find(L, vr);
      if (t >= 0)
      {
        irop_set_vreg(&o[s], temp_map[c * L->ntemps + t]);
        continue;
      }
      int b = pu_biv_find(L, vr);
      if (b < 0)
        continue;
      const PuBiv *bv = &L->biv[b];
      int64_t off = (int64_t)c * bv->step + (i > bv->def ? bv->step : 0);
      if (!off)
        continue;
      int bt = irop_get_btype(o[s]);
      if (s == 1 && (op == TCCIR_OP_ASSIGN || op == TCCIR_OP_LOAD) && irop_is_vreg_value(o[s]))
      {
        op = TCCIR_OP_ADD;
        o[2] = pu_imm(off, bt);
        m |= 4;
        folded = 1;
        continue;
      }
      if (s == 1 && (op == TCCIR_OP_ADD || op == TCCIR_OP_SUB) && irop_is_vreg_value(o[s]) &&
          irop_is_immediate(o[2]) && (irop_get_tag(o[2]) == IROP_TAG_IMM32) && !tcc_ir_barrel_shift_at(ir, q))
      {
        int64_t imm = irop_get_imm64_ex(ir, o[2]);
        int64_t v = (op == TCCIR_OP_ADD ? imm : -imm) + off;
        if (v >= INT32_MIN && v <= INT32_MAX)
        {
          op = TCCIR_OP_ADD;
          o[2] = pu_imm(v, irop_get_btype(o[2]));
          folded = 1;
          continue;
        }
      }
      o[s] = pu_biv_read(w, bv, o[s], off);
    }
    w->line = q->line_num;
    int at = pu_emit(w, op, o[0], o[1], o[2]);
    if (m & 8)
      tcc_ir_pool_add(ir, o[3]);
    if (!folded)
      tcc_ir_copy_orig_annotations(ir, orig, ir->compact_instructions[at].orig_index);
  }
}

static int pu_slot_estimate(const PuLoop *L, int k, TCCIRState *ir)
{
  int reads = 0;
  for (int i = L->body_lo; i <= L->body_hi; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || pu_ctl_insn(L, i))
      continue;
    IROperand o[4];
    int m = pu_slots(ir, q, o);
    for (int s = 0; s < 4; s++)
      if ((m >> s & 1) && pu_biv_find(L, irop_get_vreg(o[s])) >= 0)
        reads++;
  }
  /* The other shapes: `E <- iv + #e` twice and a test before the remainder. */
  return 9 + k * (L->ncopy + reads) + L->nbiv + 4 + (L->legacy ? 0 : 4);
}

static int pu_rewrite(TCCIRState *ir, PuLoop *L, int k, int guard, int exact)
{
  const PuBiv *cv = &L->biv[L->ctl];
  const int S = L->start;
  const int need = pu_slot_estimate(L, k, ir);

  int32_t temp_map[4 * PU_MAX_TEMPS];
  for (int x = 0; x < k * L->ntemps; x++)
    temp_map[x] = tcc_ir_vreg_alloc_temp(ir);

  /* Entries other than the back edge jump to S; they must reach the new preheader. */
  int nent = 0;
  unique_ptr(int) ent = tcc_malloc(sizeof(int) * (size_t)(ir->next_instruction_index + 1));
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if ((q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) && i != L->back &&
        (int)tcc_ir_op_dest_imm(ir, q) == S)
      ent[nent++] = i;
  }

  unique_ptr(IRQuadCompact) nops = tcc_mallocz(sizeof(IRQuadCompact) * (size_t)need);
  for (int x = 0; x < need; x++)
  {
    nops[x].op = TCCIR_OP_NOP;
    nops[x].orig_index = tcc_ir_fresh_orig_index(ir);
  }
  tcc_ir_insert_instructions_before(ir, S, nops, need);
  for (int e = 0; e < nent; e++)
  {
    int at = ent[e] >= S ? ent[e] + need : ent[e];
    tcc_ir_op_set_dest(ir, &ir->compact_instructions[at], irop_make_imm32(-1, S, IROP_BTYPE_INT32));
  }
  for (int t = 0; t < ir->num_switch_tables; t++)
  {
    TCCIRSwitchTable *tb = &ir->switch_tables[t];
    if (tb->default_target == S + need)
      tb->default_target = S;
    for (int j = 0; tb->targets && j < tb->num_entries; j++)
      if (tb->targets[j] == S + need)
        tb->targets[j] = S;
  }

  /* Indices of the original loop, now the remainder. */
  const int R = S + need;
  PuLoop O = *L;
  O.start += need, O.end += need, O.cmp += need, O.jif += need, O.back += need;
  O.body_lo += need, O.body_hi += need;
  if (O.exit >= S)
    O.exit += need;
  for (int b = 0; b < O.nbiv; b++)
  {
    O.biv[b].def += need;
    if (O.biv[b].copy >= 0)
      O.biv[b].copy += need;
    if (O.biv[b].add >= 0)
      O.biv[b].add += need;
  }

  PuOut w = {ir, S, S + need - 1, ir->compact_instructions[O.cmp].line_num};
  IRQuadCompact *oc = &ir->compact_instructions[O.cmp];
  IROperand ca = tcc_ir_op_get_src1(ir, oc);
  IROperand cb = oc->op == TCCIR_OP_CMP ? tcc_ir_op_get_src2(ir, oc) : irop_make_none();
  int jcond = (int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[O.jif]);
  int bt = irop_get_btype(cv->dest);
  int64_t s = cv->step, span = (s < 0 ? -s : s) * k;
  IROperand iv = cv->dest;

  IROperand lim = irop_make_none();
  /* E: what a test in front of the first trip reads (the IV but for a test of a stepped value). */
  IROperand E = iv;
  if (!exact && L->e)
  {
    E = pu_temp(ir, bt);
    pu_emit(&w, TCCIR_OP_ADD, E, iv, pu_imm(L->e, irop_get_btype(cv->imm)));
  }
  if (exact)
    ;
  else if (L->top && !L->pre && L->alias == 0)
  {
    pu_emit(&w, oc->op, irop_make_none(), ca, cb);
    pu_jumpif(&w, O.exit, jcond);
  }
  else if (L->legacy && !guard && L->cond != TOK_NE)
  {
    pu_emit(&w, TCCIR_OP_CMP, irop_make_none(), ca, cb);
    pu_jumpif(&w, R, invert_cond_token(jcond));
  }
  else if (!L->legacy && L->cond != TOK_NE)
    pu_test_exit(&w, L, E, R); /* the remainder runs a pre-test part before leaving */
  if (!exact)
  {
    IROperand n = L->n;
    if (irop_is_immediate(n) && s > 0)
    {
      IROperand tn = pu_temp(ir, bt);
      pu_emit(&w, TCCIR_OP_ASSIGN, tn, pu_imm(irop_get_imm64_ex(ir, n), bt), irop_make_none());
      n = tn;
    }
    IROperand d = pu_temp(ir, bt), mk = pu_temp(ir, bt);
    lim = pu_temp(ir, bt);
    if (s > 0)
      pu_emit(&w, TCCIR_OP_SUB, d, n, E);
    else if (!L->legacy && irop_is_immediate(n) && irop_get_imm64_ex(ir, n) == 0)
      d = E; /* counting down to zero: the distance is the counter */
    else
      pu_emit(&w, TCCIR_OP_SUB, d, E, n);
    pu_emit(&w, TCCIR_OP_CMP, irop_make_none(), d, pu_imm(span, bt));
    pu_jumpif(&w, R, TOK_ULT);
    pu_emit(&w, TCCIR_OP_AND, mk, d, pu_imm(-span, bt));
    pu_emit(&w, s > 0 ? TCCIR_OP_ADD : TCCIR_OP_SUB, lim, iv, mk);
  }

  const int U = w.pos;
  for (int c = 0; c < k; c++)
    pu_emit_copy(&w, &O, c, temp_map);
  w.line = ir->compact_instructions[O.cmp].line_num;
  for (int b = 0; b < O.nbiv; b++)
    pu_emit(&w, TCCIR_OP_ADD, O.biv[b].dest, O.biv[b].dest, pu_imm(O.biv[b].step * k, irop_get_btype(O.biv[b].imm)));
  if (exact)
  {
    /* The trip count is a multiple of k: the original test ends the unrolled loop, the original loop goes. */
    pu_emit(&w, TCCIR_OP_CMP, irop_make_none(), ca, cb);
    pu_jumpif(&w, U, L->top ? invert_cond_token(jcond) : jcond);
    ir->compact_instructions[w.pos - 1].no_unroll = 1;
    for (int i = O.start; i <= O.end; i++)
      ir->compact_instructions[i].op = TCCIR_OP_NOP;
    const int n_all = ir->next_instruction_index;
    if (pu_next_real(ir, O.end + 1, n_all - 1) != pu_next_real(ir, O.exit, n_all - 1))
      pu_emit(&w, TCCIR_OP_JUMP, irop_make_imm32(-1, O.exit, IROP_BTYPE_INT32), irop_make_none(), irop_make_none());
  }
  else
  {
    pu_emit(&w, TCCIR_OP_CMP, irop_make_none(), iv, lim);
    pu_jumpif(&w, U, TOK_NE);
    ir->compact_instructions[w.pos - 1].no_unroll = 1;
  }
  if (!L->top && !exact && L->legacy)
  {
    pu_emit(&w, TCCIR_OP_CMP, irop_make_none(), ca, cb);
    pu_jumpif(&w, O.exit, invert_cond_token(jcond));
  }
  else if (!L->top && !exact)
  {
    /* The test ending the last unrolled trip, rebuilt from the IV. */
    IROperand x = iv;
    if (L->e)
    {
      x = pu_temp(ir, bt);
      pu_emit(&w, TCCIR_OP_ADD, x, iv, pu_imm(L->e, irop_get_btype(cv->imm)));
    }
    pu_test_exit(&w, L, x, O.exit);
  }
  ir->compact_instructions[U].is_jump_target = 1;
  ir->compact_instructions[U].align_target = 1;
  if (!exact)
    ir->compact_instructions[R].is_jump_target = 1;
  if (O.exit < ir->next_instruction_index) /* else the epilogue */
    ir->compact_instructions[O.exit].is_jump_target = 1;
  if (nent)
    ir->compact_instructions[S].is_jump_target = 1;
  ir->compact_instructions[O.back].no_unroll = 1;
  tcc_ir_frame_scope_widen(ir, S, O.end);
  return w.pos - S;
}

static int pu_try(TCCIRState *ir, IRCFG *cfg, int header_b, uint8_t *member, uint8_t *scratch, int *budget)
{
  LcsSpan sp;
  if (!lcs_cand_span(ir, cfg, header_b, member, scratch, PU_MAX_SPAN, &sp))
    return 0;
  PuLoop L;
  if (!pu_match(ir, cfg, header_b, &sp, &L))
  {
    TCC_DBG_TRACE(pu_trace, (stderr, "unroll_partial: %s [%d..%d] skip: shape\n", funcname, sp.start, sp.end));
    return 0;
  }
  int live_in;
  if (!pu_scan_body(ir, &L, &live_in) || live_in > pu_live_env())
  {
    TCC_DBG_TRACE(pu_trace, (stderr, "unroll_partial: %s [%d..%d] skip: body or live-in\n", funcname, sp.start, sp.end));
    return 0;
  }
  int k = pu_factor(L.ncost);
  if (k < 2 || k * L.ncopy > *budget || !pu_temps_local(ir, &L))
  {
    TCC_DBG_TRACE(pu_trace, (stderr, "unroll_partial: %s [%d..%d] skip: size %d or temps\n", funcname, sp.start,
                             sp.end, L.ncopy));
    return 0;
  }
  int64_t trips = pu_const_trips(ir, &L);
  while (trips > 0 && k >= 2 && trips < 2 * k)
    k /= 2;
  if (k < 2)
    return 0;
  /* The exact form ends the copies with the loop's own test, which a stepped or aliased IV would need rebuilt. */
  int exact = L.legacy && trips > 0 && trips % k == 0;
  if (!exact && pu_exact_env())
    return 0;
  int guard = !L.top && !exact && L.legacy && pu_has_guard(ir, &L);
  TCC_DBG_TRACE(pu_trace, (stderr, "unroll_partial: %s [%d..%d] %s%s%s k=%d body=%d guard=%d trips=%lld e=%lld\n",
                           funcname, L.start, L.end, L.top ? "top" : "bottom", L.pre ? "+pre" : "",
                           L.tst_op == TCCIR_OP_TEST_ZERO ? " test0" : "", k, L.ncopy, guard, (long long)trips,
                           (long long)L.e));
  *budget -= pu_rewrite(ir, &L, k, guard, exact);
  return 1;
}

int ssa_opt_loop_unroll_partial(TCCIRState *ir)
{
  if (!ir || ir->next_instruction_index == 0 || !tcc_ir_cfg_flat_has_backedge(ir))
    return 0;
  if (pu_factor_env() == 1 || (!pu_body_env() && !pu_factor_env()))
    return 0;
  IRCFG *cfg = tcc_ir_cfg_build(ir);
  if (!cfg || cfg->num_blocks <= 1)
  {
    tcc_ir_cfg_free(cfg);
    return 0;
  }
  tcc_ir_cfg_compute_dominators(cfg);
  const int nb = cfg->num_blocks;
  unique_ptr(uint8_t) is_header = tcc_mallocz((size_t)nb);
  unique_ptr(uint8_t) member = tcc_malloc((size_t)nb);
  unique_ptr(uint8_t) scratch = tcc_malloc((size_t)nb);
  lcs_mark_headers(cfg, is_header);
  unique_ptr(int) order = tcc_malloc(sizeof(int) * (size_t)nb);
  int nh = 0;
  for (int h = 0; h < nb; h++)
    if (is_header[h] == 1)
      order[nh++] = h;
  /* Last loop first: a rewrite only moves instructions at and after its own loop. */
  for (int a = 1; a < nh; a++)
    for (int b = a; b > 0 && cfg->blocks[order[b]].start_idx > cfg->blocks[order[b - 1]].start_idx; b--)
    {
      int t = order[b];
      order[b] = order[b - 1];
      order[b - 1] = t;
    }
  int budget = PU_FN_BUDGET, done = 0;
  for (int x = 0; x < nh && budget > 0; x++)
  {
    int h = order[x];
    lcs_collect_header_members(cfg, h, member, scratch);
    int nested = 0;
    for (int h2 = 0; h2 < nb && !nested; h2++)
      nested = h2 != h && is_header[h2] && member[h2];
    if (!nested)
      done += pu_try(ir, cfg, h, member, scratch, &budget);
  }
  tcc_ir_cfg_free(cfg);
  return done;
}
