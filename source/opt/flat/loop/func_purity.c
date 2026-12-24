/*
 *  TCC IR - Function purity table, cache and inference (for LICM call hoisting)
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

#include "licm.h"
#include "opt_range.h"
#include "opt.h"
#include "opt_utils.h"
#include "cfg.h"
#include "core.h"
#include "pool.h"
#include "vreg.h"
#include <string.h>

/* purity: 2 = PURE (reads memory: string/memory functions),
 *         3 = CONST (depends only on arguments: math, ctype).
 * Sorted in strcmp order: pure_table_lookup binary-searches it (a linear
 * strcmp scan here was ~1% of all compile work: every call site of every
 * function in every opt pass queries it). */
static const struct
{
  const char *TCC_RODATA_REL name;
  int purity;
} pure_func_table[] = {
    {"__tcc_memcmp1", 2},
    {"__tcc_strcmp", 2},
    {"__tcc_strcspn", 2},
    {"__tcc_strlen", 2},
    {"__tcc_strnlen", 2},
    {"__tcc_strpbrk", 2},
    {"__tcc_strrchr", 2},
    {"__tcc_strstr", 2},
    {"abs", 3},
    {"atan", 3},
    {"atan2", 3},
    {"atan2f", 3},
    {"atanf", 3},
    {"ceil", 3},
    {"ceilf", 3},
    {"cos", 3},
    {"cosf", 3},
    {"exp", 3},
    {"expf", 3},
    {"fabs", 3},
    {"fabsf", 3},
    {"floor", 3},
    {"floorf", 3},
    {"fmod", 3},
    {"fmodf", 3},
    {"isalnum", 3},
    {"isalpha", 3},
    {"iscntrl", 3},
    {"isdigit", 3},
    {"isgraph", 3},
    {"islower", 3},
    {"isprint", 3},
    {"ispunct", 3},
    {"isspace", 3},
    {"isupper", 3},
    {"isxdigit", 3},
    {"labs", 3},
    {"llabs", 3},
    {"log", 3},
    {"log10", 3},
    {"log10f", 3},
    {"logf", 3},
    {"memchr", 2},
    {"memcmp", 2},
    {"pow", 3},
    {"powf", 3},
    {"round", 3},
    {"roundf", 3},
    {"sin", 3},
    {"sinf", 3},
    {"sqrt", 3},
    {"sqrtf", 3},
    {"strchr", 2},
    {"strcmp", 2},
    {"strcspn", 2},
    {"strlen", 2},
    {"strncmp", 2},
    {"strpbrk", 2},
    {"strrchr", 2},
    {"strspn", 2},
    {"strstr", 2},
    {"tan", 3},
    {"tanf", 3},
    {"tolower", 3},
    {"toupper", 3},
};

#define NUM_PURE_FUNCS (sizeof(pure_func_table) / sizeof(pure_func_table[0]))

/* Table purity of `name`, or TCC_FUNC_PURITY_UNKNOWN. */
static int pure_table_lookup(const char *name)
{
  int lo = 0, hi = (int)NUM_PURE_FUNCS - 1;
#ifdef CONFIG_TCC_DEBUG
  static int checked;
  if (!checked)
  {
    for (size_t k = 1; k < NUM_PURE_FUNCS; k++)
      if (strcmp(pure_func_table[k - 1].name, pure_func_table[k].name) >= 0)
        tcc_ice("pure_func_table is not sorted at '%s'", pure_func_table[k].name);
    checked = 1;
  }
#endif
  while (lo <= hi)
  {
    int mid = (lo + hi) / 2;
    int c = strcmp(name, pure_func_table[mid].name);
    if (c == 0)
      return pure_func_table[mid].purity;
    if (c < 0)
      hi = mid - 1;
    else
      lo = mid + 1;
  }
  return TCC_FUNC_PURITY_UNKNOWN;
}

/* The cache is an open-addressed table keyed by token (0 = empty slot), at
 * most half full.  It was a list of 256 entries scanned linearly: in a TU with
 * more functions -- a Zig kernel has ~1900 -- everything compiled after the
 * 256th was never cached, so neither LICM nor a caller's own inference ever
 * learned that it was pure. */
static int purity_slot(const TCCState *s, int func_token)
{
  unsigned mask = (unsigned)s->func_purity_cache_cap - 1;
  unsigned h = ((unsigned)func_token * 2654435761u) & mask;
  while (s->func_purity_cache[h].token && s->func_purity_cache[h].token != func_token)
    h = (h + 1) & mask;
  return (int)h;
}

