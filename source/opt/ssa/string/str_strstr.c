/*
 *  TCC SSA opt - strstr / strpbrk constant substring/char-set fold handlers
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

#include "ir.h"
#include "ssa_opt.h"
#include "opt_utils.h"
#include "str_handlers.h"
#include <string.h>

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

static int search2_fold(StrFoldCtx *c, int (*off_fn)(const char *, const char *))
{
  IROperand sym;
  int off;

  if (!search2_eval(c, off_fn, &sym, &off))
    return 0;
  return strfold_finish_sym_or_null(c, sym, off);
}

static int strstr_can_fold(const StrFoldCtx *c)
{
  IROperand sym;
  int off;
  return search2_eval(c, strstr_off, &sym, &off);
}

static int strstr_fold(StrFoldCtx *c)
{
  return search2_fold(c, strstr_off);
}

static int strpbrk_can_fold(const StrFoldCtx *c)
{
  IROperand sym;
  int off;
  return search2_eval(c, strpbrk_off, &sym, &off);
}

static int strpbrk_fold(StrFoldCtx *c)
{
  return search2_fold(c, strpbrk_off);
}

const StrFoldHandler tcc_strfold_strstr = {
    STRBI_STRSTR,
    "strstr",
    strstr_can_fold,
    strstr_fold,
};

const StrFoldHandler tcc_strfold_strpbrk = {
    STRBI_STRPBRK,
    "strpbrk",
    strpbrk_can_fold,
    strpbrk_fold,
};
