/*
 *  TCC SSA opt - constant string/memory builtin folding pass (driver + handlers)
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

#include "ir.h"
#include "ssa_opt.h"
#include "opt_utils.h"
#include "str_handlers.h"
#include "const_string_fold.h"
#include <string.h>

/* ========================================================================
 * Shared rewrite helpers & handler boilerplate macros
 * ======================================================================== */

static int strfold_finish_imm32(StrFoldCtx *c, int val)
{
  IRQuadCompact *q = &c->ir->compact_instructions[c->call_idx];

  ir_opt_nop_call_params(c->ir, c->call_idx);
  q->op = TCCIR_OP_ASSIGN;
  tcc_ir_set_src1_imm32(c->ir, c->call_idx, val, VT_INT);
  tcc_ir_set_src2(c->ir, c->call_idx, IROP_NONE);
  return 1;
}

int strfold_finish_sym_or_null(StrFoldCtx *c, IROperand sym, int off)
{
  IRQuadCompact *q = &c->ir->compact_instructions[c->call_idx];
  IROperand res;

  if (off < 0)
  {
    res = irop_make_imm32(-1, 0, IROP_BTYPE_INT32);
  }
  else
  {
    IRPoolSymref *sr = irop_get_symref_ex(c->ir, sym);
    uint32_t pidx;
    if (!sr)
      return 0;
    pidx = tcc_ir_pool_add_symref(c->ir, sr->sym, sr->addend + off, sr->flags);
    res = irop_make_symref(irop_get_vreg(sym), pidx, sym.is_lval, irop_get_btype(sym));
  }

  ir_opt_nop_call_params(c->ir, c->call_idx);
  q->op = TCCIR_OP_ASSIGN;
  tcc_ir_set_src1(c->ir, c->call_idx, res);
  tcc_ir_set_src2(c->ir, c->call_idx, IROP_NONE);
  return 1;
}

#define DEFINE_STRFOLD_INT(name, bi_id, eval_call) \
  static int name##_can_fold(const StrFoldCtx *c) \
  { \
    int val; \
    return eval_call; \
  } \
  static int name##_fold(StrFoldCtx *c) \
  { \
    int val; \
    if (!(eval_call)) \
      return 0; \
    return strfold_finish_imm32(c, val); \
  } \
  const StrFoldHandler tcc_strfold_##name = {bi_id, #name, name##_can_fold, name##_fold}

#define DEFINE_STRFOLD_SYM(name, bi_id, eval_call) \
  static int name##_can_fold(const StrFoldCtx *c) \
  { \
    IROperand sym; \
    int off; \
    return eval_call; \
  } \
  static int name##_fold(StrFoldCtx *c) \
  { \
    IROperand sym; \
    int off; \
    if (!(eval_call)) \
      return 0; \
    return strfold_finish_sym_or_null(c, sym, off); \
  } \
  const StrFoldHandler tcc_strfold_##name = {bi_id, #name, name##_can_fold, name##_fold}

/* ========================================================================
 * strlen
 * ======================================================================== */

static int strlen_eval(const StrFoldCtx *c, int *out_len)
{
  IROperand arg0;
  const char *s;
  int stack_len;

  if (!c->is_valued)
    return 0;
  if (!ir_opt_get_call_param_operand(c->ir, c->call_idx, 0, &arg0))
    return 0;
  if (ir_opt_eval_const_string(c->ir, arg0, c->call_idx, &s, 0))
  {
    *out_len = (int)strlen(s);
    return 1;
  }
  if (ir_opt_eval_stack_strlen(c->ir, arg0, c->call_idx, &stack_len))
  {
    *out_len = stack_len;
    return 1;
  }
  return 0;
}

DEFINE_STRFOLD_INT(strlen, STRBI_STRLEN, strlen_eval(c, &val));

/* ========================================================================
 * __tcc_fortify_str
 * ======================================================================== */