void tcc_ir_cache_func_purity(TCCState *s, int func_token, TCCFuncPurity purity)
{
  if (!s || func_token < TOK_IDENT)
    return;
  if (s->func_purity_cache_cap && s->func_purity_cache[purity_slot(s, func_token)].token)
    return; /* first verdict wins */
  if (s->func_purity_cache_count >= FUNC_PURITY_CACHE_SIZE)
    return;

  if ((s->func_purity_cache_count + 1) * 2 > s->func_purity_cache_cap)
  {
    int old_cap = s->func_purity_cache_cap;
    __typeof__(s->func_purity_cache) old = s->func_purity_cache;
    s->func_purity_cache_cap = old_cap ? old_cap * 2 : 64;
    s->func_purity_cache = tcc_mallocz(s->func_purity_cache_cap * sizeof(*s->func_purity_cache));
    for (int i = 0; i < old_cap; i++)
      if (old[i].token)
        s->func_purity_cache[purity_slot(s, old[i].token)] = old[i];
    tcc_free(old);
  }

  int h = purity_slot(s, func_token);
  s->func_purity_cache[h].token = func_token;
  s->func_purity_cache[h].purity = purity;
  s->func_purity_cache_count++;

  LOG_LICM("PURITY: Cached '%s' as %s", get_tok_str(func_token, NULL),
         purity == TCC_FUNC_PURITY_CONST  ? "CONST"
         : purity == TCC_FUNC_PURITY_PURE ? "PURE"
                                          : "IMPURE");
}

void tcc_ir_reset_func_purity_cache(TCCState *s)
{
  tcc_free(s->func_purity_cache);
  s->func_purity_cache = NULL;
  s->func_purity_cache_cap = 0;
  s->func_purity_cache_count = 0;
}

int tcc_ir_lookup_func_purity(TCCState *s, int func_token)
{
  if (!s || func_token < TOK_IDENT || !s->func_purity_cache_cap)
    return -1;
  int h = purity_slot(s, func_token);
  return s->func_purity_cache[h].token ? s->func_purity_cache[h].purity : -1;
}

/* Conservative: 0 for any address we cannot prove is stack/param */
static int is_stack_or_param_addr(TCCIRState *ir, IROperand op)
{
  int tag = irop_get_tag(op);

  if (tag == IROP_TAG_STACKOFF)
    return 1;

  if (tag == IROP_TAG_IMM32 || tag == IROP_TAG_I64)
    return 0;

  if (tag == IROP_TAG_VREG)
    return 0;

  if (tag == IROP_TAG_SYMREF)
    return 0;

  return 0;
}

/* A source operand that reads memory other than the function's own frame. */
static int reads_outside_frame(IROperand op)
{
  return op.is_lval && !irop_is_llocal(op) && irop_get_tag(op) != IROP_TAG_STACKOFF;
}

