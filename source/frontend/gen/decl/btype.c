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

/* btype.c -- Declaration-specifier (base type) parsing.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

static void sym_to_attr(AttributeDef *ad, Sym *s)
{
  merge_symattr(&ad->a, &s->a);
  merge_funcattr(&ad->f, &s->f);
}

/* A type name in typeof or _Atomic() declares as its typedef would: a
   declarator deriving from it leaves the alignment behind. */
static void type_name_align(AttributeDef *ad, int aligned)
{
  if (aligned > ad->typedef_aligned)
    ad->typedef_aligned = aligned;
}

/* Add type qualifiers to a type. If the type is an array then the qualifiers
   are added to the element type, copied because it could be a typedef. */
/* Qualify `type`; for an array type that means its (innermost) element type,
 * as C 6.7.3p9 says, on fresh copies of the array type syms so the shared
 * typedef or struct-member type is left alone. */
void parse_btype_qualify(CType *type, int qualifiers)
{
  while (type->t & VT_ARRAY)
  {
    type->ref = sym_push(SYM_FIELD, &type->ref->type, 0, type->ref->c);
    type = &type->ref->type;
  }
  type->t |= qualifiers;
}

/* Where a type is read but no initializer follows -- a parameter, a member,
   a type name -- an `auto` that would take the initializer's type is an
   error, and so is `_Thread_local`. */
void btype_no_auto(AttributeDef *ad)
{
  /* nor does a thread have a parameter, a member or a type name of its own */
  if (ad->thread_storage)
    tcc_error("'_Thread_local' is for an object with static storage");
  /* yasc `alias T f(auto a, auto *p) = ...`: a parameter of any type, the
     target's to check (decl/module.c) */
  if (ad->auto_tok == TOK_AUTO && yasc_alias_params && func_param_decl_depth == 1)
  {
    ad->auto_tok = 0;
    yasc_alias_generic = 1;
    return;
  }
  if (ad->auto_tok)
    tcc_error("'%s' takes the type of an initializer: it cannot be used here", get_tok_str(ad->auto_tok, NULL));
}

/* The three specifiers below that parse a whole type of their own keep the
   type's AttributeDef and CType in their own frame, not in
   parse_btype_body's: parse_btype_body is on the struct-nesting recursion
   (a member's base type may be a struct with members of its own, thousands
   deep), and one frame must not carry a type parser's buffers
   (docs/bugs/struct-nesting-overflows-stack.md). */

/* `_Alignas(...)`: returns the alignment, as exact_log2p1's argument. */
static __attribute__((noinline)) int btype_alignas(void)
{
  int n;
  CType type1;
  AttributeDef ad1;
  next();
  skip('(');
  memset(&ad1, 0, sizeof(AttributeDef));
  if (parse_btype(&type1, &ad1, 0))
  {
    type_decl(&type1, &ad1, &n, TYPE_ABSTRACT);
    if (ad1.a.aligned)
      n = 1 << (ad1.a.aligned - 1);
    else
      type_size(&type1, &n);
  }
  else
  {
    n = expr_const();
    if (n < 0 || (n & (n - 1)) != 0)
      tcc_error("alignment must be a positive power of two");
  }
  skip(')');
  return exact_log2p1(n);
}

/* yasc `[]T` / `[:0]T`: a slice, the declarator wraps it (type_decl).
   Returns 0 when the '[' was not a slice after all ('[' pushed back: the
   caller ends the type at it). */
static __attribute__((noinline)) int btype_yasc_slice(AttributeDef *ad, CType *type, int *t, int *typespec_found,
                                                      int *st, int *bt)
{
  AttributeDef ad1;
  CType type1;
  int sentinel = 0;
  next();
  if (tok == ':')
  {
    next();
    if (tok != TOK_CINT || tokc.i != 0)
      expect("0: [:0]T is a slice ending in a zero");
    next();
    sentinel = 1;
    if (tok != ']')
      expect("']' of [:0]");
  }
  if (tok != ']')
  {
    unget_tok('[');
    return 0;
  }
  next();
  if (!parse_btype(&type1, &ad1, 0))
    expect("a slice's element type after []");
  if (type1.t & VT_STORAGE)
    tcc_error("a storage class after []");
  if (ad1.yasc & YASC_ERRUNION)
    tcc_error("[]!T: a slice of error unions is not supported (an element is read without try or catch)");
  if (ad1.yslice) /* `[][]T`: the inner one now */
    yasc_slice_wrap(&type1, ad1.yslice - 1, ad1.yslice_quals);
  ad->yslice = 1 + sentinel;
  ad->yslice_quals = *t & (VT_CONSTANT | VT_VOLATILE);
  type->t = type1.t | (*t & VT_STORAGE); /* the declaration's, written before the [] */
  type->ref = type1.ref;
  *t = type->t;
  *typespec_found = 1;
  *st = *bt = -2;
  return 1;
}

/* yasc `!T`: an error union, the declarator wraps it (type_decl). Returns 0
   when no type followed the '!' ('!' pushed back: the caller ends the type
   at it). */