/* __tcc_fortify_str(p, n) (builtin/fortify.c, before a call whose argument
 * is a null_terminated_string_arg) ends the program when p's NUL is not in
 * its object's n bytes.  A string whose length is known here -- a literal,
 * or a frame buffer whose bytes this function wrote (`char buf[] =
 * "/usr/lib"`) -- with its NUL inside the n bytes needs no check: the call
 * goes.  The frontend folds what sizes alone prove; only this needs the
 * bytes, which the frontend does not follow. */
static int fortify_str_fits(const StrFoldCtx *c)
{
  IROperand a0, a1;
  const char *s;
  int len;
  if (c->is_valued)
    return 0;
  if (!ir_opt_get_call_param_operand(c->ir, c->call_idx, 1, &a1) || !irop_is_immediate(a1) ||
      !irop_is_plain_imm(a1) || a1.btype == IROP_BTYPE_INT64)
    return 0;
  const uint32_t n = (uint32_t)irop_get_imm64_ex(c->ir, a1);
  if (!ir_opt_get_call_param_operand(c->ir, c->call_idx, 0, &a0))
    return 0;
  if (ir_opt_eval_const_string(c->ir, a0, c->call_idx, &s, 0))
    len = (int)strlen(s);
  else if (!ir_opt_eval_stack_strlen(c->ir, a0, c->call_idx, &len))
    return 0;
  return len >= 0 && (uint32_t)len < n;
}

static int fortify_str_fold(StrFoldCtx *c)
{
  if (!fortify_str_fits(c))
    return 0;
  ir_opt_nop_call_params(c->ir, c->call_idx);
  c->ir->compact_instructions[c->call_idx].op = TCCIR_OP_NOP;
  return 1;
}

const StrFoldHandler tcc_strfold_fortify_str = {
    STRBI_FORTIFY_STR,
    "__tcc_fortify_str",
    fortify_str_fits,
    fortify_str_fold,
};

/* ========================================================================
 * strcmp / strncmp / memcmp
 * ======================================================================== */

static int strcmp_family_eval(const StrFoldCtx *c, int *out_result)
{
  IROperand arg0, arg1, arg2;
  const char *s1, *s2;
  uint64_t n;

  if (!c->is_valued)
    return 0;
  if (!ir_opt_get_call_param_operand(c->ir, c->call_idx, 0, &arg0) ||
      !ir_opt_get_call_param_operand(c->ir, c->call_idx, 1, &arg1))
    return 0;

  if (c->builtin_id == STRBI_STRCMP)
  {
    if (!ir_opt_eval_const_string(c->ir, arg0, c->call_idx, &s1, 0) ||
        !ir_opt_eval_const_string(c->ir, arg1, c->call_idx, &s2, 0))
      return 0;
    *out_result = ir_opt_fold_strcmp_result(s1, s2);
    return 1;
  }

  /* strncmp/memcmp: n==0 is 0 regardless of the (possibly non-constant) args,
   * so resolve the length before touching the string operands. */
  if (!ir_opt_get_call_param_operand(c->ir, c->call_idx, 2, &arg2) ||
      !ir_opt_eval_const_u64(c->ir, arg2, c->call_idx, &n, 0))
    return 0;
  if (n == 0)
  {
    *out_result = 0;
    return 1;
  }
  if (!ir_opt_eval_const_string(c->ir, arg0, c->call_idx, &s1, 0) ||
      !ir_opt_eval_const_string(c->ir, arg1, c->call_idx, &s2, 0))
    return 0;
  /* eval_const_string reads up to the first NUL; refuse if either operand's
   * compared window would run past that known length. */
  if (n > (uint64_t)strlen(s1) + 1 || n > (uint64_t)strlen(s2) + 1)
    return 0;

  if (c->builtin_id == STRBI_STRNCMP)
    *out_result = ir_opt_fold_strncmp_result(s1, s2, n);
  else
    *out_result = ir_opt_fold_memcmp_result(s1, s2, n);
  return 1;
}

