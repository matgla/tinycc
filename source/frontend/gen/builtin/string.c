/*
 *  TCC - Tiny C Compiler
 *
 *  Copyright (c) 2001-2004 Fabrice Bellard
 *  Copyright (c) 2025-2026 Mateusz Stadnik (modified for YasCC)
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

/* string.c -- Constant string-builtin folding and inline abs expansion.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

/* Try to extract a compile-time constant string from an SValue.
 * Returns the string pointer if the SValue refers to a constant string literal
 * in a data section, NULL otherwise. Sets *out_len to the string length. */
const char *try_get_constant_string(SValue *sv, int *out_len)
{
  ElfSym *esym;
  Section *sec;
  const char *str;
  const char *nul;
  addr_t offset;
  addr_t offset_in_sym;
  size_t remaining;

  /* Must be a constant symbol reference.  String literals and similar
   * symbol-backed references can still carry VT_LVAL before full decay. */
  if ((sv->r & (VT_VALMASK | VT_SYM | VT_LVAL)) != (VT_CONST | VT_SYM) &&
      (sv->r & (VT_VALMASK | VT_SYM | VT_LVAL)) != (VT_CONST | VT_SYM | VT_LVAL))
    return NULL;
  /* An lvalue is the bytes only when it is the character array itself; a
   * pointer lvalue is the pointer object, not the string it points to. */
  if ((sv->r & VT_LVAL) && !(sv->type.t & VT_ARRAY))
    return NULL;
  if (!sv->sym || sv->sym->a.tentative)
    return NULL; /* a tentative definition's bytes are not its value yet */

  esym = elfsym(sv->sym);
  if (!esym)
    return NULL;

  if (esym->st_shndx == SHN_UNDEF || esym->st_shndx >= (unsigned)tcc_state->nb_sections)
    return NULL;

  sec = tcc_state->sections[esym->st_shndx];
  if (!sec || !sec->data)
    return NULL;
  if (sec->sh_flags & SHF_WRITE)
    return NULL;

  if (esym->st_size == 0)
    return NULL;
  /* A function's bytes are code, and its value carries the Thumb bit. */
  if (ELFW(ST_TYPE)(esym->st_info) == STT_FUNC)
    return NULL;

  offset_in_sym = (addr_t)sv->c.i;
  if (offset_in_sym >= esym->st_size)
    return NULL;

  offset = esym->st_value + sv->c.i;
  if (offset >= sec->data_offset)
    return NULL;

  str = (const char *)(sec->data + offset);
  remaining = (size_t)(esym->st_size - offset_in_sym);
  /* nothing past what the section holds: a fitted section has no slack */
  if (remaining > sec->data_offset - offset)
    remaining = (size_t)(sec->data_offset - offset);
  /* a word a relocation fills in holds only its addend: not these bytes */
  if (sec->reloc)
  {
    ElfW_Rel *rel;
    for_each_elem(sec->reloc, 0, rel, ElfW_Rel)
    {
      if (rel->r_offset + PTR_SIZE > offset && rel->r_offset < offset + remaining)
        return NULL;
    }
  }
  nul = memchr(str, '\0', remaining);
  if (!nul)
    return NULL;
  if (out_len)
    *out_len = (int)(nul - str);
  return str;
}

