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

/* primary.c -- Primary expression parsing.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

/* Primary expression parser - extracted from unary() to reduce stack frame
   size on the recursive path.  Returns 1 for early-return (sizeof/alignof
   type-only operand), 0 otherwise. */
/* __imag__ of a complex rvalue of 16 or 32 bytes (_Complex double, long
 * double, long long): such a value lives in memory, not a register pair, so
 * a shift cannot reach its second half -- store it to a temp and read the
 * part there.  The part keeps the temp's vreg, which keeps the slot. */
static void complex_rvalue_part(int is_real, int elem_size, int result_type)
{
  SValue t;
  memset(&t, 0, sizeof(t));
  t.type = vtop->type;
  t.r = VT_LOCAL | VT_LVAL;
  t.c.i = get_temp_local_var(2 * elem_size, elem_size >= 16 ? 16 : 8, &t.vr);
  vpushv(&t);
  vswap();
  vstore();
  vpop();
  if (!is_real)
    t.c.i += elem_size;
  t.type.t = (t.type.t & ~VT_BTYPE & ~VT_COMPLEX) | result_type;
  vpushv(&t);
}

/* Drop const and volatile; an array's are those of its element type. */
static void unqualify_type(CType *type)
{
  if (type->t & VT_ARRAY)
  {
    type->ref = sym_push(SYM_FIELD, &type->ref->type, 0, type->ref->c);
    unqualify_type(&type->ref->type);
  }
  else
    type->t &= ~(VT_CONSTANT | VT_VOLATILE);
}