DEFINE_STRFOLD_INT(strcmp, STRBI_STRCMP, strcmp_family_eval(c, &val));
const StrFoldHandler tcc_strfold_strncmp = {STRBI_STRNCMP, "strncmp", strcmp_can_fold, strcmp_fold};
const StrFoldHandler tcc_strfold_memcmp = {STRBI_MEMCMP, "memcmp", strcmp_can_fold, strcmp_fold};

/* ========================================================================
 * memchr
 * ======================================================================== */

/* memchr(s,c,n) -> &s+off (first match within n bytes) or NULL.  Only the bytes
 * up to and including the NUL are known, so n > strlen(s)+1 does not fold.
 * out_off = byte index of the match relative to sym->addend, or -1 = NULL. */
static int memchr_eval(const StrFoldCtx *c, IROperand *out_sym, int *out_off)
{
  IROperand arg0, arg1, arg2, sym;
  const char *s;
  uint64_t needle, n;

  if (!c->is_valued)
    return 0;
  if (!ir_opt_get_call_param_operand(c->ir, c->call_idx, 0, &arg0) ||
      !ir_opt_get_call_param_operand(c->ir, c->call_idx, 1, &arg1) ||
      !ir_opt_get_call_param_operand(c->ir, c->call_idx, 2, &arg2))
    return 0;
  if (!ir_opt_eval_const_u64(c->ir, arg2, c->call_idx, &n, 0))
    return 0;
  if (!ir_opt_eval_const_string(c->ir, arg0, c->call_idx, &s, 0) ||
      !ir_opt_eval_const_string_operand(c->ir, arg0, c->call_idx, &sym, 0))
    return 0;
  if (irop_get_tag(sym) != IROP_TAG_SYMREF)
    return 0;
  if (!ir_opt_eval_const_u64(c->ir, arg1, c->call_idx, &needle, 0))
    return 0;
  if (n > (uint64_t)strlen(s) + 1)
    return 0;
  if (!ir_opt_fold_memchr_offset(s, (unsigned char)needle, n, out_off))
    return 0;

  *out_sym = sym;
  return 1;
}

DEFINE_STRFOLD_SYM(memchr, STRBI_MEMCHR, memchr_eval(c, &sym, &off));

/* ========================================================================
 * strcpy -> BLOCK_COPY
 * ======================================================================== */

/* strcpy(stack_dst, "literal") -> BLOCK_COPY(dst, literal, L+1).  The backend
 * lowers a small BLOCK_COPY to inline stores and a large one to memcpy -- both
 * strictly better than the strcpy call.  L+1 need not be a whole number of
 * words: tcc_gen_machine_block_copy_mop copies the 1..3 byte tail as bytes, so
 * dst is never touched past the terminating NUL. */
static int strcpy_prepare(const StrFoldCtx *c, IROperand *out_dst, IROperand *out_src, int *out_size)
{
  IROperand dst, src, src_sym;
  const char *s;
  int len;

  if (!ir_opt_get_call_param_operand(c->ir, c->call_idx, 0, &dst) ||
      !ir_opt_get_call_param_operand(c->ir, c->call_idx, 1, &src))
    return 0;

  /* dst must be a bare stack address -- BLOCK_COPY's destination is a stack
   * frame offset (codegen reads it directly, no pointer register). */
  if (irop_get_tag(dst) != IROP_TAG_STACKOFF || dst.is_lval)
    return 0;

  /* ...and the lowering stores the body with STM, which faults on a non-word
   * destination (UsageFault regardless of UNALIGN_TRP): `buf + 1` stays a call. */
  if ((irop_get_stack_offset(dst) & 3) != 0)
    return 0;

  if (ir_opt_eval_const_string(c->ir, src, c->call_idx, &s, 0) &&
      ir_opt_eval_const_string_operand(c->ir, src, c->call_idx, &src_sym, 0))
  {
    len = (int)strlen(s);
  }
  else if (!ir_opt_eval_stack_const_string(c->ir, src, c->call_idx, &src_sym, &len))
  {
    /* A frame buffer holding known contents copies from the rodata those contents
     * came from, which is what lets a local const array feed an inlined copy. */
    return 0;
  }
  if (len < 0)
    return 0;

  /* BLOCK_COPY reads the source with LDM, which faults on an unaligned base: a
   * substring ("abc"+1) and a named char array need not be word aligned. */
  {
    IRPoolSymref *sr = irop_get_symref_ex(c->ir, src_sym);
    if (!sr || !ir_opt_symref_word_aligned(sr))
      return 0;
  }

  /* strcpy returns dst; if the result is consumed the copy alone is not enough.
   * A -1 result vreg means the call produces no value (discarded) -> safe. */
  if (c->is_valued)
  {
    int32_t rv = tcc_ir_op_dest_vreg(c->ir, &c->ir->compact_instructions[c->call_idx]);
    if (rv != -1)
    {
      IRSSAVregInfo *vi;
      if (!c->ssa)
        return 0;
      vi = ssa_opt_vinfo(c->ssa, rv);
      if (!vi || vi->use_count != 0)
        return 0;
    }
  }

  *out_dst = irop_make_stackoff(-1, irop_get_stack_offset(dst), 1, 0, IROP_BTYPE_INT32);
  *out_src = src_sym;
  *out_size = len + 1;
  return 1;
}