static __attribute__((noinline)) int btype_yasc_errunion(AttributeDef *ad, CType *type, int *t, int *typespec_found,
                                                         int *st, int *bt)
{
  AttributeDef ad1;
  CType type1;
  next();
  if (!parse_btype(&type1, &ad1, 0))
  {
    unget_tok('!');
    return 0;
  }
  if (type1.t & VT_STORAGE)
    tcc_error("a storage class after '!'");
  if (ad1.yslice) /* `![]T`: the payload is the slice, which no union holds */
    yasc_slice_wrap(&type1, ad1.yslice - 1, ad1.yslice_quals);
  ad->yasc |= YASC_ERRUNION;
  /* `!void takes(p) f(...)`: read with the payload's type */
  if (ad1.ytakes)
    ad->ytakes = ad1.ytakes, ad->ytakes_ok = ad1.ytakes_ok;
  /* the storage class before the '!' stays: `static !int f(void)` */
  type->t = type1.t | (*t & VT_STORAGE);
  type->ref = type1.ref;
  *t = type->t;
  *typespec_found = 1;
  *st = *bt = -2;
  return 1;
}

/* return 0 if no type declaration. otherwise, return the basic type
   and skip it.
 */
static int parse_btype_body(CType *type, AttributeDef *ad, int ignore_label)
{
  int t, u, bt, st, type_found, typespec_found, signed_written, g, n;
  int sign_written;
  Sym *s;
  CType type1;

  /* decl()'s file-scope specifiers (yasc `alias`): not those nested in them */
  const int alias_ok = yasc_alias_scope;
  yasc_alias_scope = 0;
  memset(ad, 0, sizeof(AttributeDef));
  yasc_capi_attr_forget(ad);
  type_found = 0;
  typespec_found = 0;
  signed_written = 0;
  sign_written = 0;
  t = VT_INT;
  bt = st = -1;
  type->ref = NULL;

  while (1)
  {
    /* yasc `alias complex = _Complex;`: the word reads as its keyword (not
       the name an alias declaration is declaring) */
    if (yasc_nb_tok_aliases && tok >= TOK_UIDENT && !(ad->yasc_alias && !typespec_found))
    {
      const int w = yasc_word_alias_target(tok);
      if (w)
        tok = w;
    }
    switch (tok)
    {
    case TOK_EXTENSION:
      /* currently, we really ignore extension */
      next();
      continue;

      /* basic types */
    case TOK_CHAR:
      u = VT_BYTE;
      /* A mode(QI) written before the `char` marked VT_DEFSIGN below; a plain
         `char` takes the target's char signedness, so drop that mark unless
         `signed`/`unsigned` was written explicitly. */
      if (!sign_written)
        t &= ~VT_DEFSIGN;
    basic_type:
      next();
    basic_type1:
      if (u == VT_SHORT || u == VT_LONG)
      {
        if (st != -1 || (bt != -1 && bt != VT_INT))
        tmbt:
          tcc_error("too many basic types");
        st = u;
      }
      else
      {
        if (bt != -1 || (st != -1 && u != VT_INT))
          goto tmbt;
        bt = u;
      }
      if (u != VT_INT)
        t = (t & ~(VT_BTYPE | VT_LONG)) | u;
      if (u & VT_ARRAY)
      {
        /* A qualifier written before the type (`const __typeof__(int[3])`,
           a `_Atomic(...)` of an array) was merged onto the array type
           word above; C 6.7.3p9 puts it on the element instead. */
        int quals = t & (VT_CONSTANT | VT_VOLATILE);
        if (quals)
        {
          t &= ~quals;
          type->t = t;
          parse_btype_qualify(type, quals);
          t = type->t;
        }
      }
      typespec_found = 1;
      break;
    case TOK_VOID:
      u = VT_VOID;
      goto basic_type;
    case TOK_SHORT:
      u = VT_SHORT;
      goto basic_type;
    case TOK_INT:
      u = VT_INT;
      goto basic_type;
    case TOK_ALIGNAS:
      /* C11 6.7.5p6: with several alignment specifiers the strictest applies,
         and _Alignas(0) has no effect (exact_log2p1(0) == 0). */
      {
        int a = btype_alignas();
        if (a > ad->a.aligned)
          ad->a.aligned = a;
      }
      continue;
    case TOK_LONG:
      if ((t & VT_BTYPE) == VT_DOUBLE)
      {
        t = (t & ~(VT_BTYPE | VT_LONG)) | VT_LDOUBLE;
      }
      else if ((t & (VT_BTYPE | VT_LONG)) == VT_LONG)
      {
        t = (t & ~(VT_BTYPE | VT_LONG)) | VT_LLONG;
      }
      else
      {
        u = VT_LONG;
        goto basic_type;
      }
      next();
      break;
#ifdef TCC_TARGET_ARM64
    case TOK_UINT128:
      /* GCC's __uint128_t appears in some Linux header files. Make it a
         synonym for long double to get the size and alignment right. */
      u = VT_LDOUBLE;
      goto basic_type;
#endif
    case TOK_BOOL:
      u = VT_BOOL;
      goto basic_type;
    case TOK_BITINT:
    {
      /* C23 _BitInt(N): a bit-precise integer. Its type keeps as its basic
         type the smallest standard integer type holding N bits -- that is what
         gives it its size and alignment, and what the existing 32/64-bit IR
         paths work on -- and records N in the field a bit-field's width uses
         (tcc.h).  docs/bugs/bitint-up-to-64.md. */
      int nb;
      next();
      if (tok != '(')
        tcc_error("'(' expected after '_BitInt'");
      next();
      nb = expr_const();
      if (tok != ')')
        tcc_error("')' expected after the '_BitInt' width");
      next();
      if (nb < 1 || nb > TCC_BITINT_MAXWIDTH)
        tcc_error("_BitInt width must be 1 to %d", TCC_BITINT_MAXWIDTH);
      if (bt != -1 || st != -1)
        tcc_error("too many basic types");
      u = bitint_type(nb, t & VT_UNSIGNED) & (VT_BTYPE | VT_LONG);
      bt = u;
      st = VT_INT; /* the width is the whole size: `_BitInt(32) short` is an error */
      /* the width is recorded here; the container is chosen at the_end, where
         the signedness is final: `unsigned` may come after the width */
      t = (t & ~(VT_BTYPE | VT_LONG)) | bitint_type(nb, t & VT_UNSIGNED);
      typespec_found = 1;
      break;
    }
    case TOK_COMPLEX:
    case TOK_COMPLEX_GCC:
    case TOK_COMPLEX_GCC2:
      /* DONE: Phase 1 - Mark that we saw _Complex, will combine with float/double */
      if (t & VT_COMPLEX)
        tcc_error("duplicate _Complex specifier");
      t |= VT_COMPLEX;
      typespec_found = 1;
      next();
      break;
    case TOK_DECIMAL32:
      tcc_warning_c(warn_all)("_Decimal32 is approximated by binary float");
      u = VT_FLOAT;
      goto basic_type;
    case TOK_DECIMAL64:
      tcc_warning_c(warn_all)("_Decimal64 is approximated by binary double");
      u = VT_DOUBLE;
      goto basic_type;
    case TOK_DECIMAL128:
      tcc_warning_c(warn_all)("_Decimal128 is approximated by binary long double");
      u = VT_LDOUBLE;
      goto basic_type;
    case TOK_FLOAT:
      u = VT_FLOAT;
      goto basic_type;
    case TOK_DOUBLE:
      if ((t & (VT_BTYPE | VT_LONG)) == VT_LONG)
      {
        if (bt != -1) /* `long int double`, `int long double` */
          tcc_error("too many basic types");
        bt = VT_DOUBLE; /* `long double int` then fails the check on `int` */
        t = (t & ~(VT_BTYPE | VT_LONG)) | VT_LDOUBLE;
      }
      else
      {
        u = VT_DOUBLE;
        goto basic_type;
      }
      next();
      break;
    case TOK_FLOAT16:
    case TOK_FP16:
      /* IEEE 754 binary16: a storage type.  Arithmetic on it converts (see
         combine_types() and gen_cvt_half_runtime()), as gcc's does. */
      u = VT_HALF;
      goto basic_type;
    case TOK_BF16:
      /* bfloat16, the top 16 bits of a float: the same storage-only scheme
         (combine_types(), gen_cvt_bf16_runtime()) */
      u = VT_BF16;
      goto basic_type;
    case TOK_FLOAT32:
      /* C23 Annex X: _Float32 is binary32, the same format as float on Arm */
      u = VT_FLOAT;
      goto float_n;
    case TOK_FLOAT64:
    case TOK_FLOAT32X:
      /* C23 Annex X: _Float64 and _Float32x are binary64, the same format
         as double on Arm (gcc arm-none-eabi has no separate _Float32x) */
      u = VT_DOUBLE;
    float_n:
      /* glibc's <bits/floatn-common.h> takes tcc (no __GNUC__ on Linux) for a
         compiler older than GCC 7 and gives it `typedef float _Float32;`,
         `typedef double _Float64;`, `typedef double _Float32x;`.  Such a
         typedef, of the very type the keyword denotes and with nothing after
         it, declares nothing: decl() skips it (floatn_retypedef) */
      if ((t & VT_TYPEDEF) && bt == u && st == -1 && !(t & (VT_UNSIGNED | VT_DEFSIGN)))
      {
        next();
        if (tok != ';')
          goto tmbt;
        floatn_retypedef = 1;
        goto the_end;
      }
      goto basic_type;
    case TOK_ENUM:
      struct_decl(&type1, VT_ENUM);
    basic_type2:
      u = type1.t;
      type->ref = type1.ref;
      goto basic_type1;
    case TOK_STRUCT:
      yasc_sbind_pending = 0;
      struct_decl(&type1, VT_STRUCT);
      if (yasc_sbind_pending)
      {
        if (!yasc_struct_params(type1.ref))
          tcc_error("borrows(...): 'struct %s' does not borrow", get_tok_str(type1.ref->v & ~SYM_STRUCT, NULL));
        ad->sbind_set = 1;
        ad->sbind_static = yasc_sbind_static;
        ad->sbind_nb = yasc_sbind_nb;
        memcpy(ad->sbind_names, yasc_sbind_names, yasc_sbind_nb * sizeof(int));
        yasc_sbind_pending = 0;
      }
      goto basic_type2;
    case TOK_UNION:
      struct_decl(&type1, VT_UNION);
      goto basic_type2;

      /* type modifiers */
    case TOK__Atomic:
      next();
      type->t = t;
      parse_btype_qualify(type, VT_ATOMIC);
      t = type->t;
      if (tok == '(')
      {
        type_name_align(ad, parse_expr_type(&type1));
        /* remove all storage modifiers except typedef */
        type1.t &= ~(VT_STORAGE & ~VT_TYPEDEF);
        if (type1.ref)
          sym_to_attr(ad, type1.ref);
        goto basic_type2;
      }
      break;
    case TOK_constexpr:
      /* before C23 an identifier: behind a type, or once declared; else C23's
         word as an extension */
      if (!tcc_state->yasc && (typespec_found || sym_find(TOK_constexpr)))
        goto name;
      /* yasc `constexpr` (kept as its own token in yasc mode, tccpp.c): this
         declaration is a compile-time constant — no storage, and its name
         becomes a macro (decl.c). The type must be arithmetic: checked where
         the initializer is folded. */
      /* no const of its own: it has no storage to write, and on a pointer
         the base type's const would be the pointee's (`constexpr void *X`
         is no `const void *`) */
      ad->yasc_constexpr = 1;
      yasc_constexpr_name = tcc_state->yasc; /* the name, already a constexpr's macro, is read as it is */
      next();
      break;
    case TOK_CONST1:
    case TOK_CONST2:
    case TOK_CONST3:
      type->t = t;
      parse_btype_qualify(type, VT_CONSTANT);
      t = type->t;
      /* -Wredundant-const: written, not a typedef's; where */
      yasc_btype_consts++;
      if (tcc_state->yasc && func_param_decl_depth)
        yasc_btype_const_line = file ? file->line_num : 0, yasc_btype_const_col = tcc_stack_usage_name_column(tok);
      next();
      /* yasc `const?`: the caller's const (YASC_PARAM_QCONST), a parameter's */
      if (tok == '?' && tcc_state->yasc && !pp_in_c())
      {
        if (func_param_decl_depth != 1)
          tcc_error("'const?' (the caller's const) is a parameter's: in a function's parameter list");
        ad->yasc_qconst = 1;
        yasc_btype_consts--; /* not a const written for its own sake */
        next();
      }
      break;
    case TOK_VOLATILE1:
    case TOK_VOLATILE2:
    case TOK_VOLATILE3:
      type->t = t;
      parse_btype_qualify(type, VT_VOLATILE);
      t = type->t;
      next();
      break;
    case TOK_SIGNED1:
    case TOK_SIGNED2:
    case TOK_SIGNED3:
      if (t & VT_UNSIGNED)
        tcc_error("signed and unsigned modifier");
      signed_written = 1;
      sign_written = 1;
      t |= VT_DEFSIGN;
      next();
      typespec_found = 1;
      break;
    case TOK_RODATA_REL:
      tcc_error("'__rodata_relative' qualifies a pointer: write it after the '*'");
      break;
    case TOK_AUTO:
      /* C23: with no type specifier, the type of the initializer; with one
         (and before C23) the storage class, which changes nothing */
      if (tcc_state->cversion > 201710 || tcc_state->yasc)
        ad->auto_tok = TOK_AUTO;
      ad->auto_storage = 1;
      next();
      break;
    case TOK_AUTO_TYPE:
      ad->auto_tok = TOK_AUTO_TYPE;
      next();
      break;
    case TOK_REGISTER:
    case TOK_RESTRICT1:
    case TOK_RESTRICT2:
    case TOK_RESTRICT3:
      next();
      break;
    case TOK_UNSIGNED:
      if (signed_written)
        tcc_error("signed and unsigned modifier");
      sign_written = 1;
      t |= VT_DEFSIGN | VT_UNSIGNED;
      next();
      typespec_found = 1;
      break;

      /* storage */
    case TOK_EXTERN:
      g = VT_EXTERN;
      goto storage;
    case TOK_STATIC:
      g = VT_STATIC;
      /* where it was written, for -Wredundant-static (a macro's says nothing) */
      ad->static_line = macro_ptr || !file ? 0 : file->line_num;
      goto storage;
    case TOK_TYPEDEF:
      g = VT_TYPEDEF;
      goto storage;
    storage:
      if (t & (VT_EXTERN | VT_STATIC | VT_TYPEDEF) & ~g)
        tcc_error("multiple storage classes");
      t |= g;
      next();
      break;
    case TOK_INLINE1:
    case TOK_INLINE2:
    case TOK_INLINE3:
      t |= VT_INLINE;
      next();
      break;
    case TOK_NORETURN3:
      next();
      ad->f.func_noreturn = 1;
      break;
      /* GNUC attribute */
    case TOK_ATTRIBUTE1:
    case TOK_ATTRIBUTE2:
      parse_attribute(ad); /* mode() is applied at the_end */
      continue;
    case '[':
      /* C23 [[ ... ]] standard attribute */
      if (parse_c23_attribute(ad))
        continue;
      if (typespec_found)
        goto the_end;
      /* yasc: `[]T`, `[:0]T`, a slice; the declarator wraps it (type_decl).
         `[[` is a C23 attribute, anything else after '[' not a type */
      if (tcc_state->yasc && tok == '[')
      {
        if (!btype_yasc_slice(ad, type, &t, &typespec_found, &st, &bt))
          goto the_end;
        break;
      }

      goto the_end;
      /* GNUC typeof */
    case TOK_TYPEOF1:
    case TOK_TYPEOF2:
    case TOK_TYPEOF3:
      next();
      type_name_align(ad, parse_expr_type(&type1));
      /* remove all storage modifiers except typedef */
      type1.t &= ~(VT_STORAGE & ~VT_TYPEDEF);
      if ((type1.t & VT_BTYPE) == VT_FUNC && type1.ref)
        type1.ref->a.proto_own = 0; /* another declaration may take this function's type now */
      if (type1.ref)
        sym_to_attr(ad, type1.ref);
      goto basic_type2;
    case '@':
      /* yasc declaration words spelled with @: @unimplemented("why"),
         @deprecated("msg") and @noreturn, sugar for the checked attributes
         of those names (@noreturn is _Noreturn).
         In C they stay __attribute__ ((yasc_unimplemented ("..."))). */
      if (tcc_state->yasc && !pp_in_c())
      {
        const char *name;
        next();
        name = tok >= TOK_IDENT ? get_tok_str(tok, NULL) : NULL;
        if (name && !strcmp(name, "unimplemented"))
        {
          next();
          ad->attr_unimplemented = 1;
          if (tok == '(')
          {
            int m;
            next();
            m = tok_alloc_const(parse_mult_str("string literal")->data);
            if (m)
              ad->attr_unimplemented_msg = m;
            skip(')');
          }
          break;
        }
        /* @discard before the type: the result may be dropped (printf's
           count); @discard( is the expression, put back for it below */
        if (name && !strcmp(name, "discard"))
        {
          int w = tok;
          next();
          if (tok != '(')
          {
            ad->attr_discardable = 1;
            break;
          }
          unget_tok(w);
          unget_tok('@');
          goto the_end;
        }
        /* @noreturn: _Noreturn spelled as a yasc word */
        if (name && !strcmp(name, "noreturn"))
        {
          next();
          ad->f.func_noreturn = 1;
          break;
        }
        if (name && !strcmp(name, "deprecated"))
        {
          next();
          ad->attr_deprecated = 1;
          if (tok == '(')
          {
            int m;
            next();
            m = tok_alloc_const(parse_mult_str("string literal")->data);
            if (m)
              ad->attr_deprecated_msg = m;
            skip(')');
          }
          break;
        }
        /* @min, @max, @bswap, @src, @assert and @discard are expressions: put '@' back (the
           word is already pushed after it) and end the type: a statement's
           expression path (builtin/misc.c's unary_at_builtin) takes them.
           Going back to the loop would see '@' again and never stop. */
        if (!name || !strcmp(name, "min") || !strcmp(name, "max") || !strcmp(name, "src") || !strcmp(name, "discard") ||
            !strcmp(name, "bswap") || !strcmp(name, "assert"))
        {
          unget_tok('@');
          goto the_end;
        }
        tcc_error("expected a declaration word after '@' (there are @unimplemented, @deprecated, @noreturn and @discard)");
      }
      else
      {
        /* C: '@' is no declaration word.  End the type with it still in front
           so block()'s expression path takes it: primary's unary_at_builtin is
           not dialect-gated, so @min, @max, @src and @discard parse there (or
           an unknown one is said).  Breaking instead would re-read '@' here and
           never stop. */
        goto the_end;
      }
      break;
    case TOK_THREAD_LOCAL:
#ifdef TARGETOS_YasOS
      /* a process has one thread: its static storage is the thread's */
      ad->thread_storage = 1;
      next();
      break;
#else
      tcc_error("_Thread_local is not implemented");
#endif
    default:
    name:
      if (tok_is_ident(tok, "__thread", 8))
      {
#ifdef TARGETOS_YasOS
        ad->thread_storage = 1;
#endif
        next();
        break;
      }

      /* yasc `!void takes(item) push(...)`: takes(NAME) after a result's type
         that has no '*' to carry it (`T *@(owned, takes(p))` does).  A name
         in the parentheses, not a type: `int takes(int v)` declares a function
         called takes. */
      if (tcc_state->yasc && tok == TOK_takes && typespec_found && func_param_decl_depth == 0 && !pp_in_c())
      {
        next();
        if (tok == '(')
        {
          next();
          if (tok >= TOK_UIDENT && !(sym_find(tok) && (sym_find(tok)->type.t & VT_TYPEDEF)))
          {
            if (ad->ytakes)
              tcc_error("takes(...) is written once");
            ad->ytakes = tok;
            next();
            /* `takes(p, ok: 0)` / `takes(p, ok: >= 0)`: an int status says it */
            if (tok == ',')
            {
              next();
              if (!tok_is_ident(tok, "ok", 2))
                expect("'ok:' and the status that means p was taken (0, or >= 0)");
              next();
              skip(':');
              ad->ytakes_ok = 1;
              if (tok == TOK_GE)
                ad->ytakes_ok = 2, next();
              if (tok != TOK_CINT || tokc.i != 0)
                expect("0 (takes(p, ok: 0)) or >= 0 (takes(p, ok: >= 0))");
              next();
            }
            skip(')');
            break;
          }
          unget_tok('(');
        }
        unget_tok(TOK_takes);
        goto the_end;
      }

      /* yasc out / inout / drop: words only where a parameter's declaration
         starts, as `in`, or after its type before a handle's words (`int drop
         owned(close) fd`); names everywhere else (`out char *out`, `int drop;`).
         After the type, before a declarator, they are misplaced. */
      int pword = 0;
      if (tcc_state->yasc && tok >= TOK_out && tok <= TOK_drop && func_param_decl_depth > 0 && !pp_in_c())
      {
        pword = !typespec_found;
        if (typespec_found)
        {
          n = tok;
          next();
          pword = tok >= TOK_owned && tok <= TOK_drop;
          if (!pword && (tok == '*' || tok >= TOK_UIDENT))
            tcc_error("'%s' qualifies the object: write it before the type", get_tok_str(n, NULL));
          unget_tok(n);
        }
      }
      if (tcc_state->yasc && tok == TOK_maybe_gone && typespec_found && !pp_in_c() && !sym_find(tok))
      {
        next();
        if (tok >= TOK_UIDENT || tok == '*')
          yasc_maybe_gone("against a pointer's '*' ('*?owned') or before a handle's word ('int ?owned(close) fd')");
        unget_tok(TOK_maybe_gone);
      }
      if (tcc_state->yasc && tok >= TOK_owned && tok <= TOK_drop && (tok <= TOK_maybe || pword))
      {
        n = tok;
        /* `int owned(close) maybe fd`, `int view fd`: an int handle */
        if ((tok == TOK_owned || tok == TOK_maybe || tok == TOK_view) && typespec_found &&
            (t & VT_BTYPE) == VT_INT && !IS_ENUM(t))
        {
          next();
          /* `f(int owned)`, `f(int view, ...)`: a handle parameter with no name */
          if (YASC_NAME_FOLLOWS(tok) && !(func_param_decl_depth > 0 && (tok == ')' || tok == ',')))
            yasc_keyword_as_name(n);
          ad->yhandle |= n == TOK_owned ? YASC_OWNED : n == TOK_view ? YASC_VIEW : YASC_MAYBE;
          if ((ad->yhandle & (YASC_OWNED | YASC_VIEW)) == (YASC_OWNED | YASC_VIEW))
            tcc_error("a handle is owned or a view, not both");
          if (n == TOK_owned && tok == '(')
          {
            next();
            if (tok < TOK_UIDENT)
              expect("the deallocator's name");
            ad->yhandle_dealloc = yasc_dealloc_tok(tok);
            next();
            skip(')');
          }
          break;
        }
        /* `regex_t owned(regfree) re`: the object is owned as a whole */
        if (tok == TOK_owned && typespec_found && (t & VT_BTYPE) == VT_STRUCT && !(t & VT_ARRAY))
        {
          next();
          if (tok != '(')
            tcc_error("an owned object names its deallocator: owned(release)");
          next();
          if (tok < TOK_UIDENT)
            expect("the deallocator's name");
          ad->yobj_dealloc = yasc_dealloc_tok(tok);
          next();
          skip(')');
          break;
        }
        if (tok == TOK_owned || tok == TOK_maybe || tok == TOK_view)
        {
          next();
          if (typespec_found && YASC_NAME_FOLLOWS(tok))
            yasc_keyword_as_name(n);
          tcc_error("'%s' qualifies a pointer: write it after the '*'", get_tok_str(n, NULL));
        }
        {
          int w = tok == TOK_out         ? YASC_OUT
                  : tok == TOK_maybe_out ? YASC_OUT | YASC_OUT_MAYBE
                  : tok == TOK_inout     ? YASC_INOUT
                                         : YASC_DROP;
          if ((w & (YASC_OUT | YASC_INOUT)) && (ad->yasc & (YASC_OUT | YASC_INOUT | YASC_IN)))
            tcc_error("a parameter is in, inout or out: one of them");
          ad->yasc |= w;
        }
        next();
        break;
      }

      /* yasc `inout` before a function's type: its view result may be
         written through (else it is read-only on every level when it
         points into static memory; a result from parameters is as
         writable as what the call passed for them) */
      if (tcc_state->yasc && tok == TOK_inout && !typespec_found && func_param_decl_depth == 0 && !pp_in_c() &&
          !sym_find(TOK_inout))
      {
        ad->yasc |= YASC_INOUT;
        next();
        break;
      }

      /* yasc `in`, the default: only where a parameter's declaration starts
         (a name everywhere else, `int in` included) */
      if (tcc_state->yasc && tok == TOK_in && !typespec_found && func_param_decl_depth > 0 && !pp_in_c())
      {
        if (ad->yasc & (YASC_OUT | YASC_INOUT))
          tcc_error("a parameter is in, inout or out: one of them");
        ad->yasc |= YASC_IN;
        next();
        break;
      }

      /* yasc `literal T c`: a constexpr function's parameter (decl/module.c);
         only where a parameter's declaration starts, unless it names a type */
      if (tcc_state->yasc && tok == TOK_literal && !typespec_found && func_param_decl_depth > 0 && !pp_in_c())
      {
        Sym *u = sym_find(TOK_literal);
        if (!u || !(u->type.t & VT_TYPEDEF))
        {
          ad->yasc |= YASC_LITERAL;
          next();
          break;
        }
      }

      /* yasc `unused int x`: a parameter the body may leave alone, as
         __attribute__((unused)) does; only where a parameter's declaration
         starts (a name everywhere else), unless `unused` names a type */
      if (tcc_state->yasc && tok == TOK_UNUSED1 && !typespec_found && func_param_decl_depth > 0 && !pp_in_c())
      {
        Sym *u = sym_find(TOK_UNUSED1);
        if (!u || !(u->type.t & VT_TYPEDEF))
        {
          ad->attr_unused = 1;
          next();
          break;
        }
      }

      /* yasc `alias T f(params) = target;`: a declaration word at file scope
         only (a name everywhere else), unless something is named alias */
      if (tcc_state->yasc && tok == TOK_ALIAS1 && !typespec_found && alias_ok && func_param_decl_depth == 0 &&
          !pp_in_c() && !sym_find(TOK_ALIAS1))
      {
        if (ad->yasc_alias)
          tcc_error("'alias' twice");
        ad->yasc_alias = 1;
        yasc_alias_params = 1, yasc_alias_generic = 0;
        next();
        break;
      }

      if (typespec_found)
        goto the_end;

      /* yasc: `error ...` (an error set, or any error), unless a variable
       * or function named error is in scope, and not `error.NAME` */
      if (tcc_state->yasc && tok == TOK_ERROR && !sym_find(TOK_ERROR))
      {
        next();
        if (tok == '.')
        {
          unget_tok(TOK_ERROR);
          goto the_end;
        }
        yasc_error_type(&type1);
        goto basic_type2;
      }
      /* yasc: `!T`, an error union; the declarator wraps it (type_decl) */
      if (tcc_state->yasc && tok == '!')
      {
        if (!btype_yasc_errunion(ad, type, &t, &typespec_found, &st, &bt))
          goto the_end;
        break;
      }

      /* C23's bool keyword: _Bool (through basic_type, which sets the type:
         a bare `break` left it int, so a value was not made 0 or 1) */
      if ((tcc_state->cversion > 201710 || tcc_state->yasc) && tok_is_ident(tok, "bool", 4))
      {
        u = VT_BOOL;
        goto basic_type;
      }

      s = sym_find(tok);
      if (!s || !(s->type.t & VT_TYPEDEF))
        goto the_end;

      n = tok, next();
      if (tok == ':' && ignore_label)
      {
        /* ignore if it's a label */
        unget_tok(n);
        goto the_end;
      }
      /* yasc: `T.method(...)`, a struct's method through its typedef
         (decl/method.c), starts an expression */
      if (tok == '.' && tcc_state->yasc && (s->type.t & VT_BTYPE) == VT_STRUCT &&
          (s->type.ref->ymod & YASC_HAS_METHODS))
      {
        unget_tok(n);
        goto the_end;
      }

      t &= ~(VT_BTYPE | VT_LONG);
      u = t & ~(VT_CONSTANT | VT_VOLATILE), t ^= u;
      type->t = (s->type.t & ~VT_TYPEDEF) | u;
      type->ref = s->type.ref;
      if (t)
        parse_btype_qualify(type, t);
      t = type->t;
      /* get attributes from typedef; its `packed` is not one of them: gcc and
         clang ignore it on a typedef of a scalar or an array, and one that
         was written on a struct already shaped that struct's layout */
      {
        const int packed = ad->a.packed, aligned = ad->a.aligned;
        sym_to_attr(ad, s);
        ad->a.packed = packed;
        ad->a.aligned = aligned;
        ad->typedef_aligned = s->a.aligned;
      }
      if (s->a.attr_facts)
        attr_deprecated_use(s);
      s->ymod |= SYM_UNUSED_REF | SYM_UNUSED_READ; /* -Wunused-local-typedefs */
      if (s->a.transparent_union && type->ref)
        type->ref->a.transparent_union = 1;
      typespec_found = 1;
      st = bt = -2;
      break;
    }
    type_found = 1;
  }
the_end:
  if (ad->yasc_alias && !typespec_found)
    ad->yasc_alias = 2; /* `alias NAME = keyword;` */
  if (ad->auto_tok && typespec_found)
  {
    if (ad->auto_tok == TOK_AUTO_TYPE)
      tcc_error("'__auto_type' with a type: the type comes from the initializer");
    ad->auto_tok = 0; /* `auto int x`: the storage class */
  }
  /* a bare `_Complex` (GNU: `_Complex x`, `__complex__ y`) is `_Complex double` */
  if ((t & VT_COMPLEX) && bt == -1 && st == -1 && !sign_written)
    t = (t & ~(VT_BTYPE | VT_LONG)) | VT_DOUBLE;
  /* __attribute__((mode())) replaces the basic type the specifiers name,
     wherever among them it was written */
  if (ad->attr_mode)
  {
    int mt = ad->attr_mode - 1;
    /* A mode(QI) byte keeps the signedness of the integer type it replaces
       (signed unless `unsigned` was written): mark it signedness-defined so
       the plain-`char` rule below does not make it unsigned.  A `char`
       keeps the target's char signedness. */
    if (mt == VT_BYTE && (t & VT_BTYPE) != VT_BYTE)
      t |= VT_DEFSIGN;
    t = (t & ~(VT_BTYPE | VT_LONG)) | mt;
  }
  if (tcc_state->char_is_unsigned)
  {
    if ((t & (VT_DEFSIGN | VT_BTYPE)) == VT_BYTE)
      t |= VT_UNSIGNED;
  }
  /* a signed _BitInt(N) has a sign bit to spare (C23 6.7.8), and `unsigned`
     may be written after the width: the signedness, and with it the container
     the width fits in, are known only here, after the whole declaration-
     specifier run */
  if (IS_BITINT(t))
  {
    int nb = BITINT_WIDTH(t);
    if (!(t & VT_UNSIGNED) && nb < 2)
      tcc_error("signed _BitInt width must be at least 2");
    t = (t & ~(VT_BTYPE | VT_LONG)) | bitint_type(nb, t & VT_UNSIGNED);
  }
  /* VT_LONG is used just as a modifier for VT_INT / VT_LLONG */
  bt = t & (VT_BTYPE | VT_LONG);
  if (bt == VT_LONG)
    t |= LONG_SIZE == 8 ? VT_LLONG : VT_INT;
#ifdef TCC_USING_DOUBLE_FOR_LDOUBLE
  if (bt == VT_LDOUBLE)
    t = (t & ~(VT_BTYPE | VT_LONG)) | (VT_DOUBLE | VT_LONG);
#endif
  type->t = t;
  if (IS_BITINT_WIDE(t))
    type->ref = bitint_wide_ref(BITINT_WIDTH(t));
  else if (IS_BITINT(t))
    type->ref = NULL;
  if (ad->yhandle)
  {
    if (!(ad->yhandle & (YASC_OWNED | YASC_VIEW)))
      tcc_error("a handle says owned or view");
    type->ref = sym_handle_node(ad->yhandle | (ad->yasc & (YASC_OUT | YASC_DROP)), ad->yhandle_dealloc);
  }

  /* Apply __attribute__((vector_size(N))) if present.
   * Wrap the just-parsed base type into a vector type.
   * Guard against re-application when a vector typedef is looked up (in that
   * case the type is already VT_STRUCT|VT_VECTOR and ad->vector_size would be
   * 0 anyway since sym_to_attr doesn't copy it, but be defensive). */
  if (ad->vector_size && !(type->t & VT_VECTOR))
  {
    int flags = t & (VT_STORAGE | VT_CONSTANT | VT_VOLATILE); /* remember VT_TYPEDEF / VT_EXTERN etc. and the qualifiers */
    CType elem = {t & ~(VT_STORAGE | VT_CONSTANT | VT_VOLATILE), type->ref};
    make_vector_type(type, &elem, ad->vector_size);
    type->t |= flags; /* make_vector_type overwrites type->t; restore flags: qualifiers belong on the vector, not its element */
  }

  return type_found;
}

/* The deprecated typedefs and tags the specifiers name are reported at their
 * end, unless the specifiers say deprecated too (attr_btype_end) */
int parse_btype(CType *type, AttributeDef *ad, int ignore_label)
{
  int mark = attr_btype_begin();
  int found = parse_btype_body(type, ad, ignore_label);
  attr_btype_end(mark, ad);
  return found;
}