static int is_zero_length_builtin_compare(SValue *sv)
{
  return ((sv->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST) && sv->c.i == 0;
}

static int try_get_constant_size_t(SValue *sv, size_t *out)
{
  if (!sv || !out)
    return 0;

  if ((sv->r & (VT_VALMASK | VT_LVAL | VT_SYM)) != VT_CONST)
    return 0;

  *out = (size_t)sv->c.i;
  return 1;
}

static int try_get_constant_uchar(SValue *sv, unsigned char *out)
{
  if (!sv || !out)
    return 0;

  if ((sv->r & (VT_VALMASK | VT_LVAL | VT_SYM)) != VT_CONST)
    return 0;

  *out = (unsigned char)sv->c.i;
  return 1;
}

static int fold_builtin_strcmp_result(const char *s1, const char *s2)
{
  while ((unsigned char)*s1 == (unsigned char)*s2)
  {
    if (*s1 == '\0')
      return 0;
    ++s1;
    ++s2;
  }

  return (int)(unsigned char)*s1 - (int)(unsigned char)*s2;
}

static int fold_builtin_strncmp_result(const char *s1, const char *s2, size_t n)
{
  if (n == 0)
    return 0;

  while (n-- > 0)
  {
    unsigned char c1 = (unsigned char)*s1++;
    unsigned char c2 = (unsigned char)*s2++;
    if (c1 != c2 || c1 == '\0')
      return (int)c1 - (int)c2;
  }

  return 0;
}

static int fold_builtin_memcmp_result(const char *s1, const char *s2, size_t n)
{
  size_t i;

  for (i = 0; i < n; ++i)
  {
    unsigned char c1 = (unsigned char)s1[i];
    unsigned char c2 = (unsigned char)s2[i];
    if (c1 != c2)
      return (int)c1 - (int)c2;
  }

  return 0;
}

static int fold_builtin_memchr_offset(const char *s, unsigned char c, size_t n, int *out_offset)
{
  size_t i;

  if (!out_offset)
    return 0;

  for (i = 0; i < n; ++i)
  {
    if ((unsigned char)s[i] == c)
    {
      *out_offset = (int)i;
      return 1;
    }
  }

  *out_offset = -1;
  return 1;
}

int get_builtin_abs_info(const char *func_name, int *is_unsigned)
{
  *is_unsigned = 0;

  if (strcmp(func_name, "abs") == 0 || strcmp(func_name, "labs") == 0 || strcmp(func_name, "llabs") == 0 ||
      strcmp(func_name, "imaxabs") == 0)
    return 1;

  if (strcmp(func_name, "uabs") == 0 || strcmp(func_name, "ulabs") == 0 || strcmp(func_name, "ullabs") == 0 ||
      strcmp(func_name, "umaxabs") == 0)
  {
    *is_unsigned = 1;
    return 1;
  }

  return 0;
}

/* `long` as the type parser spells it: an int on ILP32, a long long on LP64 */
#define BUILTIN_ABS_LONG (PTR_SIZE == 8 ? (VT_LLONG | VT_LONG) : (VT_INT | VT_LONG))
/* intmax_t: long on LP64 (the __INTMAX_TYPE__ predefine), long long on ILP32. */
#define BUILTIN_ABS_INTMAX (PTR_SIZE == 8 ? BUILTIN_ABS_LONG : VT_LLONG)

/* The parameter type the __builtin_*abs prototypes declare: the argument is
 * converted to it before the absolute value is computed, so the width, the
 * helper and the result type all follow the prototype, not the argument's own
 * type. Returns 0 for a token that is not one of the abs-family builtins. */
int get_builtin_abs_param_type(int builtin_tok, CType *type)
{
  memset(type, 0, sizeof(*type));
  switch (builtin_tok)
  {
  case TOK_builtin_abs:
  case TOK_builtin_uabs:
    type->t = VT_INT;
    return 1;
  case TOK_builtin_labs:
  case TOK_builtin_ulabs:
    type->t = BUILTIN_ABS_LONG;
    return 1;
  case TOK_builtin_llabs:
  case TOK_builtin_ullabs:
    type->t = VT_LLONG;
    return 1;
  case TOK_builtin_imaxabs:
  case TOK_builtin_umaxabs:
    type->t = BUILTIN_ABS_INTMAX;
    return 1;
  default:
    return 0;
  }
}

static int type_is_plain_int_match(const CType *t, int expected)
{
  if ((t->t & (VT_COMPLEX | VT_VECTOR | VT_ARRAY | VT_VLA)) || IS_BITINT(t->t) || IS_ENUM(t->t))
    return 0;
  return (t->t & (VT_BTYPE | VT_LONG | VT_UNSIGNED)) == expected;
}

int builtin_abs_decl_matches(Sym *func_sym, const char *func_name)
{
  int expected_ret_t;
  int expected_param_t;
  CType ret_type;
  Sym *func_ref;
  Sym *param;

  if (!func_sym || !func_sym->type.ref || !func_name)
    return 1;
  /* A static abs of this unit (legal without <stdlib.h>) is its own body. */
  if (func_sym->type.t & (VT_STATIC | VT_INLINE))
    return 0;
  if (func_sym->asm_label && strcmp(get_tok_str(func_sym->asm_label, NULL), func_name) != 0)
    return 0;

  if (strcmp(func_name, "abs") == 0)
  {
    expected_ret_t = VT_INT;
    expected_param_t = VT_INT;
  }
  else if (strcmp(func_name, "labs") == 0)
  {
    expected_ret_t = BUILTIN_ABS_LONG;
    expected_param_t = BUILTIN_ABS_LONG;
  }
  else if (strcmp(func_name, "llabs") == 0)
  {
    expected_ret_t = VT_LLONG;
    expected_param_t = VT_LLONG;
  }
  else if (strcmp(func_name, "imaxabs") == 0)
  {
    expected_ret_t = BUILTIN_ABS_INTMAX;
    expected_param_t = BUILTIN_ABS_INTMAX;
  }
  else if (strcmp(func_name, "uabs") == 0)
  {
    expected_ret_t = VT_INT | VT_UNSIGNED;
    expected_param_t = VT_INT;
  }
  else if (strcmp(func_name, "ulabs") == 0)
  {
    expected_ret_t = BUILTIN_ABS_LONG | VT_UNSIGNED;
    expected_param_t = BUILTIN_ABS_LONG;
  }
  else if (strcmp(func_name, "ullabs") == 0)
  {
    expected_ret_t = VT_LLONG | VT_UNSIGNED;
    expected_param_t = VT_LLONG;
  }
  else if (strcmp(func_name, "umaxabs") == 0)
  {
    expected_ret_t = BUILTIN_ABS_INTMAX | VT_UNSIGNED;
    expected_param_t = BUILTIN_ABS_INTMAX;
  }
  else
    return 0;

  func_ref = func_sym->type.ref;
  ret_type = func_ref->type;
  if (!type_is_plain_int_match(&ret_type, expected_ret_t))
    return 0;

  if (func_ref->f.func_type == FUNC_OLD)
    return 1;

  param = sym_first(func_ref);
  if (!param || param->next)
    return 0;

  return type_is_plain_int_match(&param->type, expected_param_t);
}

/* Try to inline a builtin integer absolute value function.
 * Returns 1 if inlined, 0 otherwise.
 * On success, the result is pushed onto the value stack.
 * Uses the branchless formula: sign = x >> (N-1); result = (x ^ sign) - sign
 */
void gen_inline_abs_from_vtop(int shift_amount, int is_unsigned)
{
  if ((vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
  {
    if (is_unsigned)
    {
      if (shift_amount == 63)
      {
        uint64_t ux = (uint64_t)(int64_t)vtop->c.i;
        vtop->c.i = ((int64_t)ux < 0) ? (uint64_t)(-(uint64_t)ux) : ux;
      }
      else
      {
        uint32_t ux = (uint32_t)vtop->c.i;
        vtop->c.i = ((int32_t)ux < 0) ? (uint32_t)(-(uint32_t)ux) : ux;
      }

      vtop->type.ref = NULL;
      /* Keep VT_LONG (and VT_BTYPE): the folded result must have the same
       * type as the non-folded one, e.g. unsigned long for __builtin_ulabs,
       * not unsigned int. */
      vtop->type.t = (vtop->type.t & (VT_BTYPE | VT_LONG)) | VT_UNSIGNED;
      return;
    }

    if (shift_amount == 63)
    {
      int64_t x = (int64_t)vtop->c.i;
      vtop->c.i = (x < 0) ? (uint64_t)(-x) : (uint64_t)x;
    }
    else
    {
      int32_t x = (int32_t)vtop->c.i;
      vtop->c.i = (x < 0) ? (int32_t)(-x) : x;
    }

    return;
  }

  if (shift_amount == 63)
  {
    /* The generic inline 64-bit bit-twiddling path is still unreliable for
     * runtime values on ARM.  Use a tiny runtime helper instead. */
    SValue param_num;
    SValue dest;
    const int call_id = tcc_state->ir ? tcc_state->ir->next_call_id++ : 0;

    vpush_helper_func(tok_alloc_const("__tcc_ullabsu"));
    vrott(2);

    /* A bit-field operand must arrive as a plain value: FUNCPARAMVAL would
     * otherwise hand the helper the raw storage unit.  Ordinary argument
     * passing casts the field away (gfunc_param_typed -> gen_cast -> gv);
     * do the same here. */
    if (vtop->type.t & VT_BITFIELD)
      gv(RC_INT);

    svalue_init(&param_num);
    param_num.vr = -1;
    param_num.r = VT_CONST;
    param_num.c.i = TCCIR_ENCODE_PARAM(call_id, 0);
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &vtop[0], &param_num, NULL);

    svalue_init(&dest);
    dest.type.t = VT_LLONG | (is_unsigned ? VT_UNSIGNED : 0);
    dest.type.ref = NULL;
    dest.r = 0;
    dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
    {
      SValue call_id_sv = tcc_ir_svalue_call_id_argc(call_id, 1);
      tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVAL, &vtop[-1], &call_id_sv, &dest);
    }

    vtop -= 2;
    vpushi(0);
    vtop->type.t = VT_LLONG | (is_unsigned ? VT_UNSIGNED : 0);
    vtop->type.ref = NULL;
    vtop->vr = dest.vr;
    vtop->r = REG_IRET;
    return;
  }

  if (is_unsigned)
  {
    SValue param_num;
    SValue dest;
    const int call_id = tcc_state->ir ? tcc_state->ir->next_call_id++ : 0;
    const char *helper_name;

    if (shift_amount == 63)
      helper_name = "__tcc_ullabsu";
    else if (vtop->type.t & VT_LONG)
      helper_name = "__tcc_ulabsu";
    else
      helper_name = "__tcc_uabsu";

    vpush_helper_func(tok_alloc_const(helper_name));
    vrott(2);

    /* Extract a bit-field operand the way the 64-bit branch above does, so
     * the helper receives a plain value and dest.type below (copied from
     * vtop->type) is not a bit-field type. */
    if (vtop->type.t & VT_BITFIELD)
      gv(RC_INT);

    svalue_init(&param_num);
    param_num.vr = -1;
    param_num.r = VT_CONST;
    param_num.c.i = TCCIR_ENCODE_PARAM(call_id, 0);
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &vtop[0], &param_num, NULL);

    svalue_init(&dest);
    dest.type = vtop->type;
    dest.type.ref = NULL;
    dest.type.t |= VT_UNSIGNED;
    dest.r = 0;
    dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
    {
      SValue call_id_sv = tcc_ir_svalue_call_id_argc(call_id, 1);
      tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVAL, &vtop[-1], &call_id_sv, &dest);
    }

    vtop -= 2;
    vpushi(0);
    vtop->type = dest.type;
    vtop->vr = dest.vr;
    vtop->r = REG_IRET;
    return;
  }

  /* Generate: sign = x >> (N-1) */
  vdup();               /* Stack: ... x x */
  vpushi(shift_amount); /* Stack: ... x x shift */
  gen_op(TOK_SAR);      /* Stack: ... x sign */

  /* Generate: result = (x ^ sign) - sign */
  vdup();      /* Stack: ... x sign sign */
  vrott(3);    /* Stack: ... sign x sign */
  gen_op('^'); /* Stack: ... sign (x^sign) */
  vswap();     /* Stack: ... (x^sign) sign */
  gen_op('-'); /* Stack: ... result */
}