static int strcpy_can_fold(const StrFoldCtx *c)
{
  IROperand dst, src;
  int size;
  return strcpy_prepare(c, &dst, &src, &size);
}

static int strcpy_fold(StrFoldCtx *c)
{
  IRQuadCompact *q = &c->ir->compact_instructions[c->call_idx];
  IROperand dst, src;
  int size, pool_base;

  if (!strcpy_prepare(c, &dst, &src, &size))
    return 0;

  ir_opt_nop_call_params(c->ir, c->call_idx);

  pool_base = tcc_ir_iroperand_pool_add(c->ir, dst);
  tcc_ir_iroperand_pool_add(c->ir, src);
  tcc_ir_iroperand_pool_add(c->ir, irop_make_imm32(-1, size, VT_INT));

  q->op = TCCIR_OP_BLOCK_COPY;
  q->operand_base = pool_base;
  return 1;
}

const StrFoldHandler tcc_strfold_strcpy = {
    STRBI_STRCPY,
    "strcpy",
    strcpy_can_fold,
    strcpy_fold,
};

/* ========================================================================
 * strspn / strcspn
 * ======================================================================== */

static int span_eval(const StrFoldCtx *c, size_t (*fn)(const char *, const char *), int *out_val)
{
  IROperand arg0, arg1;
  const char *s, *set;

  if (!c->is_valued)
    return 0;
  if (!ir_opt_get_call_param_operand(c->ir, c->call_idx, 0, &arg0) ||
      !ir_opt_get_call_param_operand(c->ir, c->call_idx, 1, &arg1))
    return 0;
  if (!ir_opt_eval_const_string(c->ir, arg0, c->call_idx, &s, 0) ||
      !ir_opt_eval_const_string(c->ir, arg1, c->call_idx, &set, 0))
    return 0;
  *out_val = (int)fn(s, set);
  return 1;
}

DEFINE_STRFOLD_INT(strspn, STRBI_STRSPN, span_eval(c, strspn, &val));
DEFINE_STRFOLD_INT(strcspn, STRBI_STRCSPN, span_eval(c, strcspn, &val));

/* ========================================================================
 * strchr / index / strrchr / rindex
 * ======================================================================== */

/* strchr(s,c)/index(s,c) -> &s+off (first match), strrchr(s,c)/rindex(s,c) ->
 * &s+off (last match), NULL when not found.  c is truncated to unsigned char;
 * the terminating NUL is a valid target (c=='\0' returns a pointer to it, never
 * NULL). */