TCCFuncPurity tcc_ir_infer_func_purity(TCCIRState *ir, Sym *func_sym)
{
  if (!ir || !func_sym)
    return TCC_FUNC_PURITY_IMPURE;
  /* A weak body may be replaced by one with other effects. */
  if (func_sym->a.weak)
    return TCC_FUNC_PURITY_IMPURE;

  /* Its name only in the log: a spilled name is not read back for it. */

  int is_const = 1;

  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];

    if (ir_q_hazards(ir, q, IR_HZ_VOLATILE))
    {
      LOG_LICM("PURITY: Function '%s' is IMPURE: volatile access", get_tok_str(func_sym->v, NULL));
      return TCC_FUNC_PURITY_IMPURE;
    }
    /* A read folded into a non-LOAD operand (CMP/ADD ... DEREF) still depends on memory. */
    if ((irop_config[q->op].has_src1 && reads_outside_frame(tcc_ir_op_get_src1(ir, q))) ||
        (irop_config[q->op].has_src2 && reads_outside_frame(tcc_ir_op_get_src2(ir, q))))
      is_const = 0;

    switch (q->op)
    {
    case TCCIR_OP_STORE:
    case TCCIR_OP_STORE_INDEXED:
    case TCCIR_OP_STORE_POSTINC:
      {
        IROperand dest = tcc_ir_op_get_dest(ir, q);
        if (!is_stack_or_param_addr(ir, dest))
        {
          LOG_LICM("PURITY: Function '%s' is IMPURE: stores to non-stack memory", get_tok_str(func_sym->v, NULL));
          return TCC_FUNC_PURITY_IMPURE;
        }
      }
      break;

    case TCCIR_OP_LOAD:
    case TCCIR_OP_LOAD_INDEXED:
    case TCCIR_OP_LOAD_POSTINC:
      /* load from non-stack/param is still PURE, just not CONST */
      {
        IROperand src = tcc_ir_op_get_src1(ir, q);
        if (!is_stack_or_param_addr(ir, src))
        {
          is_const = 0;
        }
      }
      break;

    case TCCIR_OP_FUNCCALLVAL:
    case TCCIR_OP_FUNCCALLVOID:
      {
        Sym *callee = tcc_ir_op_src1_sym(ir, q);
        if (callee)
        {
          /* table and attributes, then the cache of compiled bodies (a lookup,
           * never a recursive inference) */
          int callee_purity = TCC_FUNC_PURITY_UNKNOWN;

          /* the tables describe the library, not a function of this unit */
          if (ir_opt_sym_is_library_helper(callee))
          {
            const char *callee_name = tok_name_tmp(callee->v); /* looked up at once */
            callee_purity = pure_table_lookup(callee_name);

            /* soft-float / 64-bit AEABI helpers compute from their arguments
             * alone, so a function is not made impure by calling one */
            if (callee_purity == TCC_FUNC_PURITY_UNKNOWN && tcc_ir_is_pure_aeabi(callee_name))
              callee_purity = TCC_FUNC_PURITY_CONST;
          }

          if (callee_purity == TCC_FUNC_PURITY_UNKNOWN)
          {
            int func_pure = callee->f.func_pure;
            int func_const = callee->f.func_const;
            if (callee->type.ref)
            {
              func_pure |= callee->type.ref->f.func_pure;
              func_const |= callee->type.ref->f.func_const;
            }
            if (func_const)
              callee_purity = TCC_FUNC_PURITY_CONST;
            else if (func_pure)
              callee_purity = TCC_FUNC_PURITY_PURE;
          }

          /* A same-TU callee already compiled has its own verdict cached.
           * Statics are generated callees first, so `size()` calling a
           * sentinel scan is PURE like the scan.  A callee still being
           * compiled (recursion) or not yet compiled has no entry and keeps
           * this function IMPURE. */
          if (callee_purity == TCC_FUNC_PURITY_UNKNOWN && !callee->a.weak &&
              !tcc_ir_opt_pass_disabled("purity:transitive"))
          {
            int cached = tcc_ir_lookup_func_purity(tcc_state, func_cache_token(callee));
            if (cached >= TCC_FUNC_PURITY_PURE)
              callee_purity = cached;
          }

          if (callee_purity == TCC_FUNC_PURITY_IMPURE || callee_purity == TCC_FUNC_PURITY_UNKNOWN)
          {
            LOG_LICM("PURITY: Function '%s' is IMPURE: calls impure function '%s'", get_tok_str(func_sym->v, NULL), get_tok_str(callee->v, NULL));
            return TCC_FUNC_PURITY_IMPURE;
          }
          if (callee_purity == TCC_FUNC_PURITY_PURE)
            is_const = 0;
        }
        else
        {
          LOG_LICM("PURITY: Function '%s' is IMPURE: indirect call", get_tok_str(func_sym->v, NULL));
          return TCC_FUNC_PURITY_IMPURE;
        }
      }
      break;

    case TCCIR_OP_INLINE_ASM:
    case TCCIR_OP_ASM_INPUT:
    case TCCIR_OP_ASM_OUTPUT:
    case TCCIR_OP_SET_CHAIN:
    case TCCIR_OP_INIT_CHAIN_SLOT:
    case TCCIR_OP_SETJMP:
    case TCCIR_OP_LONGJMP:
    case TCCIR_OP_NL_SETJMP:
    case TCCIR_OP_NL_LONGJMP:
    case TCCIR_OP_BUILTIN_APPLY_ARGS:
    case TCCIR_OP_BUILTIN_APPLY:
    case TCCIR_OP_BLOCK_COPY:
    case TCCIR_OP_VLA_SP_SAVE:
    case TCCIR_OP_VLA_SP_RESTORE:
    case TCCIR_OP_TRAP:
    case TCCIR_OP_IJUMP:
      LOG_LICM("PURITY: Function '%s' is IMPURE: opaque side-effecting op %d", get_tok_str(func_sym->v, NULL), q->op);
      return TCC_FUNC_PURITY_IMPURE;

    case TCCIR_OP_VLA_ALLOC:
      LOG_LICM("PURITY: Function '%s' is IMPURE: VLA allocation", get_tok_str(func_sym->v, NULL));
      return TCC_FUNC_PURITY_IMPURE;

    case TCCIR_OP_RETURN_ADDRESS:
      /* Same arguments, different call site, different result. */
      LOG_LICM("PURITY: Function '%s' is IMPURE: reads its return address", get_tok_str(func_sym->v, NULL));
      return TCC_FUNC_PURITY_IMPURE;

    default:
      break;
    }
  }

  TCCFuncPurity result = is_const ? TCC_FUNC_PURITY_CONST : TCC_FUNC_PURITY_PURE;
  LOG_LICM("PURITY: Function '%s' inferred as %s", get_tok_str(func_sym->v, NULL), result == TCC_FUNC_PURITY_CONST ? "CONST" : "PURE");
  return result;
}