/* Extract the real or imaginary scalar component from a VT_COMPLEX vtop. */
static void vtop_complex_extract_part(int is_real)
{
  int base_type = vtop->type.t & VT_BTYPE;
  int is_int_complex = !is_float(base_type);
  int elem_size, result_type;

  if (is_int_complex)
  {
    result_type = base_type;
    elem_size = btype_size(base_type);
  }
  else if (base_type == VT_DOUBLE || base_type == VT_LDOUBLE)
  {
    result_type = base_type;
    elem_size = CPLX_FP_ELEM_SIZE(base_type);
  }
  else
  {
    result_type = VT_FLOAT;
    elem_size = 4;
  }

  /* Handle constant complex integers: extract component from packed value */
  if (is_int_complex && (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
  {
    int shift = elem_size * 8;
    uint64_t mask = (shift >= 64) ? ~0ULL : (1ULL << shift) - 1;
    if (is_real)
      vtop->c.i = vtop->c.i & mask;
    else
      vtop->c.i = (shift >= 64) ? 0 : ((vtop->c.i >> shift) & mask);
    vtop->type.t = (vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX) | result_type;
  }
  /* A constant complex float/double/long double: the part, folded */
  else if ((vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
  {
    long double re, im, part;
    CValue cv;
    CType rt;
    cplx_const_get(&vtop->c, base_type, &re, &im);
    part = is_real ? re : im;
    memset(&cv, 0, sizeof(cv));
    if (result_type == VT_FLOAT)
      cv.f = (float)part;
    else if (TYPE_IS_X87_LDOUBLE(result_type))
      cv.ld = part;
    else
      cv.d = (double)part;
    rt.t = (vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX) | result_type;
    rt.ref = NULL;
    vpop();
    vsetc(&rt, VT_CONST, &cv);
  }
  else if ((vtop->r & VT_VALMASK) == VT_LOCAL)
  {
    if (!is_real)
      vtop->c.i += elem_size;
    vtop->type.t = (vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX) | result_type;
  }
  else if (vtop->r & VT_LVAL)
  {
    /* Indirect register/vreg lvalues ignore c.i, so advance their address. */
    if (!is_real && (vtop->r & VT_VALMASK) != VT_CONST)
    {
      int keep = vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX;
      gaddrof();
      vtop->type = char_pointer_type;
      vpushi(elem_size);
      gen_op('+');
      vtop->type.t = keep | result_type;
      vtop->type.ref = NULL;
      vtop->r |= VT_LVAL;
    }
    else
    {
      if (!is_real)
        vtop->c.i += elem_size;
      vtop->type.t = (vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX) | result_type;
    }
  }
  else if (is_int_complex && elem_size * 2 <= 4)
  {
    /* Packed in one 32-bit register: shift and cast to sign/zero-extend. */
    CType int_t, el_t;
    int_t.t = VT_INT;
    int_t.ref = NULL;
    el_t.t = (vtop->type.t & VT_UNSIGNED) | result_type;
    el_t.ref = NULL;
    vtop->type = int_t;
    if (!is_real)
    {
      vpushi(elem_size * 8);
      gen_op(TOK_SAR);
    }
    gen_cast(&el_t);
  }
  /* A pair wider than a register that is no lvalue: both parts sit in
   * registers, so it goes to a temporary and the part is read from there. */
  else if (elem_size * 2 > 4 && !(vtop->r & VT_LVAL))
    complex_rvalue_part(is_real, elem_size, result_type);
  else if (is_real)
  {
    vtop->type.t = (vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX) | result_type;
  }
  else
  {
    vtop->type.t = (vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX) | VT_INT;
    vpushi(elem_size * 8);
    gen_op(TOK_SHR);
    vtop->type.t = (vtop->type.t & ~VT_BTYPE) | result_type;
  }
}

__attribute__((noinline)) int unary_primary(void)
{
  int n, t, align, r;
  CType type;
  Sym *s;
  AttributeDef ad;

  type.ref = NULL;
  /* XXX: GCC 2.95.3 does not generate a table although it should be
     better here */
tok_next:
  switch (tok)
  {
  case TOK_EXTENSION:
    next();
    goto tok_next;
  case TOK_LCHAR:
#ifdef TCC_TARGET_PE
    t = VT_SHORT | VT_UNSIGNED;
    goto push_tokc;
#endif
  case TOK_CCHAR16:
    t = VT_SHORT | VT_UNSIGNED;
    goto push_tokc;
  case TOK_CINT:
  case TOK_CCHAR:
    t = VT_INT;
  push_tokc:
    type.t = t;
    vsetc(&type, VT_CONST, &tokc);
    next();
    break;
  case TOK_CINT_I:
  case TOK_CUINT_I:
  {
    /* GNU extension: integer imaginary constant (e.g., 200i).
     * Creates a _Complex int constant with real=0, imag=value.
     * Packed representation: real in low 32, imag in high 32 bits of CValue.i */
    CValue cv;
    memset(&cv, 0, sizeof(cv));
    cv.i = (uint64_t)(uint32_t)tokc.i << 32;
    type.t = VT_INT | VT_COMPLEX | (tok == TOK_CUINT_I ? VT_UNSIGNED : 0);
    vsetc(&type, VT_CONST, &cv);
    next();
    break;
  }
  case TOK_CLLONG_I:
  case TOK_CULLONG_I:
    gen_imaginary_llong(tok == TOK_CULLONG_I);
    next();
    break;
  case TOK_CFLOAT_I:
  {
    /* GNU extension: float imaginary constant (e.g., 1.0fi).
     * Creates a _Complex float constant with real=0, imag=value.
     * Packed: two floats in CValue.i (real at low 32, imag at high 32) */
    CValue cv;
    union
    {
      float f;
      uint32_t u;
    } imag_bits;
    memset(&cv, 0, sizeof(cv));
    imag_bits.f = tokc.f;
    cv.i = (uint64_t)imag_bits.u << 32;
    type.t = VT_FLOAT | VT_COMPLEX;
    vsetc(&type, VT_CONST, &cv);
    next();
    break;
  }
  case TOK_CDOUBLE_I:
  {
    /* GNU extension: double imaginary constant (e.g., 1.0i).
     * Creates a _Complex double with real=0.0, imag=value.
     * Packed representation: bytes [0:7] = real (double), bytes [8:15] = imag (double).
     * This matches the C memory layout {real, imag} and fits in CValue (16 bytes on x86_64). */
    CValue cv;
    memset(&cv, 0, sizeof(cv));
    double _real = 0.0, _imag = tokc.d;
    memcpy(&cv, &_real, 8);
    memcpy((char *)&cv + 8, &_imag, 8);
    type.t = VT_DOUBLE | VT_COMPLEX;
    vsetc(&type, VT_CONST, &cv);
    next();
    break;
  }
  case TOK_CLDOUBLE_I:
  {
    CValue cv;
    memset(&cv, 0, sizeof(cv));
#ifdef TCC_USING_DOUBLE_FOR_LDOUBLE
    {
      double _real = 0.0, _imag = tokc.d;
      memcpy(&cv, &_real, 8);
      memcpy((char *)&cv + 8, &_imag, 8);
    }
    type.t = VT_DOUBLE | VT_LONG | VT_COMPLEX;
#else
    cplx_const_set(&cv, VT_LDOUBLE, 0.0L, tokc.ld); /* 0 + imag i */
    type.t = VT_LDOUBLE | VT_COMPLEX;
#endif
    vsetc(&type, VT_CONST, &cv);
    next();
    break;
  }
  case TOK_CBITINT:
  case TOK_CUBITINT:
  {
    /* a wb / uwb literal: the smallest bit-precise integer that holds the
       value (C23 6.4.4.1p5).  Wide literals carry all four limbs in tokc. */
    int uns = tok == TOK_CUBITINT;
    int n, bits = 0;
    uint32_t limbs[4] = {0, 0, 0, 0};
    if (!pp_expr)
    {
      memcpy(limbs, &tokc.cplx, sizeof limbs);
      for (int i = 3; i >= 0; i--)
      {
        uint32_t x = limbs[i];
        if (x)
        {
          bits = i * 32;
          while (x)
          {
            bits++;
            x >>= 1;
          }
          break;
        }
      }
      n = bits ? bits + (uns ? 0 : 1) : (uns ? 1 : 2);
    }
    else
      n = bitint_literal_width(tokc.i, uns);
    if (n > TCC_BITINT_MAXWIDTH)
      tcc_error("_BitInt wider than %d", TCC_BITINT_MAXWIDTH);
    type = bitint_type_c(n, uns);
    if (n > 64)
    {
      int align, size = type_size(&type, &align);
      int data_size = NOSTATIC_WANTED ? 0 : size;
      init_params p = {rodata_section};
      unsigned long offset = section_add(p.sec, data_size, align);
      if (data_size)
        memcpy(p.sec->data + offset, limbs, size);
      vpush_ref(&type, p.sec, offset, data_size);
      vtop->r |= VT_LVAL;
    }
    else
      vsetc(&type, VT_CONST, &tokc);
    next();
    break;
  }
  case TOK_CUINT:
    t = VT_INT | VT_UNSIGNED;
    goto push_tokc;
  case TOK_CLLONG:
    t = VT_LLONG;
    goto push_tokc;
  case TOK_CULLONG:
    t = VT_LLONG | VT_UNSIGNED;
    goto push_tokc;
  case TOK_CFLOAT:
    t = VT_FLOAT;
    goto push_tokc;
  case TOK_CHALF:
  case TOK_CBF16:
  {
    const int half = tok == TOK_CHALF ? VT_HALF : VT_BF16;
    type.t = VT_FLOAT;
    vsetc(&type, VT_CONST, &tokc);
    next();
    type.t = half;
    type.ref = NULL;
    gen_cast(&type);
    break;
  }
  case TOK_CDOUBLE:
    t = VT_DOUBLE;
    goto push_tokc;
  case TOK_CLDOUBLE:
    t = VT_LDOUBLE_T;
    goto push_tokc;
  case TOK_CLONG:
    t = (LONG_SIZE == 8 ? VT_LLONG : VT_INT) | VT_LONG;
    goto push_tokc;
  case TOK_CULONG:
    t = (LONG_SIZE == 8 ? VT_LLONG : VT_INT) | VT_LONG | VT_UNSIGNED;
    goto push_tokc;
  case TOK___FUNCTION__:
    if (!gnu_ext)
      goto tok_identifier;
    /* fall thru */
  case TOK___FUNC__:
    tok = TOK_STR;
    cstr_reset(&tokcstr);
    cstr_cat(&tokcstr, funcname, 0);
    tokc.str.size = tokcstr.size;
    tokc.str.data = tokcstr.data;
    goto case_TOK_STR;
  case TOK_LSTR:
#ifdef TCC_TARGET_PE
    t = VT_SHORT | VT_UNSIGNED;
#else
    t = VT_INT;
#endif
    goto str_init;
  case TOK_STR16:
    t = VT_SHORT | VT_UNSIGNED;
    goto str_init;
  case TOK_STR32:
    t = VT_INT | VT_UNSIGNED;
    goto str_init;
  case TOK_STR:
  case_TOK_STR:
    /* string parsing */
    t = char_type.t;
  str_init:
    if (tcc_state->warn_write_strings & WARN_ON)
      t |= VT_CONSTANT;
    type.t = t;
    mk_pointer(&type);
    type.t |= VT_ARRAY;
    memset(&ad, 0, sizeof(AttributeDef));
    ad.section = rodata_section;
    /* Word-align string literals so word-granular consumers (the ssa:const_string
     * fold's strcpy->BLOCK_COPY, which reads the literal with LDM) never hit an
     * unaligned base.  aligned is log2+1, so 3 == 4-byte alignment. */
    ad.a.aligned = 3;
    {
      /* Force DATA_ONLY_WANTED so the IR backend (which defers code generation)
       * can still allocate the string in rodata now, before the actual code
       * referring to it is emitted.
       *
       * However, do NOT set DATA_ONLY_WANTED when CODE_OFF_BIT is active
       * (dead code after unconditional jump / if(0)).  DATA_ONLY_WANTED
       * (0x80000000) combined with CODE_OFF_BIT (0x20000000) gives 0xA0000000
       * which is negative, defeating NODATA_WANTED (nocode_wanted > 0) and
       * causing string data to leak into rodata for dead branches.  With
       * CODE_OFF_BIT alone, NODATA_WANTED is already true so
       * decl_initializer_alloc correctly allocates size=0.  The dead IR
       * instructions that reference these symbols are removed by DCE. */
      int saved_nocode = nocode_wanted;
      addr_t str_pre_off = rodata_section->data_offset;
      if (!(nocode_wanted & CODE_OFF_BIT))
        nocode_wanted |= DATA_ONLY_WANTED;
      decl_initializer_alloc(&type, &ad, VT_CONST, 2, 0, 0);
      nocode_wanted = saved_nocode;
      str_lit_pool_merge(str_pre_off);
      if (vtop->sym)
        vtop->sym->ymod |= SYM_STR_LITERAL;
    }
    /* -Wformat: the literal a format argument is (attr_checks.c) */
    if (attr_format_capturing())
      attr_format_capture(vtop->sym, (t & VT_BTYPE) != VT_BYTE);
    break;
  case TOK_SOTYPE:
  case '(':
    if (unary_paren())
      return 1;
    break;
  case TOK_REAL:
  case TOK_REAL_GCC:
  case TOK_IMAG:
  case TOK_IMAG_GCC:
    /* Phase 4 - __real__ and __imag__ operators */
    t = tok;
    next();
    unary();
    if (!(vtop->type.t & VT_COMPLEX))
    {
      if (t == TOK_REAL || t == TOK_REAL_GCC)
      {
        /* __real__ on non-complex is a no-op */
      }
      else
      {
        /* __imag__ on a real operand is a zero of the operand's own type;
         * a volatile operand is still read once. */
        CType zty = vtop->type;
        zty.t &= ~(VT_CONSTANT | VT_VOLATILE | VT_BITFIELD);
        if ((vtop->r & VT_LVAL) && (vtop->type.t & VT_VOLATILE))
          gv(is_float(vtop->type.t) ? RC_FLOAT : RC_INT);
        vpop();
        vpushi(0);
        gen_cast(&zty);
      }
    }
    else
    {
      vtop_complex_extract_part(t == TOK_REAL || t == TOK_REAL_GCC);
    }
    break;
  case TOK_SIZEOF:
  case TOK_ALIGNOF1:
  case TOK_ALIGNOF2:
  case TOK_ALIGNOF3:
    t = tok;
    next();
    FeSpan sizeof_span = {0, 0};
    if (fe_tokfp_on)
      fe_span_begin(&sizeof_span); /* -Wsizeof-pointer-memaccess: the operand's tokens */
    {
      /* `sizeof(sizeof(int[n++]))`: the outer operand is a size_t */
      int evaluates = t == TOK_SIZEOF;
      if (evaluates)
      {
        if (tok == '(')
        {
          /* a look ahead: the token read again must not count twice in the
             operand's tokens (fe_span_begin) */
          const uint64_t h = fe_tokfp_h, prev = fe_tokfp_prev;
          const unsigned n = fe_tokfp_n;
          next();
          evaluates = tok != TOK_SIZEOF && tok != TOK_ALIGNOF1 && tok != TOK_ALIGNOF2 && tok != TOK_ALIGNOF3;
          unget_tok('(');
          fe_tokfp_h = h, fe_tokfp_prev = prev, fe_tokfp_n = n;
        }
        else
          evaluates = tok != TOK_SIZEOF && tok != TOK_ALIGNOF1 && tok != TOK_ALIGNOF2 && tok != TOK_ALIGNOF3;
      }
      if (tok == '(')
        tok = TOK_SOTYPE;
      vla_sizeof_operands += evaluates;
      expr_type(&type, unary);
      vla_sizeof_operands -= evaluates;
    }
    if (fe_tokfp_on)
      fe_span_end(&sizeof_span);
    /* -Wpointer-arith: GNU C gives void and a function the size 1 */
    if (((type.t & VT_BTYPE) == VT_VOID || (type.t & VT_BTYPE) == VT_FUNC) && !(type.t & VT_ARRAY) &&
        tcc_warn_wanted(warn_pointer_arith))
      tcc_warning_once(warn_pointer_arith, "invalid application of '%s' to a %s type",
                       t == TOK_SIZEOF ? "sizeof" : get_tok_str(t, NULL),
                       (type.t & VT_BTYPE) == VT_VOID ? "void" : "function");
    if (t == TOK_SIZEOF)
    {
      if (tcc_state->warn_sizeof_array_argument || tcc_state->warn_sizeof_pointer_memaccess)
        fe_note_sizeof(&vtop[1], &type, &sizeof_span); /* the operand, just popped */
      vpush_type_size(&type, &align);
      gen_cast_s(VT_SIZE_T);
    }
    else
    {
      type_size(&type, &align);
      s = NULL;
      if (vtop[1].type_align)
        /* a type name's declared alignment (a typedef's aligned attribute,
           carried on the pushed value by unary_paren_type): it raises, never
           lowers, the type's natural alignment */
        align = vtop[1].type_align > align ? vtop[1].type_align : align;
      else if (vtop[1].member_align &&
          ((vtop[1].r & VT_LVAL) || (type.t & (VT_ARRAY | VT_VLA))))
        align = vtop[1].member_align; /* a member's declared alignment (_Alignas /
                                         aligned attribute) wins over the base
                                         object's and the member type's: the
                                         member's type does not carry it.  The
                                         lvalue check keeps an rvalue that a
                                         conversion copied the mark from (the
                                         result of `m++`, a cast) on its type's
                                         alignment, as gcc does.  An array-typed
                                         operand is the one exception: an array
                                         member is never an lvalue (unary_member
                                         skips VT_LVAL for VT_ARRAY/VT_VLA), and
                                         a bare array name keeps the array type
                                         here (no decay), so the mark cannot be
                                         a converted rvalue's (docs/bugs/
                                         alignof-of-aligned-array-member-ignored.md).
                                         A decayed array (`a.arr + 0`) has a
                                         pointer type and stays excluded. */
      else if ((vtop[1].r & VT_SYM) && vtop[1].sym && vtop[1].type.t == vtop[1].sym->type.t &&
               vtop[1].type.ref == vtop[1].sym->type.ref)
        s = vtop[1].sym; /* hack: accessing previous vtop.  The object's own
                            alignment counts only when the operand IS the
                            object: derived expressions (&g, g.m0, ga + 0)
                            keep VT_SYM and the sym backpointer, but their
                            type is the expression's, not the object's. */
      else if (vtop[1].sym &&
               ((vtop[1].r & VT_VALMASK) == VT_LOCAL || (vtop[1].r & (VT_VALMASK | VT_PARAM)) == VT_PARAM ||
                (vtop[1].sym->r & VT_VALMASK) == VT_LLOCAL) &&
               vtop[1].type.t == vtop[1].sym->type.t && vtop[1].type.ref == vtop[1].sym->type.ref)
        s = vtop[1].sym; /* the local object itself: its _Alignas / aligned attribute counts
                            too, with or without VT_LVAL -- a local array's value is VT_LOCAL
                            without VT_LVAL (the array-to-pointer decay only runs for an lvalue
                            array).  A member or element access keeps the base's sym on its
                            lvalue, but its type is the member's, not the object's; an address
                            value (VT_LOCAL without VT_LVAL from gaddrof) carries the pointer's
                            type -- both are excluded by the type guard. */
      if (s && s->a.aligned)
        align = 1 << (s->a.aligned - 1);
      vpushs(align);
    }
    break;

  case '@': /* @min, @max (builtin/misc.c) */
    unary_at_builtin();
    break;
  case TOK_builtin_expect:
  {
    CType expect_type;
    expect_type.t = (LONG_SIZE == 8 ? VT_LLONG : VT_INT) | VT_LONG;
    expect_type.ref = NULL;
    parse_builtin_params(0, "ee");
    gen_assign_cast(&expect_type);
    vpop();
    gen_assign_cast(&expect_type);
    /* Result of __builtin_expect has type long and is not an lvalue. */
    if (vtop->r & VT_LVAL)
      gv(RC_INT);
    break;
  }
  case TOK_builtin_abs:
  {
    /* __builtin_abs(int x) - compute absolute value using branchless formula:
     * sign = x >> 31; result = (x ^ sign) - sign
     */
    CType param_type;
    parse_builtin_params(0, "e");
    /* If x is a condition code (VT_CMP), materialize it into a register
     * first. The abs formula uses x twice (via vdup), and intervening
     * operations (like SAR) would clobber the CPU flags before the
     * second use; the cast below needs a plain value too. */
    if ((vtop->r & VT_VALMASK) == VT_CMP)
      gv(RC_INT);
    /* The argument is converted to the builtin's parameter type first: the
     * width of the formula follows the prototype, not the argument. */
    get_builtin_abs_param_type(TOK_builtin_abs, &param_type);
    gen_assign_cast(&param_type);
    /* vtop now holds the argument x; load an lvalue once before vdup()
     * so a volatile object is not read twice. */
    if (vtop->r & VT_LVAL)
      gv(RC_INT);
    /* Generate: sign = x >> 31 */
    vdup();          /* Stack: x x */
    vpushi(31);      /* Stack: x x 31 */
    gen_op(TOK_SAR); /* Stack: x sign (sign = x >> 31) */
    /* Generate: result = (x ^ sign) - sign */
    vdup();      /* Stack: x sign sign */
    vrott(3);    /* Stack: sign x sign */
    gen_op('^'); /* Stack: sign (x ^ sign) */
    vswap();     /* Stack: (x ^ sign) sign */
    gen_op('-'); /* Stack: result */
    break;
  }
  case TOK_builtin_labs:
  case TOK_builtin_llabs:
  case TOK_builtin_imaxabs:
  case TOK_builtin_uabs:
  case TOK_builtin_ulabs:
  case TOK_builtin_ullabs:
  case TOK_builtin_umaxabs:
  {
    int builtin_tok = tok;
    CType param_type;

    /* Inline signed and unsigned abs-family builtins using the same
       branchless formula as __builtin_abs, with a type-dependent shift. */
    parse_builtin_params(0, "e");
    if ((vtop->r & VT_VALMASK) == VT_CMP)
      gv(RC_INT);
    /* The argument is converted to the builtin's parameter type first: the
     * shift, the helper and the result type follow the prototype, not the
     * argument's own type (docs/bugs/abs-builtin-argument-not-converted.md). */
    get_builtin_abs_param_type(builtin_tok, &param_type);
    gen_assign_cast(&param_type);
    int shift = (vtop->type.t & VT_BTYPE) == VT_LLONG ? 63 : 31;
    int is_unsigned = (builtin_tok == TOK_builtin_uabs || builtin_tok == TOK_builtin_ulabs ||
                       builtin_tok == TOK_builtin_ullabs || builtin_tok == TOK_builtin_umaxabs);
    gen_inline_abs_from_vtop(shift, is_unsigned);
    break;
  }
  case TOK_builtin_types_compatible_p:
    parse_builtin_params(0, "tt");
    unqualify_type(&vtop[-1].type);
    unqualify_type(&vtop[0].type);
    n = is_compatible_types(&vtop[-1].type, &vtop[0].type);
    vtop -= 2;
    print_vstack("unary, builtin_types_compatible_p");
    vpushi(n);
    break;
  case TOK_builtin_choose_expr:
  {
    int64_t c;
    next();
    skip('(');
    c = expr_const64();
    skip(',');
    IndirFolded chosen = indir_folded; /* the other operand's element is not `&`'s */
    if (!c)
    {
      nocode_wanted++;
    }
    expr_eq();
    if (c)
      chosen = indir_folded;
    if (!c)
    {
      vpop();
      nocode_wanted--;
    }
    skip(',');
    if (c)
    {
      nocode_wanted++;
    }
    expr_eq();
    if (!c)
      chosen = indir_folded;
    if (c)
    {
      vpop();
      nocode_wanted--;
    }
    indir_folded = chosen;
    skip(')');
  }
  break;
  case TOK_builtin_constant_p:
    parse_builtin_params(1, "e");
    n = 1;
    /* A named symbol's address (an array decaying to a pointer, a function
     * designator, &x) is not a compile-time constant; only anonymous
     * symbols, string literals in particular, are.  A volatile operand is
     * not a compile-time constant either. */
    if ((vtop->r & (VT_VALMASK | VT_LVAL)) != VT_CONST || ((vtop->r & VT_SYM) && vtop->sym->a.addrtaken) ||
        ((vtop->r & VT_SYM) && vtop->sym && (vtop->sym->v & ~SYM_STRUCT) < SYM_FIRST_ANOM) ||
        (vtop->type.t & VT_VOLATILE))
      n = 0;
    /* Recognize compile-time-constant lvalue accesses to read-only data.
     * For example, string literal subscript "hi"[0] is a compile-time
     * constant even though it presents as an lvalue (VT_LVAL set). */
    /* The subscript strips the element's qualifiers from vtop->type, so
     * volatile-ness of a named object lives in its type (scalar) or in
     * the array element type(s) reached through type.ref.  A volatile
     * access is not a compile-time constant, read-only section or not. */
    int sym_is_volatile = 0;
    /* Only a VT_SYM value carries a Sym in this union: a comparison result
     * (VT_CMP/VT_JMP/VT_JMPI) holds cmp_op/cmp_r there instead, with stale
     * high bytes from the left operand, so vtop->sym is a wild pointer. */
    if ((vtop->r & VT_SYM) && vtop->sym)
    {
      CType *et = &vtop->sym->type;
      while (et)
      {
        if (et->t & VT_VOLATILE)
        {
          sym_is_volatile = 1;
          break;
        }
        if (!(et->t & VT_ARRAY) || !et->ref)
          break;
        et = &et->ref->type;
      }
    }
    if (n == 0 && (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == (VT_CONST | VT_LVAL | VT_SYM) && vtop->sym &&
        !vtop->sym->a.tentative && !sym_is_volatile && !(vtop->type.t & VT_VOLATILE))
    {
      ElfSym *esym = elfsym(vtop->sym);
      if (esym && esym->st_shndx > 0 && esym->st_shndx < tcc_state->nb_sections)
      {
        Section *sec = tcc_state->sections[esym->st_shndx];
        if (sec && !(sec->sh_flags & SHF_WRITE))
        {
          /* Constant-indexed access to read-only section data */
          long offset = esym->st_value + vtop->c.i;
          int sz, al;
          sz = type_size(&vtop->type, &al);
          if (sz > 0 && offset >= 0 && (unsigned long)(offset + sz) <= sec->data_offset && sec->data)
            n = 1;
        }
      }
    }
    /* When optimizing in IR mode, check if a local variable's vreg has
     * exactly one definition and that definition is a constant.  This
     * lets __builtin_constant_p see through simple cases like:
     *   int size = sizeof(int);  // single constant assignment
     *   __builtin_constant_p(size) -> 1
     * Only valid when the variable's address is never taken (no aliasing).
     *
     * Only for a value that lives in its vreg: a comparison result
     * (VT_CMP/VT_JMP/VT_JMPI) is held in the flags or a jump chain.  Its vr
     * is whatever the left operand had (`k < n` keeps k's vreg, so a
     * single-constant-def k made the comparison "constant"), and its sym
     * slot is the cmp_op/cmp_r union member, not a Sym pointer --
     * dereferencing it read a wild heap address.
     *
     * And only where no later definition can reach this point: the scan below
     * walks the instructions emitted so far, so a definition parsed after the
     * call is invisible to it - yet it reaches here through a loop back edge
     * (every loop form, and switch, sets bsym on the current scope) or
     * through a backward goto to a label that is already in scope.  Answer 0
     * there; saying 0 about a value that happens to be constant is always
     * allowed, saying 1 about one that is not is not. */
    if (n == 0 && tcc_state->ir && TCC_OPT(tcc_state, optimize) && vtop->vr >= 0 &&
        (vtop->r & VT_VALMASK) != VT_CMP && (vtop->r & VT_VALMASK) != VT_JMP && (vtop->r & VT_VALMASK) != VT_JMPI &&
        (!(vtop->r & VT_SYM) || !vtop->sym || !vtop->sym->a.addrtaken) && !cur_scope->bsym && !local_label_stack)
    {
      TCCIRState *ir = tcc_state->ir;
      int target_vr = vtop->vr;
      int def_count = 0;
      int is_const_def = 0;
      for (int i = 0; i < ir->next_instruction_index; i++)
      {
        IRQuadCompact *q = &ir->compact_instructions[i];
        if (!irop_config[q->op].has_dest)
          continue;
        IROperand dest = tcc_ir_op_get_dest(ir, q);
        if (irop_get_vreg(dest) != target_vr)
          continue;
        def_count++;
        if (def_count > 1)
          break; /* multiple definitions — not provably constant */
        if (q->op == TCCIR_OP_ASSIGN)
        {
          IROperand src1 = tcc_ir_op_get_src1(ir, q);
          if (src1.tag == IROP_TAG_IMM32 || src1.tag == IROP_TAG_I64 || src1.tag == IROP_TAG_F32 ||
              src1.tag == IROP_TAG_F64)
            is_const_def = 1;
        }
      }
      if (def_count == 1 && is_const_def)
        n = 1;
    }
    vtop--;
    print_vstack("unary, builtin_constant_p");
    vpushi(n);
    break;
  case TOK_builtin_unreachable:
    parse_builtin_params(0, ""); /* just skip '()' */
    /* control never gets here: unchecked, saying so in the IR lets the
     * branches that lead here go; -fsanitize=unreachable traps instead */
    gen_unreachable((tcc_state->sanitize & SAN_UNREACHABLE) != 0);
    type.t = VT_VOID;
    vpush(&type);
    break;
  case TOK_builtin_trap:
    parse_builtin_params(0, ""); /* just skip '()' */
    /* Generate a trap instruction through the IR */
    tcc_ir_put(tcc_state->ir, TCCIR_OP_TRAP, NULL, NULL, NULL);
    type.t = VT_VOID;
    vpush(&type);
    CODE_OFF(); /* it does not return: nothing after it is reached */
    break;
  case TOK_builtin_clear_padding:
  {
    /* __builtin_clear_padding(ptr) — zero the padding bytes of *ptr while
     * preserving value bytes.  We walk the target type to compute the
     * padding-byte ranges, then emit byte stores of 0 for each padding byte.
     * For zero-size or padding-free targets we emit nothing — matching GCC's
     * behavior of folding the call away when there's no padding to clear. */
    parse_builtin_params(0, "e");
    if ((vtop->type.t & VT_BTYPE) != VT_PTR)
      tcc_error("__builtin_clear_padding requires a pointer argument");

    CType target = *pointed_type(&vtop->type);
    int t_align, t_size;
    t_size = type_size(&target, &t_align);

    /* Zero/negative (e.g. unknown VLA): nothing to clear. */
    if (t_size <= 0)
    {
      vpop();
      type.t = VT_VOID;
      vpush(&type);
      break;
    }

    /* Sanity cap: refuse to scan absurdly large types. */
    const int MAX_CLEAR_PADDING_SIZE = 4096;
    if (t_size > MAX_CLEAR_PADDING_SIZE)
    {
      tcc_warning("__builtin_clear_padding: object too large (%d bytes), "
                  "treated as no-op",
                  t_size);
      vpop();
      type.t = VT_VOID;
      vpush(&type);
      break;
    }

    unsigned char *vmap = tcc_mallocz(t_size);
    int rc = mark_value_bytes(&target, 0, vmap, t_size);
    if (rc < 0)
    {
      /* Type contains a VLA member or other unsupported shape — emit no
       * stores rather than risk clobbering live bytes. */
      tcc_free(vmap);
      vpop();
      type.t = VT_VOID;
      vpush(&type);
      break;
    }

    int padding_count = 0;
    for (int i = 0; i < t_size; i++)
      if (!vmap[i])
        padding_count++;

    if (padding_count == 0)
    {
      tcc_free(vmap);
      vpop();
      type.t = VT_VOID;
      vpush(&type);
      break;
    }

    /* Save the pointer SValue so we can reuse it for each store, then
     * remove it from vtop. */
    SValue ptr_sv = *vtop;
    vpop();

    /* For each contiguous padding range, emit zero-stores using the widest
     * naturally-aligned store at each offset (1-, 2-, or 4-byte).  This
     * keeps the store count low for typical trailing-padding ranges. */
    int off = 0;
    while (off < t_size)
    {
      if (vmap[off])
      {
        off++;
        continue;
      }
      int run_start = off;
      while (off < t_size && !vmap[off])
        off++;
      int run_end = off;

      int p = run_start;
      while (p < run_end)
      {
        int remaining = run_end - p;
        int sz;
        if ((p & 3) == 0 && remaining >= 4)
          sz = 4;
        else if ((p & 1) == 0 && remaining >= 2)
          sz = 2;
        else
          sz = 1;

        /* Build (T*)((char*)ptr_sv + p), then *result = 0. */
        vpushv(&ptr_sv);
        vtop->type = char_pointer_type;
        vpushi(p);
        gen_op('+');

        CType store_type, store_ptr_type;
        store_type.ref = NULL;
        switch (sz)
        {
        case 1: store_type.t = VT_BYTE | VT_UNSIGNED; break;
        case 2: store_type.t = VT_SHORT | VT_UNSIGNED; break;
        default: store_type.t = VT_INT; break;
        }
        store_ptr_type = store_type;
        mk_pointer(&store_ptr_type);
        gen_cast(&store_ptr_type);
        indir();
        vpushi(0);
        vstore();
        vpop();

        p += sz;
      }
    }

    tcc_free(vmap);
    type.t = VT_VOID;
    vpush(&type);
    break;
  }
  case TOK_builtin_setjmp:
  {
    /* __builtin_setjmp(void **buf) - returns 0 on initial call, 1 on longjmp return.
     *
     * GCC's ABI gives this builtin a 5-WORD buffer and callers really do
     * pass `void *buf[5]` (gcc.c-torture pr84521), so the 40-byte
     * NL_SETJMP layout previously used here overflowed the caller's
     * buffer and smashed its stack.  The callee-saved register file
     * (r4-r11) still must be restored on longjmp — the register
     * allocator keeps VARs and the R9 GOT base in r4-r11 across the
     * setjmp — so SETJMP saves those 8 words into a hidden 32-byte area
     * in this function's frame (alive for as long as a longjmp to this
     * buffer is legal) and records the area address in buf[3]. */
    parse_builtin_params(0, "e");
    loc = (loc - 8 * PTR_SIZE) & -8; /* ARM r4-r11; x86_64 rbx r12-r15 */
    SValue area;
    memset(&area, 0, sizeof(area));
    area.type.t = VT_PTR;
    area.r = VT_LOCAL; /* no VT_LVAL: address-of-local (frame-slot operand) */
    area.c.i = loc;
    area.vr = -1;
    SValue dest;
    dest.type.t = VT_INT;
    dest.type.ref = NULL;
    dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
    dest.r = 0;
    dest.c.i = 0;
    tcc_ir_put(tcc_state->ir, TCCIR_OP_SETJMP, vtop, &area, &dest);
    vtop->vr = dest.vr;
    vtop->r = 0;
    vtop->type.t = VT_INT;
    vtop->type.ref = NULL;
    vtop->c.i = 0;
    break;
  }
  case TOK_builtin_longjmp:
  {
    /* __builtin_longjmp(void **buf, int val) - does not return */
    parse_builtin_params(0, "ee");
    /* Stack: buf, val (val is on top).  val is ignored (__builtin_longjmp
     * always forces the return value to 1). */
    vpop(); /* pop val */
    /* vtop now has buf - emit LONGJMP (see TOK_builtin_setjmp above) */
    tcc_ir_put(tcc_state->ir, TCCIR_OP_LONGJMP, vtop, NULL, NULL);
    vpop(); /* pop buf */
    /* longjmp does not return - mark as void and noreturn */
    type.t = VT_VOID;
    vpush(&type);
    CODE_OFF();
    break;
  }
/* See unary_builtin_alloca: TOK_alloca is an enum, #ifdef never matched. */
#if defined TCC_TARGET_I386 || defined TCC_TARGET_X86_64 || defined TCC_TARGET_ARM
  case TOK_alloca:
#endif
  case TOK_builtin_alloca:
  case TOK_builtin_apply_args:
  case TOK_builtin_apply:
  case TOK_builtin_return:
    unary_builtin_alloca();
    break;
  case TOK_builtin_classify_type:
    parse_builtin_params(1, "e"); /* nc=1: nocode, "e": one expression */
    n = gcc_classify_type(&vtop->type);
    vtop--;
    vpushi(n);
    break;
  case TOK_builtin_signbit:
  case TOK_builtin_signbitf:
  case TOK_builtin_isinf:
  case TOK_builtin_isinff:
  case TOK_builtin_isinfl:
  case TOK_builtin_copysign:
  case TOK_builtin_copysignf:
  case TOK_builtin_isnan:
  case TOK_builtin_isnanf:
  case TOK_builtin_isnanl:
  case TOK_builtin_inf:
  case TOK_builtin_inff:
  case TOK_builtin_inff16:
  case TOK_builtin_infl:
  case TOK_builtin_nan:
  case TOK_builtin_nanf:
  case TOK_builtin_nanf16:
  case TOK_builtin_nanl:
  case TOK_builtin_huge_val:
  case TOK_builtin_huge_valf:
  case TOK_builtin_huge_vall:
  case TOK_builtin_isunordered:
  case TOK_builtin_isless:
  case TOK_builtin_isgreater:
  case TOK_builtin_islessequal:
  case TOK_builtin_isgreaterequal:
  case TOK_builtin_islessgreater:
    unary_builtin_fp();
    break;
  case TOK_builtin_fabs:
  case TOK_builtin_fabsf:
  case TOK_builtin_fabsf16:
  case TOK_builtin_fabsl:
  case TOK_builtin_copysignl:
  case TOK_builtin_isfinite:
  case TOK_builtin_isfinitef:
  case TOK_builtin_isinf_sign:
  case TOK_builtin_fmax:
  case TOK_builtin_fmaxf:
  case TOK_builtin_fmaxl:
  case TOK_builtin_fmin:
  case TOK_builtin_fminf:
  case TOK_builtin_fminl:
  case TOK_builtin_isnormal:
  case TOK_builtin_fpclassify:
  case TOK_builtin_bswap16:
  case TOK_builtin_bswap32:
  case TOK_builtin_bswap64:
    unary_builtin_fp2();
    break;
  case TOK_builtin_modff:
  case TOK_builtin_modf:
  case TOK_builtin_modfl:
    unary_builtin_modf();
    break;
  case TOK_builtin_add_overflow:
  case TOK_builtin_sub_overflow:
  case TOK_builtin_mul_overflow:
  case TOK_builtin_sadd_overflow:
  case TOK_builtin_uadd_overflow:
  case TOK_builtin_ssub_overflow:
  case TOK_builtin_usub_overflow:
  case TOK_builtin_smul_overflow:
  case TOK_builtin_umul_overflow:
  case TOK_builtin_add_overflow_p:
  case TOK_builtin_sub_overflow_p:
  case TOK_builtin_mul_overflow_p:
    unary_builtin_overflow();
    /* the flag is a _Bool (gcc, clang), not the int a compare leaves; its value is 0 or 1 */
    vtop->type.t = VT_BOOL;
    vtop->type.ref = NULL;
    break;
  case TOK_builtin_shuffle:
  case TOK_builtin_shufflevector:
    unary_builtin_shuffle();
    break;
  case TOK_builtin_convertvector:
    unary_builtin_convertvector();
    break;
  case TOK___yasc_alias_arg:
  {
    /* `__yasc_alias_arg(T, e)` (decl/module.c yasc_tok_alias_use): an
       alias's argument as its parameter type T, converted as a call's */
    Sym *ts;
    CType pt;
    next();
    skip('(');
    ts = sym_find(tok);
    if (!ts || !(ts->type.t & VT_TYPEDEF))
      expect("an alias parameter's type");
    pt = ts->type;
    pt.t &= ~VT_STORAGE;
    next();
    skip(',');
    expr_eq();
    skip(')');
    gen_assign_cast(&pt);
    break;
  }
  case TOK_builtin_complex:
  {
    /* __builtin_complex(re, im) (gcc): the complex number of those parts,
       both of one real floating type; a constant when both are, so C's
       CMPLX works in a static initializer.  An infinite or NaN im stays in
       the imaginary part, which re + im * I would not keep. */
    next();
    skip('(');
    expr_eq();
    skip(',');
    expr_eq();
    skip(')');
    {
      const int t1 = vtop[-1].type.t, t2 = vtop->type.t;
      if (!is_float(t1 & VT_BTYPE) || !is_float(t2 & VT_BTYPE) || ((t1 | t2) & VT_COMPLEX))
        tcc_error("__builtin_complex takes two real floating operands");
      if ((t1 & (VT_BTYPE | VT_LONG)) != (t2 & (VT_BTYPE | VT_LONG)))
        tcc_error("__builtin_complex: both operands have one type (float, double or long double)");
    }
    gen_complex_from_parts();
    break;
  }
  case TOK_builtin_conjf:
  case TOK_builtin_conj:
  case TOK_builtin_conjl:
  {
    int tok1 = tok;
    CType param_type;
    /* The argument is converted to the builtin's parameter type first
     * (_Complex float/double/long double), so a scalar argument becomes
     * a complex value with a zero imaginary part instead of being
     * rejected, and a complex argument of another width is converted. */
    param_type.ref = NULL;
    param_type.t = (tok1 == TOK_builtin_conjf)   ? VT_FLOAT
                   : (tok1 == TOK_builtin_conjl) ? VT_LDOUBLE_T
                                                 : VT_DOUBLE;
    param_type.t |= VT_COMPLEX;
    parse_builtin_params(0, "e");
    gen_assign_cast(&param_type);

    gen_complex_conjugate();
    break;
  }
  case TOK_builtin_crealf:
  case TOK_builtin_creal:
  case TOK_builtin_creall:
  case TOK_builtin_cimagf:
  case TOK_builtin_cimag:
  case TOK_builtin_cimagl:
  {
    int tok1 = tok;
    int is_real = (tok1 == TOK_builtin_crealf || tok1 == TOK_builtin_creal || tok1 == TOK_builtin_creall);
    CType param_type;
    /* The argument is converted to the builtin's parameter type first
     * (_Complex float/double/long double), so a scalar argument becomes
     * a complex value with a zero imaginary part and a complex argument
     * of another width (or an integer complex) is converted, instead of
     * the part being taken from the argument's own type. */
    param_type.ref = NULL;
    param_type.t = (tok1 == TOK_builtin_crealf || tok1 == TOK_builtin_cimagf)   ? VT_FLOAT
                   : (tok1 == TOK_builtin_creall || tok1 == TOK_builtin_cimagl) ? VT_LDOUBLE_T
                                                                                : VT_DOUBLE;
    param_type.t |= VT_COMPLEX;
    parse_builtin_params(0, "e");
    gen_assign_cast(&param_type);

    vtop_complex_extract_part(is_real);
    break;
  }
  case TOK_builtin_prefetch:
  {
    /* __builtin_prefetch(address, rw, locality)
     *   address: pointer to memory to prefetch
     *   rw: 0 for read (default), 1 for write
     *   locality: 0-3, with 3 being highest locality (default)
     *
     * On ARM, we emit PLD (Preload Data) for read hints and PLDW (Preload Data with
     * intent to Write) for write hints. The locality hint is currently ignored
     * as ARM PLD/PLDW don't have locality levels like x86.
     */
    next();
    skip('(');
    expr_eq(); /* address - required */

    int rw = 0;       /* default: read */
    int locality = 3; /* default: high locality */

    if (tok == ',')
    {
      next();
      expr_eq(); /* rw - optional */
      rw = vtop->c.i != 0;
      vpop();
    }
    if (tok == ',')
    {
      next();
      expr_eq(); /* locality - optional */
      locality = (int)vtop->c.i;
      if (locality < 0)
        locality = 0;
      if (locality > 3)
        locality = 3;
      vpop();
    }
    skip(')');

    /* Ensure address is a pointer type */
    convert_parameter_type(&vtop->type);

    if (tcc_state->ir)
    {
      /* Emit PREFETCH IR instruction - backend will generate PLD/PLDW */
      /* Store rw hint in src2.c.i (0=read, 1=write) */
      SValue rw_hint;
      svalue_init(&rw_hint);
      rw_hint.type.t = VT_INT;
      rw_hint.r = VT_CONST;
      rw_hint.c.i = rw;
      rw_hint.vr = -1;

      tcc_ir_put(tcc_state->ir, TCCIR_OP_PREFETCH, vtop, &rw_hint, NULL);
    }

    /* Pop the address and push void (prefetch returns nothing) */
    vpop();
    type.t = VT_VOID;
    vpush(&type);
    break;
  }
  case TOK_builtin_frame_address:
  case TOK_builtin_return_address:
  {
    int tok1 = tok;
    int level;
    next();
    skip('(');
    level = expr_const();
    if (level < 0)
      tcc_error("%s only takes positive integers", get_tok_str(tok1, 0));
    skip(')');
    type.t = VT_VOID;
    mk_pointer(&type);
#ifdef TCC_TARGET_ARM
    if (level > 0)
    {
      /* ARM Thumb: frame chain walking for level>0 is not supported.
       * Return NULL, which is a valid implementation
       * (GCC torture tests accept NULL for unsupported levels). */
      vpushi(0);
      vtop->type = type;
    }
    else if (tok1 == TOK_builtin_return_address)
    {
      /* level 0: the LR the prologue saved, read off SP */
      vpush_return_address();
    }
    else
    {
      /* __builtin_frame_address(0) is the frame pointer itself */
      tcc_state->force_frame_pointer = 1;
      vset(&type, VT_LOCAL, 0); /* FP value */
    }
#else
#ifdef TCC_TARGET_X86_64
    /* Level 0 through RETURN_ADDRESS, as on ARM: a load of a frame slot
     * looked like a pure function's whole body, and pure_call_cse merged
     * two calls made from different places. */
    if (level == 0 && tok1 == TOK_builtin_return_address)
    {
      vpush_return_address();
      break;
    }
#endif
    /* Non-ARM targets: original chain-walking implementation */
    tcc_state->force_frame_pointer = 1;
    vset(&type, VT_LOCAL, 0); /* local frame */
    while (level--)
    {
#ifdef TCC_TARGET_RISCV64
      vpushi(2 * PTR_SIZE);
      gen_op('-');
#endif
      mk_pointer(&vtop->type);
      indir(); /* -> parent frame */
    }
    if (tok1 == TOK_builtin_return_address)
    {
#ifdef TCC_TARGET_RISCV64
      vpushi(PTR_SIZE);
      gen_op('-');
#else
      vpushi(PTR_SIZE);
      gen_op('+');
#endif
      mk_pointer(&vtop->type);
      indir();
    }
#endif
  }
  break;
#ifdef TCC_TARGET_RISCV64
  case TOK_builtin_va_start:
    parse_builtin_params(0, "ee");
    r = vtop->r & VT_VALMASK;
    if (r == VT_LLOCAL)
      r = VT_LOCAL;
    if (r != VT_LOCAL)
      tcc_error("__builtin_va_start expects a local variable");
    gen_va_start();
    vstore();
    break;
#endif
#ifdef TCC_TARGET_X86_64
#ifdef TCC_TARGET_PE
  case TOK_builtin_va_start:
    parse_builtin_params(0, "ee");
    r = vtop->r & VT_VALMASK;
    if (r == VT_LLOCAL)
      r = VT_LOCAL;
    if (r != VT_LOCAL)
      tcc_error("__builtin_va_start expects a local variable");
    vtop->r = r;
    vtop->type = char_pointer_type;
    vtop->c.i += 8;
    vstore();
    break;
#else
  /* SysV varargs.  va_list is { gp_offset, fp_offset, overflow_arg_area,
   * reg_save_area }[1] (include/tccdefs.h).
   *
   * va_start(ap) is a call to __tcc_va_start(ap): to the optimizer an opaque
   * call that writes through ap; the backend expands it inline, from the
   * prologue's register save area and the named parameters' counts
   * (ir->named_arg_*, ir/gen/params.c).  No such function exists.
   *
   * va_arg(ap, T) is *(T *)__va_arg(ap, class, sizeof(T), alignof(T))
   * (lib/va_list.c): class 0 = next argument GPR, 1 = next xmm, 2 = the
   * overflow area, 3 | sse_mask << 2 a struct passed in registers when they
   * are left (x86_64_struct_eightbytes), any other struct 2. */
  case TOK_builtin_va_start:
  {
    parse_builtin_params(0, "ee");
    vpop(); /* `last` only marks the place */
    if (!nocode_wanted)
    {
      TCCIRState *ir = tcc_state->ir;
      const int call_id = ir->next_call_id++;
      SValue param_num, dest;
      gv(RC_INT);
      svalue_init(&param_num);
      param_num.vr = -1;
      param_num.r = VT_CONST;
      param_num.c.i = TCCIR_ENCODE_PARAM(call_id, 0);
      tcc_ir_put(ir, TCCIR_OP_FUNCPARAMVAL, vtop, &param_num, NULL);
      vpush_helper_func(TOK___tcc_va_start);
      SValue call_id_sv = tcc_ir_svalue_call_id_argc(call_id, 1);
      svalue_init(&dest);
      dest.type.t = VT_VOID;
      dest.r = 0;
      dest.vr = tcc_ir_get_vreg_temp(ir);
      tcc_ir_put(ir, TCCIR_OP_FUNCCALLVOID, vtop, &call_id_sv, &dest);
      vpop(); /* the function */
    }
    vpop(); /* ap */
    vpushi(0);
    vtop->type.t = VT_VOID;
    break;
  }
  case TOK_builtin_va_arg:
  {
    int va_size, va_align, cls, sse_mask;
    parse_builtin_params(0, "et");
    type = vtop->type;
    vpop(); /* vtop = ap */
    va_size = type_size(&type, &va_align);
    if ((type.t & VT_BTYPE) == VT_VOID || va_size < 0)
    {
      char tbuf[256];
      type_to_str(tbuf, sizeof tbuf, &type, NULL);
      tcc_error("second argument to 'va_arg' is of incomplete type '%s'", tbuf);
    }
    if ((type.t & VT_BTYPE) == VT_STRUCT && struct_has_vla_member(&type))
    {
      /* A variably sized struct comes by hidden reference, as gcc passes
       * it: read the pointer (an INTEGER eightbyte), the struct is behind */
      gv(RC_INT);
      vpushi(0);
      vpushi(8);
      vpushi(8);
      gen_builtin_libcall(TOK___va_arg, 4, VT_PTR);
      vtop->type = type;
      mk_pointer(&vtop->type);
      mk_pointer(&vtop->type);
      indir();
      indir();
      break;
    }
    if ((type.t & VT_BTYPE) == VT_STRUCT && x86_64_struct_eightbytes(&type, &sse_mask))
      cls = 3 | sse_mask << 2; /* in registers if they are left (lib/va_list.c) */
    else if (TYPE_IS_X87_LDOUBLE(type.t))
      cls = 2; /* X87 (and COMPLEX_X87): always the overflow area */
    else if ((type.t & VT_COMPLEX) && va_size <= 16)
      /* a float/double complex in SSE eightbytes, an integer one in GPRs
       * (params.c classes them so) */
      cls = 3 | (x86_64_type_is_sse(type.t) ? (va_size > 8 ? 3 : 1) : 0) << 2;
    else if ((type.t & VT_BTYPE) == VT_STRUCT || (type.t & VT_COMPLEX))
      cls = 2;
    else if (x86_64_type_is_sse(type.t))
      cls = 1;
    else
      cls = 0;
    gv(RC_INT);
    vpushi(cls);
    vpushi(va_size);
    vpushi(va_align);
    gen_builtin_libcall(TOK___va_arg, 4, VT_PTR);
    vtop->type = type;
    mk_pointer(&vtop->type);
    indir();
    break;
  }
#endif
#endif

#ifdef TCC_TARGET_ARM
  case TOK_builtin_va_start:
  {
    /* ARM32 __builtin_va_start intrinsic: `ap = <first anonymous argument>`.
     *
     * The AAPCS prologue pushes r0-r3 immediately below the caller's stack
     * arguments, so the whole argument area is contiguous and the first
     * anonymous argument sits at a frame offset the backend already knows:
     *
     *   ap = FP + offset_to_args - 16 + named_reg_bytes + named_stack_bytes
     *
     * `offset_to_args` is only fixed once the prologue's push set is decided,
     * so the address is emitted as a LEA of a PARAM-relative stack slot (the
     * backend folds offset_to_args in via tcc_machine_addr_of_stack_slot) —
     * two instructions instead of a call to __tcc_va_start plus the three
     * frame-metadata stores that helper needed to rediscover the same value. */
    /* C23 7.16.1.4: the second argument of va_start is optional — both
     * `va_start(ap)` and `va_start(ap, last)` are valid.  `last` is only a
     * syntactic marker here (the address comes from the frame layout), so
     * any arguments after the first are parsed and discarded. */
    next(); /* __builtin_va_start */
    skip('(');
    expr_eq();
    convert_parameter_type(&vtop->type); /* same decay 'e' applies in parse_builtin_params */
    while (tok == ',')
    {
      next();
      nocode_wanted++;
      expr_eq();
      vpop(); /* `last` is only a syntactic marker — nothing to evaluate */
      nocode_wanted--;
    }
    skip(')');

    if (!nocode_wanted)
    {
      TCCIRState *ir = tcc_state->ir;
      SValue src, dest;

      svalue_init(&src);
      src.type = char_pointer_type;
      src.r = VT_LOCAL | VT_PARAM;
      src.vr = -1;
      src.c.i = -16 + (ir ? ir->named_arg_reg_bytes + ir->named_arg_stack_bytes : 0);

      svalue_init(&dest);
      dest.type = char_pointer_type;
      dest.r = 0;
      dest.vr = tcc_ir_get_vreg_temp(ir);

      tcc_ir_put(ir, TCCIR_OP_LEA, &src, NULL, &dest);

      /* Push the computed address as a plain vreg value and store it into ap. */
      vpushi(0);
      vtop->type = char_pointer_type;
      vtop->r = 0;
      vtop->vr = dest.vr;
      vtop->c.i = 0;
      vstore();
    }
    vpop(); /* drop the stored value (or `ap` itself under nocode_wanted) */

    vpushi(0);
    vtop->type.t = VT_VOID;
    break;
  }

  case TOK_builtin_va_arg:
  {
    /* ARM32 __builtin_va_arg intrinsic.
     * va_list is now a simple char pointer (GCC-compatible ABI).
     * For normal types:   *(type *)__tcc_va_arg(&ap, sizeof(type), __alignof__(type))
     * For VLA structs:    *(type *)(*(void **)__tcc_va_arg(&ap, sizeof(void*), __alignof__(void*)))
     *
     * VLA structs are passed by invisible reference (a pointer) by the
     * caller, so va_arg reads a 4-byte pointer and dereferences it. */
    parse_builtin_params(0, "et");
    type = vtop->type;
    vpop(); /* pop type placeholder; vtop = ap */

    {
      int type_align_dummy;
      if ((type.t & VT_BTYPE) == VT_VOID || type_size(&type, &type_align_dummy) < 0)
        tcc_error("second argument to 'va_arg' is of incomplete type 'void'");
    }

    int is_vla_struct = ((type.t & VT_BTYPE) == VT_STRUCT) && struct_has_vla_member(&type);
    int va_size, va_align;

    if (is_vla_struct)
    {
      /* VLA struct: read a pointer (4 bytes) from the va arg area */
      va_size = PTR_SIZE;
      va_align = PTR_SIZE;
    }
    else
    {
      int decl_align;
      va_size = type_size(&type, &decl_align);
      va_align = decl_align;
      /* Use AAPCS natural alignment for va_arg — only the alignment
       * coming from fundamental member types counts for double-word
       * alignment, not __attribute__((aligned)) on the struct.  Cap at 8:
       * the caller places an argument of a larger alignment as an 8-aligned
       * split (even register pair + 8-aligned stack bytes — the descriptor
       * builders clamp to 8 for the same reason), so the vararg pointer may
       * only be rounded to 8.  Rounding to the type's full alignment
       * (_Alignas(256) struct) would skip bytes the caller never reserved. */
      va_align = compute_aapcs_natural_alignment(&type);
      /* a struct the caller placed with the smaller of the two (#pragma pack, packed): params.c, callsite */
      if ((type.t & VT_BTYPE) == VT_STRUCT && decl_align < va_align)
        va_align = decl_align;
      if (va_align > 8)
        va_align = 8;
    }

    /* Inline what __tcc_va_arg used to do at runtime:
     *
     *   p  = align_up(ap, max(va_align, 4));
     *   ap = p + ((va_size + 3) & ~3);
     *   result = p
     *
     * `ap` is invariantly 4-byte aligned — va_start lands it on a word
     * boundary and every bump above is a word multiple — so the align step is
     * dead for everything but 8-byte-aligned types, exactly as the helper's
     * `if (align < 4) align = 4` made it.  Emitting this inline replaces a
     * 4-instruction call sequence (address + two constants + bl) per va_arg,
     * and lets the optimizer see the pointer bump instead of an opaque call.
     *
     * vtop is `ap` as an lvalue (its address is never taken here, unlike the
     * old helper form, so `ap` can stay in a register). */
    const int va_step = (va_size + 3) & ~3;

    vdup();     /* [ap_lval, ap_lval] — one copy is the store destination */
    gv(RC_INT); /* [ap_lval, ap_value] */
    /* Reinterpret the pointer as an unsigned word so the mask below is a plain
     * integer op (gen_op would reject `&` on a pointer type). */
    vtop->type.t = VT_INT | VT_UNSIGNED;
    vtop->type.ref = NULL;
    if (va_align > 4)
    {
      vpushi(va_align - 1);
      gen_op('+');
      vpushi(-va_align);
      gen_op('&');
    }

    /* The aligned pointer is va_arg's result; keep it while the incremented
     * value is written back.  gen_op() below defines a fresh vreg for its
     * result, so this snapshot stays valid. */
    SValue va_result = *vtop;

    vpushi(va_step);
    gen_op('+');
    vtop->type = char_pointer_type;
    vstore(); /* ap = p + step; leaves the stored value on the stack */
    vpop();

    vpushv(&va_result);
    vtop->type.t = VT_PTR;
    vtop->type.ref = NULL;

    /* vtop = void* pointing into the va arg area.
     * For VLA struct: the arg area contains a pointer to the actual data.
     * For normal types: the arg area contains the data directly. */
    if (is_vla_struct)
    {
      /* Double indirection: read the data pointer from the va arg area,
       * then dereference it to get the VLA struct data.
       * Equivalent to: *(type *)(*(void **)result) */
      mk_pointer(&vtop->type); /* void* → void** */
      indir();                 /* *(void **) → void* (data ptr), sets VT_LVAL */
      /* Now vtop->type = void* with VT_LVAL: will load the data pointer.
       * Change type to (type *) and dereference to get the struct. */
      vtop->type = type;
      mk_pointer(&vtop->type);
      indir(); /* *(type *) → type with VT_LVAL */
    }
    else
    {
      /* Simple: *(type *)result */
      vtop->type = type;
      mk_pointer(&vtop->type);
      indir();
    }

    vtop->type = type;
    break;
  }
#endif

#ifdef TCC_TARGET_ARM64
  case TOK_builtin_va_start:
  {
    parse_builtin_params(0, "ee");
    // xx check types
    gen_va_start();
    vpushi(0);
    vtop->type.t = VT_VOID;
    break;
  }
  case TOK_builtin_va_arg:
  {
    parse_builtin_params(0, "et");
    type = vtop->type;
    vpop();
    // xx check types
    gen_va_arg(&type);
    vtop->type = type;
    break;
  }
  case TOK___arm64_clear_cache:
  {
    parse_builtin_params(0, "ee");
    gen_clear_cache();
    vpushi(0);
    vtop->type.t = VT_VOID;
    break;
  }
#endif

  /* __builtin_object_size(ptr, type) — compute remaining bytes from ptr to end
   * of its enclosing object.  Returns (size_t)-1 when the size cannot be
   * determined at compile time. */
  case TOK_builtin_object_size:
  case TOK_builtin_dynamic_object_size:
  case TOK_builtin___memcpy_chk:
  case TOK_builtin___memmove_chk:
  case TOK_builtin___memset_chk:
  case TOK_builtin___mempcpy_chk:
  case TOK_builtin___strcpy_chk:
  case TOK_builtin___stpcpy_chk:
  case TOK_builtin___strcat_chk:
  case TOK_builtin___strncpy_chk:
  case TOK_builtin___stpncpy_chk:
  case TOK_builtin___strncat_chk:
  case TOK_builtin___sprintf_chk:
  case TOK_builtin___snprintf_chk:
  case TOK_builtin___vsprintf_chk:
  case TOK_builtin___vsnprintf_chk:
  case TOK_builtin_abort:
  case TOK_builtin_malloc:
  case TOK_builtin_free:
  case TOK_builtin_calloc:
  case TOK_builtin_realloc:
  case TOK_builtin_ffs:
  case TOK_builtin_ffsl:
  case TOK_builtin_ffsll:
  case TOK_builtin_clzll:
  case TOK_builtin_ctzll:
  case TOK_builtin_popcount:
  case TOK_builtin_popcountl:
  case TOK_builtin_popcountll:
  case TOK_builtin_parity:
  case TOK_builtin_parityl:
  case TOK_builtin_parityll:
    unary_builtin_chk();
    break;

  /* 32-bit clz/ctz: when the core encodes CLZ/RBIT, emit the instructions
   * instead of calling __clzsi2/__ctzsi2.  `long` is 32-bit here, so the `l`
   * variants share the path; the `ll` variants stay with the helper above. */
  case TOK_builtin_clz:
  case TOK_builtin_clzl:
  case TOK_builtin_ctz:
  case TOK_builtin_ctzl:
  {
    if (!tcc_state->ir || !tcc_machine_has_bit_ops())
    {
      unary_builtin_chk();
      break;
    }
    int want_ctz = (tok == TOK_builtin_ctz || tok == TOK_builtin_ctzl);
    parse_builtin_params(0, "e");
    inline_subst_const_arg(vtop);
    CType uint_type;
    uint_type.t = VT_INT | VT_UNSIGNED;
    uint_type.ref = NULL;
    gen_cast(&uint_type);
    if ((vtop->r & (VT_VALMASK | VT_LVAL)) == VT_CONST && !(vtop->r & VT_SYM))
    {
      /* clz(0) and ctz(0) are undefined; leave those to the instruction. */
      uint32_t cval = (uint32_t)vtop->c.i;
      if (cval != 0)
      {
        int folded = want_ctz ? __builtin_ctz(cval) : __builtin_clz(cval);
        vtop--;
        vpushi(folded);
        break;
      }
    }
    if (want_ctz)
      gen_bitop1(TCCIR_OP_RBIT);
    gen_bitop1(TCCIR_OP_CLZ);
    vtop->type.t = VT_INT; /* __builtin_clz/ctz return int */
    break;
  }

  /* String and memory builtins - redirect to library functions */
  case TOK_builtin_strlen:
  case TOK_builtin_strcpy:
  case TOK_builtin_strncpy:
  case TOK_builtin_strcat:
  case TOK_builtin_strncat:
  case TOK_builtin_strcmp:
  case TOK_builtin_strncmp:
  case TOK_builtin_memcpy:
  case TOK_builtin_memmove:
  case TOK_builtin_memset:
  case TOK_builtin_bzero:
  case TOK_builtin_memcmp:
  case TOK_builtin_memcmp_eq:
  case TOK_builtin_memchr:
  case TOK_builtin_strchr:
  case TOK_builtin_strrchr:
  case TOK_builtin_strstr:
  case TOK_builtin_strpbrk:
  case TOK_builtin_strspn:
  case TOK_builtin_strcspn:
  case TOK_builtin_strnlen:
  case TOK_builtin_mempcpy:
  case TOK_builtin_stpcpy:
  case TOK_builtin_stpncpy:
  case TOK_builtin_fputs:
  case TOK_builtin_fprintf:
  {
    /* Map builtin to corresponding library function name */
    const char *func_name;
    CType *func_type = &func_old_type;
    int proto = LC_NONE;
    switch (tok)
    {
    case TOK_builtin_strlen:
      func_name = "strlen";
      proto = LC_s_P;
      func_type = &func_old_size_t_type;
      break;
    case TOK_builtin_strcpy:
      func_name = "strcpy";
      proto = LC_c_pP;
      func_type = &func_old_char_pointer_type;
      break;
    case TOK_builtin_strncpy:
      func_name = "strncpy";
      proto = LC_c_pPs;
      func_type = &func_old_char_pointer_type;
      break;
    case TOK_builtin_strcat:
      func_name = "strcat";
      proto = LC_c_pP;
      func_type = &func_old_char_pointer_type;
      break;
    case TOK_builtin_strncat:
      func_name = "strncat";
      proto = LC_c_pPs;
      func_type = &func_old_char_pointer_type;
      break;
    case TOK_builtin_strcmp:
      func_name = "strcmp";
      proto = LC_i_PP;
      break;
    case TOK_builtin_strncmp:
      func_name = "strncmp";
      proto = LC_i_PPs;
      break;
    case TOK_builtin_memcpy:
      func_name = "memcpy";
      proto = LC_p_pPs;
      func_type = &func_old_void_pointer_type;
      break;
    case TOK_builtin_memmove:
      func_name = "memmove";
      proto = LC_p_pPs;
      func_type = &func_old_void_pointer_type;
      break;
    case TOK_builtin_memset:
      func_name = "memset";
      proto = LC_p_pis;
      func_type = &func_old_void_pointer_type;
      break;
    case TOK_builtin_bzero:
      func_name = "bzero";
      proto = LC_v_ps;
      func_type = &func_old_void_type;
      break;
    case TOK_builtin_memcmp:
      func_name = "memcmp";
      proto = LC_i_PPs;
      break;
    case TOK_builtin_memcmp_eq:
      func_name = "__builtin_memcmp_eq";
      proto = LC_i_PPs;
      break;
    case TOK_builtin_memchr:
      func_name = "memchr";
      proto = LC_p_Pis;
      func_type = &func_old_void_pointer_type;
      break;
    case TOK_builtin_strchr:
      func_name = "strchr";
      proto = LC_c_Pi;
      func_type = &func_old_char_pointer_type;
      break;
    case TOK_builtin_strrchr:
      func_name = "strrchr";
      proto = LC_c_Pi;
      func_type = &func_old_char_pointer_type;
      break;
    case TOK_builtin_strstr:
      func_name = "strstr";
      proto = LC_c_PP;
      func_type = &func_old_char_pointer_type;
      break;
    case TOK_builtin_strpbrk:
      func_name = "strpbrk";
      proto = LC_c_PP;
      func_type = &func_old_char_pointer_type;
      break;
    case TOK_builtin_strspn:
      func_name = "strspn";
      proto = LC_s_PP;
      func_type = &func_old_size_t_type;
      break;
    case TOK_builtin_strcspn:
      func_name = "strcspn";
      proto = LC_s_PP;
      func_type = &func_old_size_t_type;
      break;
    case TOK_builtin_strnlen:
      func_name = "strnlen";
      proto = LC_s_Ps;
      func_type = &func_old_size_t_type;
      break;
    case TOK_builtin_mempcpy:
      func_name = "mempcpy";
      proto = LC_p_pPs;
      func_type = &func_old_void_pointer_type;
      break;
    case TOK_builtin_stpcpy:
      func_name = "stpcpy";
      proto = LC_c_pP;
      func_type = &func_old_char_pointer_type;
      break;
    case TOK_builtin_stpncpy:
      func_name = "stpncpy";
      proto = LC_c_pPs;
      func_type = &func_old_char_pointer_type;
      break;
    case TOK_builtin_fputs:
      func_name = "fputs";
      break;
    case TOK_builtin_fprintf:
      func_name = "fprintf";
      break;
    default:
      func_name = NULL;
      break;
    }
    if (func_name)
    {
      int func_tok = tok_alloc_const(func_name);
      Sym *lib = library_call_sym(func_tok, func_type);
      /* the arguments are converted to the parameters: the program's own
         prototype, or the library's */
      CType *called = func_type;
      if ((lib->type.t & VT_BTYPE) == VT_FUNC && lib->type.ref->f.func_type != FUNC_OLD)
        called = &lib->type;
      else if (proto != LC_NONE)
        called = &libcall_protos[proto];
      vpushsym(called, lib);
    }
    /* Consume the builtin token; the caller will handle the following '(' */
    next();
    break;
  }

  case TOK_builtin_ilogb:
  {
    CType dt;
    parse_builtin_params(0, "e");
    dt.t = VT_DOUBLE;
    dt.ref = NULL;
    gen_cast(&dt);
    gen_builtin_libcall(tok_alloc_const("ilogb"), 1, VT_INT);
    break;
  }

  /* atomic operations */
  case TOK___atomic_store:
  case TOK___atomic_load:
  case TOK___atomic_load_n:
  case TOK___atomic_exchange:
  case TOK___atomic_compare_exchange:
  case TOK___atomic_fetch_add:
  case TOK___atomic_fetch_sub:
  case TOK___atomic_fetch_or:
  case TOK___atomic_fetch_xor:
  case TOK___atomic_fetch_and:
  case TOK___atomic_fetch_nand:
  case TOK___atomic_add_fetch:
  case TOK___atomic_sub_fetch:
  case TOK___atomic_or_fetch:
  case TOK___atomic_xor_fetch:
  case TOK___atomic_and_fetch:
  case TOK___atomic_nand_fetch:
  case TOK___atomic_store_n:
  case TOK___atomic_exchange_n:
  case TOK___atomic_compare_exchange_n:
    parse_atomic(tok);
    uv_effects++, uv_last = UV_EFFECT; /* -Wunused-value */
    break;

  case TOK_LAND:
    if (!gnu_ext)
      goto tok_identifier;
    next();
    /* allow to take the address of a label */
    if (tok < TOK_UIDENT)
      expect("label identifier");
    s = label_find(tok);
    if (!s)
    {
      s = label_push(&global_label_stack, tok, LABEL_FORWARD);
    }
    else
    {
      if (s->r == LABEL_DECLARED)
        s->r = LABEL_FORWARD;
    }
    /* Mark that this label's address is taken (&&label). In IR mode, the
       symbol definition is deferred until after code generation when the
       final code offsets are known.
       Use -3 as special marker (distinct from valid ELF indices >= 0,
       and from -1/-2 used for type descriptors and struct definitions).
       Only set if not already marked/having an ELF symbol. */
    s->ymod |= SYM_UNUSED_REF; /* -Wunused-label */
    if (s->c <= 0)
      s->c = -3; /* LABEL_ADDR_TAKEN marker */
    func_has_label_addr = 1;
    if (tcc_state->ir)
    {
      tcc_state->ir->func_has_label_addr = 1; /* mirror for the IR layer (regalloc) */
      if (s->r == LABEL_DEFINED && s->jind >= 0)
      {
        if (s->jind < tcc_state->ir->next_instruction_index)
          tcc_state->ir->compact_instructions[s->jind].is_jump_target = 1;
        else if (s->jind == tcc_state->ir->next_instruction_index)
          tcc_state->ir->next_insn_is_jump_target = 1;
      }
    }
    if ((s->type.t & VT_BTYPE) != VT_PTR)
    {
      s->type.t = VT_VOID;
      mk_pointer(&s->type);
      s->type.t |= VT_STATIC;
    }
    vpushsym(&s->type, s);
    next();
    break;

  case TOK_GENERIC:
    unary_generic();
    break;
  // special qnan , snan and infinity values
  case TOK___NAN__:
    n = 0x7fc00000;
  special_math_val:
    vpushi(n);
    vtop->type.t = VT_FLOAT;
    next();
    break;
  case TOK___SNAN__:
    n = 0x7f800001;
    goto special_math_val;
  case TOK___INF__:
    n = 0x7f800000;
    goto special_math_val;

  case TOK_true:
  case TOK_false:
    /* C23: constants of type bool; identifiers before */
    if (!TCC_C23(tcc_state))
      goto tok_identifier;
    vpushi(tok == TOK_true);
    vtop->type.t = VT_BOOL;
    next();
    break;
  case TOK_nullptr:
    /* C23: the null pointer constant (nullptr_t taken as void *); yasc's
       only spelling of it, in a yasc file under -ccompat too */
    if (!TCC_C23(tcc_state))
      goto tok_identifier;
    {
      CType pt;
      pt.t = VT_VOID;
      pt.ref = NULL;
      mk_pointer(&pt);
      vpushi(0);
      vtop->type = pt;
    }
    next();
    break;

  default:
  tok_identifier:
    if (tok < TOK_UIDENT)
      tcc_error("expression expected before '%s'", get_tok_str(tok, &tokc));
    t = tok;
    next();
    uv_ident = t; /* -Wunused-value: a name, not a builtin unary() expands */
    /* Inline-eval overlay: if we're inside try_inline_const_eval and t is
     * a parameter token, push the caller's SValue directly. This preserves
     * the original sym reference + offset + type, which is essential for
     * VT_SYM pointer args so that `*p` can fold to the underlying global's
     * initializer later in the body. */
    if (tcc_state->inline_eval_overlay_n > 0)
    {
      int oi2;
      for (oi2 = 0; oi2 < tcc_state->inline_eval_overlay_n; oi2++)
      {
        if (tcc_state->inline_eval_overlay_tok[oi2] == t)
        {
          vpushv(&tcc_state->inline_eval_overlay_sv[oi2]);
          if (objsize_ctx)
            objsize_param(); /* the caller's argument: not looked at */
          break;
        }
      }
      if (oi2 < tcc_state->inline_eval_overlay_n)
        break;
    }
    s = sym_find(t);
    /* A parent local that the nested function captures hides a same-named
     * global; only a symbol declared in the nested function's own scopes
     * (local_stack) takes precedence over the capture. */
    if (s && !IS_ASM_SYM(s) && tcc_state->current_nested_func && tcc_state->current_nested_func->nb_captured > 0 &&
        !sym_find2(local_stack, t))
    {
      NestedFunc *cnf = tcc_state->current_nested_func;
      for (int ci = 0; ci < cnf->nb_captured; ci++)
        if (cnf->captured_tokens[ci] == t)
        {
          s = NULL;
          break;
        }
    }
    if (yasc_alias_file_tok)
    {
      /* yasc: an alias's target is not a local of the name */
      if (t == yasc_alias_file_tok)
      {
        s = sym_find(t);
        while (s && s->sym_scope)
          s = s->prev_tok;
      }
      yasc_alias_file_tok = 0;
    }
    /* yasc: `TAG.method`, a struct's method through its tag (decl/method.c) */
    if (tok == '.' && (!s || IS_ASM_SYM(s) || (s->type.t & VT_TYPEDEF)))
    {
      Sym *m = yasc_method_static(t, s && !IS_ASM_SYM(s) ? s : NULL);
      if (m)
      {
        s = m;
        t = m->v;
      }
    }
    if (!s || IS_ASM_SYM(s))
    {
      /* Check if this identifier is a captured variable from an enclosing function */
      NestedFunc *nf = tcc_state->current_nested_func;
      if (nf && nf->nb_captured > 0)
      {
        /* Search captured_offsets for matching token */
        for (int i = 0; i < nf->nb_captured; i++)
        {
          if (nf->captured_tokens[i] == t)
          {
            /* Found a match - create a fake symbol for this captured variable.
             * Access goes through R10 (static chain). */
            s = sym_malloc();
            memset(s, 0, sizeof(*s));
            s->v = t;
            s->type = nf->captured_types[i]; /* Use actual captured variable type */
            s->r = VT_LOCAL | VT_LVAL;       /* LOCAL + LVAL so it works as both value and assignment target */
            /* The capture's own offset range in this frame (gen_function);
             * codegen maps it onto the parent's offset through the chain. */
            s->c = tcc_state->ir && i < tcc_state->ir->captured_count ? tcc_state->ir->captures[i].vbase : nf->captured_offsets[i];
            if (nf->captured_overalign[i])
            {
              s->r = VT_LLOCAL | VT_LVAL;
              s->a.aligned = nf->captured_overalign[i];
            }
            s->vreg = -1;                    /* No vreg in nested function's IR — pure stack offset via chain */
            s->sym_scope = 0;
            nested_track_captured_sym(s);
            goto found_captured_var;
          }
        }
      }

      const char *name = get_tok_str(t, NULL);
      yasc_ns_undeclared(t); /* a module's export, not named by its module */
      if (tok != '(')
        tcc_undeclared(t, name); /* once per function (core/recover.c) */
      /* for simple function calls, we tolerate undeclared
         external reference to int() function */
      tcc_warning_once(warn_implicit_function_declaration, "implicit declaration of function '%s'", name);
      s = external_global_sym(t, &func_old_type);
    }
  found_captured_var:
    if (s->a.attr_facts)
      attr_deprecated_use(s); /* -Wdeprecated-declarations */
    if (tcc_state->unused_on)
      unused_mention(s);

    r = s->r;
    /* A symbol that has a register is a local register variable,
       which starts out as VT_LOCAL value.  */
    if ((r & VT_VALMASK) < VT_CONST)
    {
      // parameter is always a local value
      if (!(r & VT_PARAM))
      {
        r = (r & ~VT_VALMASK) | VT_LOCAL;
      }
    }

    vset(&s->type, r, s->c);
    /* Point to s as backpointer (even without r&VT_SYM).
       Will be used by at least the x86 inline asm parser for
       regvars.  */
    vtop->sym = s;
    vtop->vr = s->vreg;
    /* a global owned pointer (or handle): -Wlifetime follows it as a member
       of its global, the whole of it */
    if (tcc_state->ir && tcc_state->ir->lt_on && !nocode_wanted &&
        (r & (VT_VALMASK | VT_LVAL | VT_SYM)) == (VT_CONST | VT_LVAL | VT_SYM) &&
        ((s->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR || type_is_handle(&s->type)) &&
        (type_yasc(&s->type) & YASC_OWNED) && !(type_yasc(&s->type) & YASC_UNCHECKED))
      tcc_ir_lt_note_gmember(tcc_state->ir, s, 0, s->v, 0,
                             LT_MEMBER_OWNED | LT_MEMBER_WHOLE | (type_is_handle(&s->type) ? LT_MEMBER_HANDLE : 0) |
                                 (!(type_yasc(&s->type) & YASC_MAYBE) ? LT_MEMBER_NOTMAYBE : 0),
                             0, 0);
    if ((r & VT_VALMASK) == VT_LLOCAL)
      overaligned_local_lvalue(s);
    else if (objsize_ctx)
      objsize_ident(s); /* a followed allocation, a VLA (builtin/objsize.c) */
    /* An old-style definition with a prototype in scope is called (and its
     * address typed) as the prototype says. */
    if ((s->type.t & VT_BTYPE) == VT_FUNC && s->type.ref->f.func_type == FUNC_OLD && sym_first(s->type.ref))
    {
      const SymLocalFacts *facts = sym_facts_peek(s);
      if (facts && facts->knr_proto)
        vtop->type.ref = facts->knr_proto;
    }

    /* A designator not called right here decays to a pointer (return g,
     * fp = g, an argument): an always_inline body then needs a real symbol,
     * as for `&g`.  `(g)(x)` stays conservative and keeps the body too. */
    if ((s->type.t & VT_BTYPE) == VT_FUNC && tok != '(' && s->type.ref && s->type.ref->f.func_alwinl)
      s->type.ref->f.func_outofline_needed = 1;

    /* A captured array: its address comes through the static chain, taken
     * here.  It stays an array (sizeof, &) and decays where any other does. */
    if ((vtop->type.t & VT_ARRAY) && (vtop->r & VT_LVAL))
      gaddrof();

    if (r & VT_SYM)
    {
      vtop->c.i = 0;

      /* Fold reads from const-qualified scalar globals with known initializers.
       * If the variable is const (not volatile), has a simple scalar type,
       * and the initializer data is available in the section, replace the
       * lvalue reference with the compile-time constant value. This is needed
       * even at -O0 for constant-evaluation contexts such as static
       * initializers.  Not in an unevaluated operand (sizeof/typeof/
       * _Generic/__auto_type): there the declared type, qualifiers included,
       * is what is being asked for. */
      if (!unevaluated_operand && (s->type.t & VT_CONSTANT) && !(s->type.t & VT_VOLATILE) && !(s->type.t & VT_ARRAY) && !(s->type.t & VT_VLA) &&
          !(s->type.t & VT_COMPLEX) &&
          (s->type.t & VT_BTYPE) != VT_FUNC && (s->type.t & VT_BTYPE) != VT_STRUCT &&
          (s->type.t & VT_BTYPE) != VT_PTR && s->c > 0 && !s->a.tentative &&
          !(MAYBE_ERRUNION(&s->type) && type_is_slice(&s->type))) /* (its pointer is a relocation) */
      {
        ElfSym *esym = elfsym(s);
        if (esym && esym->st_shndx != SHN_UNDEF && esym->st_shndx != SHN_COMMON &&
            esym->st_shndx < tcc_state->nb_sections)
        {
          Section *sec = tcc_state->sections[esym->st_shndx];
          int btype = s->type.t & VT_BTYPE;
          int align;
          int sz = type_size(&s->type, &align);
          /* A relocation over the bytes read (e.g. an integer initialised
           * with an address, `(uintptr_t)&x`) means sec->data holds only
           * the relocation addend, not the value the linker writes.
           * Refuse the fold and let the ordinary load read it. */
          int relocated = 0;
          if (sec && sec->reloc)
          {
            ElfW_Rel *rel;
            for_each_elem(sec->reloc, 0, rel, ElfW_Rel)
            {
              if (rel->r_offset + 4 > esym->st_value && rel->r_offset < esym->st_value + (unsigned long)sz)
              {
                relocated = 1;
                break;
              }
            }
          }
          if (sec && sec->data && sz > 0 && !relocated && !label_diff_pending(sec, esym->st_value, sz) &&
              esym->st_value + sz <= sec->data_offset)
          {
            const unsigned char *ptr = sec->data + esym->st_value;
            if (btype == VT_DOUBLE || btype == VT_LDOUBLE)
            {
              double val;
              memcpy(&val, ptr, sizeof(double));
              vtop->c.d = val;
#if LDOUBLE_SIZE == 16
              if (TYPE_IS_X87_LDOUBLE(btype))
              {
                memset(&vtop->c, 0, sizeof vtop->c);
                memcpy(&vtop->c.ld, ptr, 10);
              }
#endif
              vtop->r = VT_CONST;
              vtop->type.t = s->type.t & ~(VT_CONSTANT | VT_VOLATILE | VT_STORAGE);
              /* Preserve sym so &var can restore lvalue form if needed */
              vtop->vr = -1;
            }
            else if (btype == VT_FLOAT)
            {
              float val;
              memcpy(&val, ptr, sizeof(float));
              vtop->c.f = val;
              vtop->r = VT_CONST;
              vtop->type.t = s->type.t & ~(VT_CONSTANT | VT_VOLATILE | VT_STORAGE);
              /* Preserve sym so &var can restore lvalue form if needed */
              vtop->vr = -1;
            }
            else if (btype == VT_LLONG)
            {
              int64_t val;
              memcpy(&val, ptr, sizeof(int64_t));
              vtop->c.i = val;
              vtop->r = VT_CONST;
              vtop->type.t = s->type.t & ~(VT_CONSTANT | VT_VOLATILE | VT_STORAGE);
              /* Preserve sym so &var can restore lvalue form if needed */
              vtop->vr = -1;
            }
            else if (btype == VT_INT || btype == VT_BYTE || btype == VT_SHORT || btype == VT_BOOL)
            {
              int64_t val = 0;
              memcpy(&val, ptr, sz);
              /* Sign-extend for signed types */
              if (!(s->type.t & VT_UNSIGNED) && sz < 8)
              {
                int shift = (8 - sz) * 8;
                val = (int64_t)(val << shift) >> shift;
              }
              vtop->c.i = val;
              vtop->r = VT_CONST;
              vtop->type.t = s->type.t & ~(VT_CONSTANT | VT_VOLATILE | VT_STORAGE);
              /* Preserve sym so &var can restore lvalue form if needed */
              vtop->vr = -1;
            }
          }
        }
      }

#ifdef TCC_TARGET_PE
      if (s->a.dllimport)
      {
        mk_pointer(&vtop->type);
        vtop->r |= VT_LVAL;
        indir();
      }
#endif
    }
    else if (r == VT_CONST && IS_ENUM_VAL(s->type.t))
    {
      vtop->c.i = sym_enum_val(s);
    }

    /* Implicit function-to-pointer: if a nested function name is used in
     * a non-call context (next token is NOT '('), it needs a trampoline. */
    if (s->a.nested_func && tok != '(')
      setup_nested_func_trampoline(s);

    break;
  }
  return 0;
}