static int search_eval(const StrFoldCtx *c, int last, IROperand *out_sym, int *out_off)
{
  IROperand arg0, arg1, sym;
  const char *s;
  uint64_t chv;
  unsigned char target;
  size_t len, i;
  int found;

  if (!c->is_valued)
    return 0;
  if (!ir_opt_get_call_param_operand(c->ir, c->call_idx, 0, &arg0) ||
      !ir_opt_get_call_param_operand(c->ir, c->call_idx, 1, &arg1))
    return 0;
  if (!ir_opt_eval_const_u64(c->ir, arg1, c->call_idx, &chv, 0))
    return 0;
  if (!ir_opt_eval_const_string(c->ir, arg0, c->call_idx, &s, 0) ||
      !ir_opt_eval_const_string_operand(c->ir, arg0, c->call_idx, &sym, 0))
    return 0;
  if (irop_get_tag(sym) != IROP_TAG_SYMREF)
    return 0;

  target = (unsigned char)chv;
  len = strlen(s);
  found = -1;
  for (i = 0; i <= len; i++)
  {
    if ((unsigned char)s[i] == target)
    {
      found = (int)i;
      if (!last)
        break;
    }
  }

  *out_sym = sym;
  *out_off = found;
  return 1;
}

DEFINE_STRFOLD_SYM(strchr, STRBI_STRCHR, search_eval(c, 0, &sym, &off));
const StrFoldHandler tcc_strfold_index = {STRBI_INDEX, "index", strchr_can_fold, strchr_fold};
DEFINE_STRFOLD_SYM(strrchr, STRBI_STRRCHR, search_eval(c, 1, &sym, &off));
const StrFoldHandler tcc_strfold_rindex = {STRBI_RINDEX, "rindex", strrchr_can_fold, strrchr_fold};

/* ========================================================================
 * strstr / strpbrk
 * ======================================================================== */

/* Byte index of the first substring match, empty needle -> 0 (C returns hay). */
static int strstr_off(const char *s, const char *t)
{
  const char *hit;
  if (t[0] == '\0')
    return 0;
  hit = strstr(s, t);
  return hit ? (int)(hit - s) : -1;
}

/* Byte index of the first char of s that occurs in accept, empty accept -> -1. */
static int strpbrk_off(const char *s, const char *t)
{
  const char *hit = strpbrk(s, t);
  return hit ? (int)(hit - s) : -1;
}

static int search2_eval(const StrFoldCtx *c, int (*off_fn)(const char *, const char *), IROperand *out_sym,
                        int *out_off)
{
  IROperand arg0, arg1, sym;
  const char *s, *t;

  if (!c->is_valued)
    return 0;
  if (!ir_opt_get_call_param_operand(c->ir, c->call_idx, 0, &arg0) ||
      !ir_opt_get_call_param_operand(c->ir, c->call_idx, 1, &arg1))
    return 0;
  if (!ir_opt_eval_const_string(c->ir, arg0, c->call_idx, &s, 0) ||
      !ir_opt_eval_const_string(c->ir, arg1, c->call_idx, &t, 0))
    return 0;
  if (!ir_opt_eval_const_string_operand(c->ir, arg0, c->call_idx, &sym, 0))
    return 0;
  if (irop_get_tag(sym) != IROP_TAG_SYMREF)
    return 0;

  *out_sym = sym;
  *out_off = off_fn(s, t);
  return 1;
}

/* gcc makes no call of strstr for an empty or one-character needle, also where
 * an asm label redirects it: such a call goes to our helper, not to the label.
 * The others stay with the label (string_calls leaves them). */
static int strstr_redirected_short_needle(const StrFoldCtx *c)
{
  Sym *callee = tcc_ir_op_src1_sym(c->ir, &c->ir->compact_instructions[c->call_idx]);
  IROperand arg1;
  const char *t;

  return callee && callee->asm_label && ir_opt_get_call_param_operand(c->ir, c->call_idx, 1, &arg1) &&
         ir_opt_eval_const_string(c->ir, arg1, c->call_idx, &t, 0) && (!t[0] || !t[1]);
}

static int strstr_can_fold(const StrFoldCtx *c)
{
  IROperand sym;
  int off;
  return search2_eval(c, strstr_off, &sym, &off) || strstr_redirected_short_needle(c);
}