int try_inline_builtin_call(const char *func_name, SValue *args, int nb_args)
{
  int shift_amount, is_unsigned;
  int bt;

  if (nb_args != 1)
    return 0;

  if (!get_builtin_abs_info(func_name, &is_unsigned))
    return 0;

  bt = args[0].type.t & VT_BTYPE;
  shift_amount = (bt == VT_LLONG) ? 63 : 31;

  /* Push the argument value */
  vpushv(&args[0]); /* Stack: ... func_ptr x */
  gen_inline_abs_from_vtop(shift_amount, is_unsigned);

  return 1;
}
int __attribute__((noinline)) unary_funcall_opt_string_builtins(int func_tok, const char *func_name,
                                                                       SValue *saved_args, int nb_real_args,
                                                                       int call_id, int ir_idx_before_first_param,
                                                                       int ir_idx_before_args, const CType *ret_type)
{
  int optimized = 0;
  int folded_result = 0;
  int can_fold_result = 0;
  int lhs_len = 0;
  int rhs_len = 0;
  const char *lhs_str = NULL;
  const char *rhs_str = NULL;
  size_t n_const = 0;

  const int id = resolve_str_builtin_id(func_tok, func_name);
  if (id == STRBI_UNKNOWN)
    return 0;

  /* --- Constant folding: try to evaluate at compile time --- */

  if (nb_real_args == 1 && id == STRBI_STRLEN)
  {
    lhs_str = try_get_constant_string(&saved_args[0], &lhs_len);
    if (lhs_str)
    {
      folded_result = lhs_len;
      can_fold_result = 1;
    }
  }

  if (nb_real_args == 2 && id == STRBI_STRCMP)
  {
    lhs_str = try_get_constant_string(&saved_args[0], &lhs_len);
    rhs_str = try_get_constant_string(&saved_args[1], &rhs_len);
    if (lhs_str && rhs_str)
    {
      folded_result = fold_builtin_strcmp_result(lhs_str, rhs_str);
      can_fold_result = 1;
    }
  }

  if (!can_fold_result && nb_real_args == 3 && id == STRBI_STRNCMP && !is_zero_length_builtin_compare(&saved_args[2]))
  {
    lhs_str = try_get_constant_string(&saved_args[0], &lhs_len);
    rhs_str = try_get_constant_string(&saved_args[1], &rhs_len);
    if (lhs_str && rhs_str && try_get_constant_size_t(&saved_args[2], &n_const))
    {
      folded_result = fold_builtin_strncmp_result(lhs_str, rhs_str, n_const);
      can_fold_result = 1;
    }
  }

  if (!can_fold_result && nb_real_args == 3 && id == STRBI_MEMCMP)
  {
    lhs_str = try_get_constant_string(&saved_args[0], &lhs_len);
    rhs_str = try_get_constant_string(&saved_args[1], &rhs_len);
    if (lhs_str && rhs_str && try_get_constant_size_t(&saved_args[2], &n_const) && n_const <= (size_t)lhs_len + 1 &&
        n_const <= (size_t)rhs_len + 1)
    {
      folded_result = fold_builtin_memcmp_result(lhs_str, rhs_str, n_const);
      can_fold_result = 1;
    }
  }

  if (!can_fold_result && nb_real_args == 3 && id == STRBI_MEMCMP_EQ)
  {
    if (try_get_constant_size_t(&saved_args[2], &n_const))
    {
      if (n_const == 0 || (is_null_pointer(&saved_args[0]) && is_null_pointer(&saved_args[1])))
      {
        folded_result = 0;
        can_fold_result = 1;
      }
      else
      {
        lhs_str = try_get_constant_string(&saved_args[0], &lhs_len);
        rhs_str = try_get_constant_string(&saved_args[1], &rhs_len);
        if (lhs_str && rhs_str && n_const <= (size_t)lhs_len + 1 && n_const <= (size_t)rhs_len + 1)
        {
          folded_result = fold_builtin_memcmp_result(lhs_str, rhs_str, n_const) != 0;
          can_fold_result = 1;
        }
      }
    }
  }

  if (!can_fold_result && nb_real_args == 3 && id == STRBI_MEMCMP && try_get_constant_size_t(&saved_args[2], &n_const))
  {
    if (n_const == 0)
    {
      folded_result = 0;
      can_fold_result = 1;
    }
    else if (n_const == 1)
    {
      CType rt = {VT_INT, NULL};
      optimized = redirect_call_to_tcc_helper(saved_args, 2, "__tcc_memcmp1", &rt, call_id, ir_idx_before_first_param,
                                              ir_idx_before_args);
    }
  }

  if (!can_fold_result && nb_real_args == 3 && is_zero_length_builtin_compare(&saved_args[2]))
  {
    if (id == STRBI_STRNCMP || id == STRBI_MEMCMP)
    {
      folded_result = 0;
      can_fold_result = 1;
    }
  }

  if (!can_fold_result && nb_real_args == 3 && id == STRBI_MEMCHR)
  {
    unsigned char needle = 0;
    int match_offset = -1;
    lhs_str = try_get_constant_string(&saved_args[0], &lhs_len);
    if (lhs_str && try_get_constant_uchar(&saved_args[1], &needle) &&
        try_get_constant_size_t(&saved_args[2], &n_const) && n_const <= (size_t)lhs_len + 1 &&
        fold_builtin_memchr_offset(lhs_str, needle, n_const, &match_offset))
    {
      nop_or_rollback_call_params(call_id, ir_idx_before_first_param, ir_idx_before_args);

      if (match_offset >= 0)
      {
        SValue match_sv = saved_args[0];
        match_sv.c.i += match_offset;
        vpushv(&match_sv);
      }
      else
        vpushi(0);
      /* the declared result, not the converted argument's (a pointer: an
       * implicit declaration's int would make an address an int) */
      vtop->type = (ret_type->t & VT_BTYPE) == VT_PTR ? *ret_type : saved_args[0].type;

      vtop[-1] = vtop[0];
      --vtop;
      optimized = 1;
    }
  }

  /* --- Redirect to __tcc_* helpers (non-foldable cases) --- */

  if (!can_fold_result && !optimized && nb_real_args == 3 && (id == STRBI_MEMMOVE || id == STRBI_BCOPY))
  {
    nop_or_rollback_call_params(call_id, ir_idx_before_first_param, ir_idx_before_args);

    {
      SValue param_num;
      const int new_call_id = tcc_state->ir->next_call_id++;

      svalue_init(&param_num);
      param_num.vr = -1;
      param_num.r = VT_CONST;

      if (id == STRBI_BCOPY)
      {
        param_num.c.i = TCCIR_ENCODE_PARAM(new_call_id, 0);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &saved_args[0], &param_num, NULL);

        param_num.c.i = TCCIR_ENCODE_PARAM(new_call_id, 1);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &saved_args[1], &param_num, NULL);

        param_num.c.i = TCCIR_ENCODE_PARAM(new_call_id, 2);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &saved_args[2], &param_num, NULL);

        vpush_typed_helper_func(tok_alloc_const("__tcc_bcopy"), &func_old_void_type);
        tcc_ir_lt_copy_call(tcc_state->ir, call_id, new_call_id);
        {
          SValue call_id_sv = tcc_ir_svalue_call_id_argc(new_call_id, 3);
          tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVOID, &vtop[0], &call_id_sv, NULL);
        }
        --vtop;
        vpushi(0);
        vtop->type.t = VT_VOID;
        vtop->type.ref = NULL;
        vtop->r = VT_CONST;
        vtop->vr = -1;
        vtop->c.i = 0;
      }
      else
      {
        SValue dest;

        param_num.c.i = TCCIR_ENCODE_PARAM(new_call_id, 0);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &saved_args[0], &param_num, NULL);

        param_num.c.i = TCCIR_ENCODE_PARAM(new_call_id, 1);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &saved_args[1], &param_num, NULL);

        param_num.c.i = TCCIR_ENCODE_PARAM(new_call_id, 2);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &saved_args[2], &param_num, NULL);

        vpush_typed_helper_func(tok_alloc_const("__tcc_memmove"), &func_old_void_pointer_type);
        tcc_ir_lt_copy_call(tcc_state->ir, call_id, new_call_id);

        svalue_init(&dest);
        dest.type = *ret_type;
        dest.r = 0;
        dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
        {
          SValue call_id_sv = tcc_ir_svalue_call_id_argc(new_call_id, 3);
          tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVAL, &vtop[0], &call_id_sv, &dest);
        }

        --vtop;
        vpushi(0);
        vtop->type = dest.type;
        vtop->vr = dest.vr;
        vtop->r = REG_IRET;
      }

      vtop[-1] = vtop[0];
      --vtop;
      optimized = 1;
    }
  }

  /* Simple redirects: NOP old call, emit __tcc_* replacement.  The value
   * keeps the declared result type: in C strchr gives `char *` whatever its
   * argument, and in yasc the result's qualifiers (`view maybe`) stay. */
  if (!can_fold_result && !optimized)
  {
    const char *helper = NULL;
    int nargs = 0;
    CType result_type = *ret_type;

    switch (id)
    {
    case STRBI_STRCMP:
      if (nb_real_args == 2)
      {
        helper = "__tcc_strcmp";
        nargs = 2;
        result_type.t = VT_INT;
        result_type.ref = NULL;
      }
      break;
    case STRBI_STRCPY:
      if (nb_real_args == 2)
      {
        helper = "__tcc_strcpy";
        nargs = 2;
      }
      break;
    case STRBI_STPCPY:
      if (nb_real_args == 2)
      {
        helper = "__tcc_stpcpy";
        nargs = 2;
      }
      break;
    case STRBI_STRLEN:
      if (nb_real_args == 1)
      {
        helper = "__tcc_strlen";
        nargs = 1;
      }
      break;
    case STRBI_STRNLEN:
      if (nb_real_args == 2)
      {
        helper = "__tcc_strnlen";
        nargs = 2;
      }
      break;
    case STRBI_STRPBRK:
      if (nb_real_args == 2)
      {
        helper = "__tcc_strpbrk";
        nargs = 2;
      }
      break;
    case STRBI_STRRCHR:
    case STRBI_RINDEX:
      if (nb_real_args == 2)
      {
        helper = "__tcc_strrchr";
        nargs = 2;
      }
      break;
    case STRBI_STRSTR:
      if (nb_real_args == 2)
      {
        helper = "__tcc_strstr";
        nargs = 2;
      }
      break;
    case STRBI_STRCSPN:
      if (nb_real_args == 2)
      {
        helper = "__tcc_strcspn";
        nargs = 2;
      }
      break;
    case STRBI_STRNCPY:
      if (nb_real_args == 3)
      {
        helper = "__tcc_strncpy";
        nargs = 3;
      }
      break;
    case STRBI_STRNCAT:
      if (nb_real_args == 3)
      {
        helper = "__tcc_strncat";
        nargs = 3;
      }
      break;
    case STRBI_STRNCMP:
      if (nb_real_args == 3)
      {
        helper = "__tcc_strncmp";
        nargs = 3;
        result_type.t = VT_INT;
        result_type.ref = NULL;
      }
      break;
    case STRBI_STRCHR:
    case STRBI_INDEX:
      if (nb_real_args == 2)
      {
        helper = "__tcc_strchr";
        nargs = 2;
      }
      break;
    default:
      break;
    }

    if (helper)
      optimized = redirect_call_to_tcc_helper(saved_args, nargs, helper, &result_type, call_id,
                                              ir_idx_before_first_param, ir_idx_before_args);
  }

  /* --- Emit folded constant --- */

  if (can_fold_result)
  {
    nop_or_rollback_call_params(call_id, ir_idx_before_first_param, ir_idx_before_args);
    vpushi(folded_result);
    if (is_integer_btype(ret_type->t & VT_BTYPE))
      vtop->type.t = ret_type->t & (VT_BTYPE | VT_UNSIGNED | VT_LONG);
    vtop[-1] = vtop[0];
    --vtop;
    optimized = 1;
  }
  return optimized;
}