int tcc_ir_get_func_purity(TCCIRState *ir, Sym *sym)
{
  if (!sym)
    return TCC_FUNC_PURITY_UNKNOWN;

  /* must mask VT_BTYPE: a bare `t & VT_FUNC` passes non-function types (VT_INT & VT_FUNC != 0) */
  if ((sym->type.t & VT_BTYPE) != VT_FUNC)
    return TCC_FUNC_PURITY_IMPURE;

  const char *func_name = tok_name_tmp(sym->v); /* no other name is read below */
  if (!func_name)
    return TCC_FUNC_PURITY_UNKNOWN;

  /* declarations carry pure/const on sym->type.ref->f, not sym->f: check both */
  int func_pure = sym->f.func_pure;
  int func_const = sym->f.func_const;
  int func_noreturn = sym->f.func_noreturn || sym_flag(sym, SYMF_NORETURN_FOUND);

  if (sym->type.ref)
  {
    func_pure |= sym->type.ref->f.func_pure;
    func_const |= sym->type.ref->f.func_const;
    func_noreturn |= sym->type.ref->f.func_noreturn;
  }

  LOG_LICM("Checking purity for function '%s': func_pure=%d, func_const=%d", func_name, func_pure, func_const);

  /* The name tables describe the library's functions.  A function of this unit
   * that shares a name (`static int log(int)` without <math.h>) is its own body. */
  int library = ir_opt_sym_is_library_helper(sym);
  if (library)
  {
    int table_purity = pure_table_lookup(func_name);
    if (table_purity != TCC_FUNC_PURITY_UNKNOWN)
    {
      LOG_LICM("Found '%s' in pure function table with purity=%d", func_name, table_purity);
      return table_purity;
    }
  }

  /* Soft-float / 64-bit AEABI helpers compute from their arguments alone: they
   * touch no memory, so they are CONST.  Without this the LICM/DCE purity query
   * classifies every `__aeabi_dmul` as IMPURE and a loop-invariant soft-float
   * expression is recomputed on every iteration. */
  if (library && tcc_ir_is_pure_aeabi(func_name))
  {
    LOG_LICM("Function '%s' is a pure AEABI helper (CONST)", func_name);
    return TCC_FUNC_PURITY_CONST;
  }

  /* noreturn functions exit or loop forever, never pure */
  if (func_noreturn)
  {
    return TCC_FUNC_PURITY_IMPURE;
  }

  if (func_const)
  {
    LOG_LICM("Function '%s' has func_const attribute", func_name);
    return TCC_FUNC_PURITY_CONST;
  }

  if (func_pure)
  {
    LOG_LICM("Function '%s' has func_pure attribute", func_name);
    return TCC_FUNC_PURITY_PURE;
  }

  /* inferred purity of same-TU functions */
  extern TCCState *tcc_state;
  if (tcc_state)
  {
    int cached = tcc_ir_lookup_func_purity(tcc_state, func_cache_token(sym));
    if (cached >= 0)
    {
      LOG_LICM("Found cached purity for '%s': %d", func_name, cached);
      return cached;
    }
  }

  LOG_LICM("Function '%s' is unknown, marking as IMPURE", func_name);
  return TCC_FUNC_PURITY_IMPURE;
}