static int strstr_fold(StrFoldCtx *c)
{
  IROperand sym;
  int off;
  if (search2_eval(c, strstr_off, &sym, &off))
    return strfold_finish_sym_or_null(c, sym, off);
  return strstr_redirected_short_needle(c) && change_callee_sym_keep_type(c->ir, c->call_idx, "__tcc_strstr");
}
const StrFoldHandler tcc_strfold_strstr = {STRBI_STRSTR, "strstr", strstr_can_fold, strstr_fold};

DEFINE_STRFOLD_SYM(strpbrk, STRBI_STRPBRK, search2_eval(c, strpbrk_off, &sym, &off));

/* ========================================================================
 * Driver + Registry
 * ======================================================================== */

static const StrFoldHandler *const g_handlers[] = {
    &tcc_strfold_strlen,
    &tcc_strfold_strcmp,
    &tcc_strfold_strncmp,
    &tcc_strfold_memcmp,
    &tcc_strfold_memchr,
    &tcc_strfold_strcpy,
    &tcc_strfold_strspn,
    &tcc_strfold_strcspn,
    &tcc_strfold_strchr,
    &tcc_strfold_index,
    &tcc_strfold_strrchr,
    &tcc_strfold_rindex,
    &tcc_strfold_strstr,
    &tcc_strfold_strpbrk,
    &tcc_strfold_fortify_str,
};

static const StrFoldHandler *g_by_id[STRBI__COUNT];
static int g_index_built;

static void ensure_index_built(void)
{
  if (g_index_built)
    return;
  for (size_t k = 0; k < sizeof(g_handlers) / sizeof(g_handlers[0]); k++)
  {
    const StrFoldHandler *h = g_handlers[k];
    if (h->builtin_id > STRBI_UNKNOWN && h->builtin_id < STRBI__COUNT)
      g_by_id[h->builtin_id] = h;
  }
  g_index_built = 1;
}

/* ctx may be NULL: the early flat-region run has no SSA state yet, and every
 * handler either ignores it or checks it (strcpy). */
static int const_string_fold_core(TCCIRState *ir, IRSSAOptCtx *ctx)
{
  int changes = 0;

  ensure_index_built();
  /* The handlers' evaluators ask single-def and defining-instruction
   * questions per call argument, each a function scan without the vreg
   * index.  can_fold only reads; a fold edits the IR its own way, so the
   * index is marked stale after each one. */
  int vidx = tcc_ir_vreg_index_open(ir);

  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    Sym *callee;
    int id;
    const StrFoldHandler *h;
    StrFoldCtx c;

    if (q->op != TCCIR_OP_FUNCCALLVAL && q->op != TCCIR_OP_FUNCCALLVOID)
      continue;

    callee = tcc_ir_op_src1_sym(ir, q);
    if (!callee)
      continue;

    const char *cname = ir_opt_fold_name(callee);
    id = resolve_str_builtin_id(cname ? callee->v : 0, cname);
    /* -ffortify's string check (builtin/fortify.c): known only here, so the
       frontend does not take it for a string builtin */
    if (id == STRBI_UNKNOWN && cname && cname[0] == '_' && !strcmp(cname, "__tcc_fortify_str"))
      id = STRBI_FORTIFY_STR;
    if (id <= STRBI_UNKNOWN || id >= STRBI__COUNT)
      continue;

    if (!str_builtin_decl_matches(callee, id)) /* a program may define its own bcopy, index, stpncpy, ... */
      continue;

    h = g_by_id[id];
    if (!h)
      continue;

    c.ssa = ctx;
    c.ir = ir;
    c.call_idx = i;
    c.builtin_id = id;
    c.is_valued = (q->op == TCCIR_OP_FUNCCALLVAL);

    int folded = h->fold(&c);
    if (folded)
    {
      changes += folded;
      tcc_ir_vreg_index_dirty(ir);
    }
  }

  tcc_ir_vreg_index_close(ir, vidx);
  return changes;
}

int tcc_ir_ssa_opt_const_string_fold(IRSSAOptCtx *ctx)
{
  int changes = const_string_fold_core(ctx->ir, ctx);

  if (changes)
    tcc_ir_ssa_opt_rebuild(ctx);

  return changes;
}
