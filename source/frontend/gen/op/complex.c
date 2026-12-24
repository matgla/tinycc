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

/* complex.c -- _Complex arithmetic, comparison and conjugation lowering.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

/* Decompose complex integer == / != into component-wise comparisons.
 *
 * Stack on entry:  [... lhs rhs]   (both have VT_COMPLEX set, integer base types)
 * Stack on exit:   [... result]    (int 0 or 1)
 *
 * For !=: (__real__ a != __real__ b) || (__imag__ a != __imag__ b)
 * For ==: (__real__ a == __real__ b) && (__imag__ a == __imag__ b)
 *
 * We avoid the usual arithmetic promotion to _Complex int because the runtime
 * cast from _Complex char/short to _Complex int is not implemented (it would
 * need to unpack/repack the components).  Instead we compare each component
 * individually, promoting component types via the normal integer rules.
 */
/* Sign-extend a masked constant part from `shift` bits when the operand's
 * element type is signed, so a narrow negative part (e.g. -1 from a
 * _Complex short) is not zero-extended to 65535 before comparison. */
static uint64_t sign_extend_part(uint64_t v, int shift, int is_unsigned)
{
  if (is_unsigned || shift <= 0 || shift >= 64)
    return v;
  return (uint64_t)((int64_t)(v << (64 - shift)) >> (64 - shift));
}

void gen_complex_int_cmp(int op)
{
  int l_cplx = (vtop[-1].type.t & VT_COMPLEX) != 0;
  int r_cplx = (vtop[0].type.t & VT_COMPLEX) != 0;
  int lbt = vtop[-1].type.t & VT_BTYPE;
  int rbt = vtop[0].type.t & VT_BTYPE;
  int l_elem = btype_size(lbt);
  int r_elem = btype_size(rbt);

  int l_const = (vtop[-1].r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;
  int r_const = (vtop[0].r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;

  /* Extract constant component values via the packed representation:
   * _Complex char packs as (imag << 8 | real) in 16 bits,
   * _Complex int  packs as (imag << 32 | real) in 64 bits, etc. */
  SValue saved_rhs;
  uint64_t l_real_c = 0, l_imag_c = 0, r_real_c = 0, r_imag_c = 0;

  if (r_const)
  {
    int shift = r_elem * 8;
    uint64_t mask = (shift >= 64) ? ~0ULL : (1ULL << shift) - 1;
    int unsign = (vtop[0].type.t & VT_UNSIGNED) != 0;
    r_real_c = sign_extend_part(vtop[0].c.i & mask, shift, unsign);
    r_imag_c = (!r_cplx || shift >= 64)
                   ? 0
                   : sign_extend_part((vtop[0].c.i >> shift) & mask, shift, unsign);
  }
  if (l_const)
  {
    int shift = l_elem * 8;
    uint64_t mask = (shift >= 64) ? ~0ULL : (1ULL << shift) - 1;
    int unsign = (vtop[-1].type.t & VT_UNSIGNED) != 0;
    l_real_c = sign_extend_part(vtop[-1].c.i & mask, shift, unsign);
    l_imag_c = (!l_cplx || shift >= 64)
                   ? 0
                   : sign_extend_part((vtop[-1].c.i >> shift) & mask, shift, unsign);
  }

  /* Save SValues so we can push them again after popping.
   * For lvalues this is safe because they reference memory, not registers. */
  saved_rhs = *vtop;

  /* Pop rhs */
  vpop();
  /* Stack: [... lhs] */

  /* --- Compare real parts --- */
  /* Push real(lhs) */
  if (l_const)
  {
    vpop(); /* remove lhs */
    vpush64(VT_INT, l_real_c);
  }
  else
  {
    if (l_cplx)
      vdup(); /* [... lhs lhs_copy] */
    /* Change copy to base scalar type (strips VT_COMPLEX, keeps lvalue) */
    vtop->type.t = (vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX) | lbt;
  }

  /* Push real(rhs) */
  if (r_const)
  {
    vpush64(VT_INT, r_real_c);
  }
  else
  {
    vpushv(&saved_rhs);
    vtop->type.t = (vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX) | rbt;
  }

  /* Compare real parts (normal integer promotion handles char→int etc.) */
  gen_op(op);

  /* Stack: [... lhs result_real]  (if l_cplx && !l_const)
   *    or: [... result_real]      (otherwise) */

  if (!l_const && l_cplx)
    vswap(); /* [... result_real lhs] */

  /* --- Compare imaginary parts --- */
  /* Push imag(lhs) */
  if (l_const)
  {
    vpush64(VT_INT, l_imag_c);
  }
  else if (!l_cplx)
  {
    vpushi(0);
  }
  else
  {
    /* The original lhs is still on the vstack as an lvalue.
     * Strip VT_COMPLEX so the load uses the base type size,
     * then use incr_offset to advance to the imaginary component.
     * incr_offset takes the address, adds the offset, and re-marks
     * the result as an lvalue — this properly generates an ADD in the IR. */
    vtop->type.t = (vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX) | lbt;
    if (l_elem > 0)
      incr_offset(l_elem);
  }

  /* Push imag(rhs) */
  if (r_const)
  {
    vpush64(VT_INT, r_imag_c);
  }
  else if (!r_cplx)
  {
    vpushi(0);
  }
  else
  {
    vpushv(&saved_rhs);
    vtop->type.t = (vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX) | rbt;
    if (r_elem > 0)
      incr_offset(r_elem);
  }

  /* Compare imaginary parts */
  gen_op(op);

  /* Stack: [... result_real result_imag] */

  /* Combine: && for EQ  (both must match),  || for NE  (either differs) */
  gen_op(op == TOK_EQ ? '&' : '|');
}

/* Split a constant _Complex int operand (packed as real in the low word,
 * imag in the high word at the operand's own element width) into the two
 * components as doubles, each with the element type's sign.  A scalar (non
 * VT_COMPLEX) integer keeps imag = 0: only the low part is its value. */
static void cplx_int_const_to_double(const SValue *sv, int elem_size, double *re, double *im)
{
  int shift = elem_size * 8;
  uint64_t mask = (shift >= 64) ? ~0ULL : ((1ULL << shift) - 1);
  uint64_t re_u = sv->c.i & mask;
  uint64_t im_u = (shift >= 64) ? 0 : ((sv->c.i >> shift) & mask);
  int unsign = (sv->type.t & VT_UNSIGNED) != 0;
  *im = 0.0;
  if (unsign)
    *re = (double)re_u;
  else if (shift < 64)
  {
    uint64_t sign = 1ULL << (shift - 1);
    *re = (double)(int64_t)((re_u ^ sign) - sign);
  }
  else
    *re = (double)(int64_t)re_u;
  if (shift < 64 && unsign)
    *im = (double)im_u;
  else if (shift < 64)
  {
    uint64_t sign = 1ULL << (shift - 1);
    *im = (double)(int64_t)((im_u ^ sign) - sign);
  }
}

/* Decompose complex floating-point == / != into component-wise comparisons.
 *
 * Stack on entry:  [... lhs rhs]   (both have VT_COMPLEX set, float base types)
 * Stack on exit:   [... result]    (int 0 or 1)
 *
 * For !=: (__real__ a != __real__ b) || (__imag__ a != __imag__ b)
 * For ==: (__real__ a == __real__ b) && (__imag__ a == __imag__ b)
 *
 * Complex float: real at offset 0 (4B), imag at offset 4 (4B).
 * Complex double: real at offset 0 (8B), imag at offset 8 (8B).
 */
static void gen_complex_float_materialize(void); /* defined below */

void gen_complex_float_cmp(int op)
{
  int l_cplx = (vtop[-1].type.t & VT_COMPLEX) != 0;
  int r_cplx = (vtop[0].type.t & VT_COMPLEX) != 0;
  int l_bt = vtop[-1].type.t & VT_BTYPE;
  int r_bt = vtop[0].type.t & VT_BTYPE;
  /* An integer complex operand (compared with a floating one) has its own
   * element size: a _Complex long long's imaginary part is 8 bytes in. */
  int l_elem_size = is_float(l_bt) ? CPLX_FP_ELEM_SIZE(l_bt) : btype_size(l_bt);
  int r_elem_size = is_float(r_bt) ? CPLX_FP_ELEM_SIZE(r_bt) : btype_size(r_bt);

  int l_const = (vtop[-1].r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;
  int r_const = (vtop[0].r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;

  /* The component decomposition below reads the imaginary half through
   * incr_offset(), which takes the operand's address.  A register-value
   * complex operand (a `?:` result, a call result) has none, so materialize
   * each side to a held frame slot first, as gen_complex_float_arith and
   * gen_complex_float_mul do. */
  vswap();
  gen_complex_float_materialize();
  vswap();
  gen_complex_float_materialize();

  /* Extract constant float/double component values.
   * Use each operand's OWN base type for extraction. */
  CValue l_real_cv, l_imag_cv, r_real_cv, r_imag_cv;
  int l_push_bt = l_bt, r_push_bt = r_bt;
  memset(&l_real_cv, 0, sizeof(CValue));
  memset(&l_imag_cv, 0, sizeof(CValue));
  memset(&r_real_cv, 0, sizeof(CValue));
  memset(&r_imag_cv, 0, sizeof(CValue));

  if (r_const)
  {
    if (!is_float(r_bt))
    {
      /* Integer operand promoted to complex: real = cast to double, imag = 0.
       * A _Complex int constant carries BOTH parts packed in c.i (real lo,
       * imag hi at the operand's element width); converting the whole word
       * to the real part lost the imaginary half (`a == 3+4i` compared
       * against 17179869187+0i). */
      r_push_bt = VT_DOUBLE;
      if (r_cplx)
        cplx_int_const_to_double(vtop, r_elem_size, &r_real_cv.d, &r_imag_cv.d);
      else
        r_real_cv.d = (vtop[0].type.t & VT_UNSIGNED)
                          ? (double)(r_elem_size < 8 ? ((uint64_t)vtop[0].c.i & ((1ULL << (r_elem_size * 8)) - 1))
                                                     : (uint64_t)vtop[0].c.i)
                          : (double)(int64_t)vtop[0].c.i;
    }
    else if (!r_cplx)
    {
      if (r_bt == VT_FLOAT)
        r_real_cv.f = vtop[0].c.f;
#if LDOUBLE_SIZE == 16
      else if (TYPE_IS_X87_LDOUBLE(r_bt))
        r_real_cv.ld = vtop[0].c.ld;
#endif
      else
        r_real_cv.d = vtop[0].c.d;
    }
    else if (r_bt == VT_FLOAT)
    {
      union
      {
        float f;
        uint32_t u;
      } a, b;
      a.u = (uint32_t)(vtop[0].c.i & 0xFFFFFFFF);
      b.u = (uint32_t)(vtop[0].c.i >> 32);
      r_real_cv.f = a.f;
      r_imag_cv.f = b.f;
    }
#if LDOUBLE_SIZE == 16
    else if (TYPE_IS_X87_LDOUBLE(r_bt))
    {
      r_real_cv.ld = vtop[0].c.cplx_ld[0];
      r_imag_cv.ld = vtop[0].c.cplx_ld[1];
    }
#endif
    else
    {
      memcpy(&r_real_cv.d, &vtop[0].c, 8);
      memcpy(&r_imag_cv.d, (char *)&vtop[0].c + 8, 8);
    }
  }
  if (l_const)
  {
    if (!is_float(l_bt))
    {
      /* Integer operand promoted to complex: see the rhs branch above --
       * a _Complex int constant must be split into its packed halves. */
      l_push_bt = VT_DOUBLE;
      if (l_cplx)
        cplx_int_const_to_double(vtop - 1, l_elem_size, &l_real_cv.d, &l_imag_cv.d);
      else
        l_real_cv.d = (vtop[-1].type.t & VT_UNSIGNED)
                          ? (double)(l_elem_size < 8 ? ((uint64_t)vtop[-1].c.i & ((1ULL << (l_elem_size * 8)) - 1))
                                                     : (uint64_t)vtop[-1].c.i)
                          : (double)(int64_t)vtop[-1].c.i;
    }
    else if (!l_cplx)
    {
      if (l_bt == VT_FLOAT)
        l_real_cv.f = vtop[-1].c.f;
#if LDOUBLE_SIZE == 16
      else if (TYPE_IS_X87_LDOUBLE(l_bt))
        l_real_cv.ld = vtop[-1].c.ld;
#endif
      else
        l_real_cv.d = vtop[-1].c.d;
    }
    else if (l_bt == VT_FLOAT)
    {
      union
      {
        float f;
        uint32_t u;
      } a, b;
      a.u = (uint32_t)(vtop[-1].c.i & 0xFFFFFFFF);
      b.u = (uint32_t)(vtop[-1].c.i >> 32);
      l_real_cv.f = a.f;
      l_imag_cv.f = b.f;
    }
#if LDOUBLE_SIZE == 16
    else if (TYPE_IS_X87_LDOUBLE(l_bt))
    {
      l_real_cv.ld = vtop[-1].c.cplx_ld[0];
      l_imag_cv.ld = vtop[-1].c.cplx_ld[1];
    }
#endif
    else
    {
      memcpy(&l_real_cv.d, &vtop[-1].c, 8);
      memcpy(&l_imag_cv.d, (char *)&vtop[-1].c + 8, 8);
    }
  }

  SValue saved_rhs = *vtop;

  /* Pop rhs */
  vpop();
  /* Stack: [... lhs] */

  /* --- Compare real parts --- */
  if (l_const)
  {
    vpop(); /* remove lhs */
    CType ctype = {0};
    ctype.t = l_push_bt;
    vsetc(&ctype, VT_CONST, &l_real_cv);
  }
  else
  {
    if (l_cplx)
      vdup(); /* [... lhs lhs_copy] */
    vtop->type.t &= ~VT_COMPLEX;
  }

  if (r_const)
  {
    CType ctype = {0};
    ctype.t = r_push_bt;
    vsetc(&ctype, VT_CONST, &r_real_cv);
  }
  else
  {
    vpushv(&saved_rhs);
    vtop->type.t &= ~VT_COMPLEX;
  }

  /* Compare real parts (scalar comparison — gen_op handles type promotion) */
  gen_op(op);

  if (!l_const && l_cplx)
    vswap();

  /* --- Compare imaginary parts --- */
  if (l_const)
  {
    CType ctype = {0};
    ctype.t = l_push_bt;
    vsetc(&ctype, VT_CONST, &l_imag_cv);
  }
  else if (!l_cplx)
  {
    vpushi(0);
  }
  else
  {
    vtop->type.t &= ~VT_COMPLEX;
    incr_offset(l_elem_size);
  }

  if (r_const)
  {
    CType ctype = {0};
    ctype.t = r_push_bt;
    vsetc(&ctype, VT_CONST, &r_imag_cv);
  }
  else if (!r_cplx)
  {
    vpushi(0);
  }
  else
  {
    vpushv(&saved_rhs);
    vtop->type.t &= ~VT_COMPLEX;
    incr_offset(r_elem_size);
  }

  /* Compare imaginary parts */
  gen_op(op);

  /* Combine: && for EQ  (both must match),  || for NE  (either differs) */
  gen_op(op == TOK_EQ ? '&' : '|');
}

/* Decompose complex integer +, -, *, / into component-wise scalar operations.
 *
 * Stack on entry:  [... lhs rhs]   (both have VT_COMPLEX set, integer base types)
 * Stack on exit:   [... result]    (complex integer lvalue in temp local)
 *
 * For +: result.real = a.real + b.real, result.imag = a.imag + b.imag
 * For -: result.real = a.real - b.real, result.imag = a.imag - b.imag
 * For *: (a+bi)(c+di) = (ac-bd) + (ad+bc)i
 * For /: (a+bi)/(c+di) = ((ac+bd) + (bc-ad)i) / (cc+dd)
 *
 * Complex int:   real at offset +0, imag at offset +elem_size.
 * Constant complex ints are packed into 64 bits: real in low, imag in high.
 *
 * Each operand keeps its own base type: a narrow complex operand (_Complex
 * char/short) packs its halves at *its* element width, so a component is read
 * with that width and widened afterwards.  Casting the whole packed pair
 * first would read one wide word and take the imaginary half from past the
 * end of the object.  gen_op() applies the usual arithmetic conversions to
 * the scalar components, which is what `bt` computes up front as well.
 */
/* The halves of a constant integer operand, real or complex, sign or zero
 * extended to 64 bits; 0 when it is not a constant */
static int cplx_int_const_parts(const SValue *sv, uint64_t *re, uint64_t *im)
{
  const int bt = sv->type.t & VT_BTYPE;
  if ((sv->r & (VT_VALMASK | VT_LVAL | VT_SYM)) != VT_CONST || is_float(bt) || bt == VT_STRUCT || bt == VT_PTR)
    return 0;
  const int bits = bt == VT_BOOL ? 8 : btype_size(bt) * 8;
  const int uns = (sv->type.t & VT_UNSIGNED) || bt == VT_BOOL;
  uint64_t v[2] = {sv->c.i, 0};
  if (sv->type.t & VT_COMPLEX)
    v[1] = bits >= 64 ? cplx_llong_imag(&sv->c) : sv->c.i >> bits;
  for (int i = 0; i < 2 && bits < 64; i++)
  {
    v[i] &= (1ULL << bits) - 1;
    if (!uns && (v[i] >> (bits - 1)))
      v[i] |= ~((1ULL << bits) - 1);
  }
  *re = v[0];
  *im = v[1];
  return 1;
}

/* `a op b` on _Complex long long constants in a static initializer (the
 * halves are 16 bytes: no other code folds them).  Nonzero if done. */
static __attribute__((noinline)) int fold_complex_llong(int op, const CType *elem)
{
  uint64_t a, b, c, d, re, im;
  if (!cplx_int_const_parts(&vtop[-1], &a, &b) || !cplx_int_const_parts(&vtop[0], &c, &d))
    return 0;
  if (op == '+' || op == '-')
  {
    re = op == '+' ? a + c : a - c;
    im = op == '+' ? b + d : b - d;
  }
  else if (op == '*')
  {
    re = a * c - b * d;
    im = a * d + b * c;
  }
  else if (op == '/')
  {
    const uint64_t den = c * c + d * d, nre = a * c + b * d, nim = b * c - a * d;
    if (!den)
      return 0;
    if (elem->t & VT_UNSIGNED)
      re = nre / den, im = nim / den;
    else if (den == ~0ULL && (nre == 1ULL << 63 || nim == 1ULL << 63))
      return 0;
    else
      re = (long long)nre / (long long)den, im = (long long)nim / (long long)den;
  }
  else
    return 0;
  CType type = *elem;
  type.t |= VT_COMPLEX;
  vpop();
  cplx_llong_const(&type, re, im);
  return 1;
}

void gen_complex_int_arith(int op)
{
  int t1 = vtop[-1].type.t;
  int t2 = vtop[0].type.t;
  int was_complex_lhs = (t1 & VT_COMPLEX) != 0;
  int was_complex_rhs = (t2 & VT_COMPLEX) != 0;

  /* Component operations below reuse a scalar operand several times.  A
   * pending comparison or short-circuit result must be materialized before
   * the operands are saved and popped, otherwise later uses observe stale
   * flags or an unmaterialized jump chain. */
  if (!was_complex_rhs && (vtop->r & VT_VALMASK) >= VT_CMP)
  {
    tcc_ir_codegen_cmp_jmp_set(tcc_state->ir);
    tcc_ir_codegen_bb_start(tcc_state->ir);
  }
  if (!was_complex_lhs && (vtop[-1].r & VT_VALMASK) >= VT_CMP)
  {
    vswap();
    tcc_ir_codegen_cmp_jmp_set(tcc_state->ir);
    tcc_ir_codegen_bb_start(tcc_state->ir);
    vswap();
  }

  /* Determine promoted base type via the usual arithmetic conversions
   * of the two element types, using the same routine scalar gen_op uses.
   * Signedness must come from that conversion, not from either operand:
   * a narrower-than-int type (unsigned char, _Bool, a narrow unsigned
   * bit-field) promotes to signed int, and a signed long long absorbs
   * an unsigned int.  Strip VT_COMPLEX only, so combine_types still
   * sees bit-field widths for its promotion. */
  SValue elem_op1 = vtop[-1], elem_op2 = vtop[0];
  elem_op1.type.t &= ~VT_COMPLEX;
  elem_op2.type.t &= ~VT_COMPLEX;
  CType comb_elem;
  int bt;
  int is_unsigned;
  const int combine_ok = combine_types(&comb_elem, &elem_op1, &elem_op2, op);
  if (combine_ok)
  {
    bt = comb_elem.t & VT_BTYPE;
    is_unsigned = comb_elem.t & VT_UNSIGNED;
  }
  else
  {
    bt = ((t1 & VT_BTYPE) == VT_LLONG || (t2 & VT_BTYPE) == VT_LLONG) ? VT_LLONG : VT_INT;
    is_unsigned = 0;
  }
  int elem_size = btype_size(bt);
  int complex_size = elem_size * 2;
  /* `long` on a 32-bit target is VT_INT | VT_LONG: _Complex long stays _Complex long */
  const int elem_long = (bt == VT_INT && combine_ok && (comb_elem.t & VT_LONG)) ? VT_LONG : 0;

  /* Element type: promoted scalar type (no VT_COMPLEX). */
  CType elem_type;
  elem_type.t = bt | elem_long | (is_unsigned ? VT_UNSIGNED : 0);
  elem_type.ref = NULL;
  if (bt == VT_LLONG && CPLX_STATIC_VALUE && fold_complex_llong(op, &elem_type))
    return;

  /* Do not cast the operands here: gen_cast() on a complex value converts it
   * as one object, which is exactly what a narrow complex operand must not be
   * treated as.  Keep the operands as they are and widen each component once
   * it has been read (PUSH_COMP below). */
  int l_const = (vtop[-1].r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;
  int r_const = (vtop[0].r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;

  SValue saved_lhs = vtop[-1];
  SValue saved_rhs = vtop[0];
  vpop();
  vpop();

  /* A frame slot of its own, as gen_complex_float_mul takes: a reusable temp
   * local can be an operand's (off the stack now), whose halves are still read
   * after the real part is stored. */
  loc = tcc_ir_frame_alloc(loc, complex_size, -elem_size);
  const int res_vr = -1;
  const int res_loc = loc;

  /* ---- Helper macros to push/store components ---- */
#define PUSH_COMP(sv, is_const, was_cplx, comp)                                                                        \
  do                                                                                                                   \
  {                                                                                                                    \
    if (!(was_cplx))                                                                                                   \
    {                                                                                                                  \
      if ((comp) == 0)                                                                                                 \
      {                                                                                                                \
        vpushv(&(sv));                                                                                                 \
        vtop->type.t &= ~VT_COMPLEX;                                                                                   \
      }                                                                                                                \
      else                                                                                                             \
      {                                                                                                                \
        vpushi(0);                                                                                                     \
        vtop->type = elem_type;                                                                                        \
      }                                                                                                                \
    }                                                                                                                  \
    else if (is_const)                                                                                                 \
    {                                                                                                                  \
      /* A packed complex constant is shifted by the operand's own element \
       * width; the half is then widened to the promoted type. */         \
      int own_ = btype_size((sv).type.t & VT_BTYPE);                                                   \
      int shift_ = own_ * 8;                                                                           \
      uint64_t mask_ = (own_ == 8) ? ~0ULL : ((1ULL << shift_) - 1);                                   \
      uint64_t val_ = (sv).c.i;                                                                        \
      int64_t part_ = (int64_t)(((comp) == 0) ? (val_ & mask_) : ((val_ >> shift_) & mask_));         \
      if (!((sv).type.t & VT_UNSIGNED) && own_ < 8)                                                    \
        part_ = (int64_t)((uint64_t)part_ << (64 - shift_)) >> (64 - shift_);                        \
      vpushi(0);                                                                                       \
      vtop->c.i = part_;                                                                               \
      vtop->type = elem_type;                                                                          \
    }                                                                                                                  \
    else                                                                                                               \
    {                                                                                                                  \
      /* Load the half at the operand's own stride and width: gen_op() \
       * promotes the scalar component. */                             \
      int own_ = btype_size((sv).type.t & VT_BTYPE);                                                   \
      vpushv(&(sv));                                                                                   \
      vtop->type.t &= ~VT_COMPLEX;                                                                     \
      if ((comp) == 1)                                                                                 \
        incr_offset(own_);                                                                             \
    }                                                                                                                  \
  } while (0)

#define STORE_COMP(comp)                                                                                               \
  do                                                                                                                   \
  {                                                                                                                    \
    SValue dst_;                                                                                                       \
    memset(&dst_, 0, sizeof(dst_));                                                                                    \
    dst_.type = elem_type;                                                                                             \
    dst_.r = VT_LOCAL | VT_LVAL;                                                                                       \
    dst_.vr = res_vr;                                                                                                  \
    dst_.c.i = res_loc + (comp) * elem_size;                                                                           \
    vpushv(&dst_);                                                                                                     \
    vswap();                                                                                                           \
    vstore();                                                                                                          \
    vpop();                                                                                                            \
  } while (0)

  switch (op)
  {
  case '+':
  case '-':
    /* real = a.real op b.real */
    PUSH_COMP(saved_lhs, l_const, was_complex_lhs, 0);
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 0);
    gen_op(op);
    STORE_COMP(0);
    /* imag = a.imag op b.imag */
    PUSH_COMP(saved_lhs, l_const, was_complex_lhs, 1);
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 1);
    gen_op(op);
    STORE_COMP(1);
    break;

  case '*':
    /* real = a.real * b.real - a.imag * b.imag */
    PUSH_COMP(saved_lhs, l_const, was_complex_lhs, 0);
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 0);
    gen_op('*');
    PUSH_COMP(saved_lhs, l_const, was_complex_lhs, 1);
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 1);
    gen_op('*');
    gen_op('-');
    STORE_COMP(0);
    /* imag = a.real * b.imag + a.imag * b.real */
    PUSH_COMP(saved_lhs, l_const, was_complex_lhs, 0);
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 1);
    gen_op('*');
    PUSH_COMP(saved_lhs, l_const, was_complex_lhs, 1);
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 0);
    gen_op('*');
    gen_op('+');
    STORE_COMP(1);
    break;

  case '/':
  {
    /* Compute denom = c.real^2 + c.imag^2 inline for each component
     * to avoid temp variable reuse issues. */

    /* real = (a.real * c.real + a.imag * c.imag) / (c.real^2 + c.imag^2) */
    PUSH_COMP(saved_lhs, l_const, was_complex_lhs, 0);
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 0);
    gen_op('*');
    PUSH_COMP(saved_lhs, l_const, was_complex_lhs, 1);
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 1);
    gen_op('*');
    gen_op('+');
    /* denom */
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 0);
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 0);
    gen_op('*');
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 1);
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 1);
    gen_op('*');
    gen_op('+');
    gen_op('/');
    STORE_COMP(0);

    /* imag = (a.imag * c.real - a.real * c.imag) / (c.real^2 + c.imag^2) */
    PUSH_COMP(saved_lhs, l_const, was_complex_lhs, 1);
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 0);
    gen_op('*');
    PUSH_COMP(saved_lhs, l_const, was_complex_lhs, 0);
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 1);
    gen_op('*');
    gen_op('-');
    /* denom again */
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 0);
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 0);
    gen_op('*');
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 1);
    PUSH_COMP(saved_rhs, r_const, was_complex_rhs, 1);
    gen_op('*');
    gen_op('+');
    gen_op('/');
    STORE_COMP(1);
    break;
  }
  default:
    tcc_error("unsupported complex integer operation");
  }

#undef PUSH_COMP
#undef STORE_COMP

  /* Push result as complex lvalue. */
  {
    SValue result;
    memset(&result, 0, sizeof(result));
    result.type.t = bt | elem_long | VT_COMPLEX | (is_unsigned ? VT_UNSIGNED : 0);
    result.r = VT_LOCAL | VT_LVAL;
    result.vr = res_vr;
    result.c.i = res_loc;
    vpushv(&result);
  }
}

/* Split a constant operand of complex float arithmetic into its real/imag
 * components of the element type `bt`.  A plain scalar constant (not
 * VT_COMPLEX) has no imaginary half -- its bytes past the value are not a
 * second component (`3.5 + 4.5i` used to read 3.5 as the imaginary part too). */
static void complex_const_components(const SValue *sv, int is_complex, int bt, CValue *re, CValue *im)
{
  int sbt = sv->type.t & VT_BTYPE;
  /* An integer converts through double unless the element is an x87 long
   * double (the double rounding is what the other element types get). */
/* one rounding, straight to the element type (a trip through double rounded a float twice) */
#define CCC_CVT_I(x) (bt == VT_FLOAT ? (long double)(float)(x) : TYPE_IS_X87_LDOUBLE(bt) ? (long double)(x) : (long double)(double)(x))
  long double rv = 0, iv = 0;

  if (!is_complex)
  {
    if (!is_float(sbt))
      rv = (sv->type.t & VT_UNSIGNED) ? CCC_CVT_I((uint64_t)sv->c.i) : CCC_CVT_I((int64_t)sv->c.i);
    else if (sbt == VT_FLOAT)
      rv = sv->c.f;
    else if (TYPE_IS_X87_LDOUBLE(sbt))
      rv = sv->c.ld;
    else
      rv = sv->c.d;
  }
  else if (!is_float(sbt))
  {
    /* Complex int constant: (imag << shift | real) in c.i */
    int shift = btype_size(sbt) * 8;
    uint64_t mask = (shift >= 64) ? ~0ULL : ((1ULL << shift) - 1);
    uint64_t re_u = sv->c.i & mask;
    uint64_t im_u = (shift >= 64) ? 0 : ((sv->c.i >> shift) & mask);
    if (sv->type.t & VT_UNSIGNED)
    {
      rv = CCC_CVT_I(re_u);
      iv = CCC_CVT_I(im_u);
    }
    else
    {
      if (shift < 64)
      {
        uint64_t sign = 1ULL << (shift - 1);
        re_u = (re_u ^ sign) - sign;
        im_u = (im_u ^ sign) - sign;
      }
      rv = CCC_CVT_I((int64_t)re_u);
      iv = CCC_CVT_I((int64_t)im_u);
    }
  }
  else
    cplx_const_get(&sv->c, sbt, &rv, &iv);
#undef CCC_CVT_I

  if (bt == VT_FLOAT)
  {
    re->f = (float)rv;
    im->f = (float)iv;
  }
  else if (TYPE_IS_X87_LDOUBLE(bt))
  {
    re->ld = rv;
    im->ld = iv;
  }
  else
  {
    re->d = (double)rv;
    im->d = (double)iv;
  }
}

/* Decompose complex floating-point +/- into component-wise operations.
 *
 * Stack on entry:  [... lhs rhs]   (both have VT_COMPLEX set, float base types)
 * Stack on exit:   [... result]    (complex float/double lvalue in temp local)
 *
 * For +: result.real = lhs.real + rhs.real, result.imag = lhs.imag + rhs.imag
 * For -: result.real = lhs.real - rhs.real, result.imag = lhs.imag - rhs.imag
 *
 * Complex float:  real at offset +0 (4 B), imag at offset +4 (4 B).
 * Complex double: real at offset +0 (8 B), imag at offset +8 (8 B).
 *
 * This decomposition is necessary because complex double (128 bits) does not
 * fit in a register pair (64 bits max), so the IR/register allocator cannot
 * handle it as a single value.  Complex float also uses this path for
 * consistency.
 */

/* Negate the imaginary part (complex conjugate) and, with neg_real, the real
 * part too (unary minus: the scalar FNEG of a complex value flips only its
 * real half).  Works for both float and integer complex types.
 * Expects vtop to hold a complex value. */
/* __builtin_complex: vtop[-1] the real part, vtop the imaginary part, of
   one real floating type (primary.c checked).  Leaves the complex value: a
   constant when both parts are, else a temporary local. */
/* `5000000000LLi`: a _Complex long long is 16 bytes, more than a constant
 * holds, so the two parts are stored into a slot. */
void gen_imaginary_llong(int is_unsigned)
{
  const uint64_t value = tokc.i;
  CType elem = {0};
  SValue dst;
  int loc, vr, k;

  elem.t = VT_LLONG | (is_unsigned ? VT_UNSIGNED : 0);
  if (CPLX_STATIC_VALUE)
  {
    CValue cv;
    CType type = elem;
    type.t |= VT_COMPLEX;
    memset(&cv, 0, sizeof cv);
    memcpy((char *)&cv + 8, &value, sizeof value); /* (cast.c) */
    vsetc(&type, VT_CONST, &cv);
    return;
  }
  loc = get_temp_local_var(16, 8, &vr);
  for (k = 0; k < 2; k++)
  {
    memset(&dst, 0, sizeof dst);
    dst.type = elem;
    dst.r = VT_LOCAL | VT_LVAL;
    dst.vr = vr;
    dst.c.i = loc + k * 8;
    vpushv(&dst);
    vpush64(elem.t, k ? value : 0);
    vstore();
    vpop();
  }
  memset(&dst, 0, sizeof dst);
  dst.type = elem;
  dst.type.t |= VT_COMPLEX;
  dst.r = VT_LOCAL | VT_LVAL;
  dst.vr = vr;
  dst.c.i = loc;
  vpushv(&dst);
}

void gen_complex_from_parts(void)
{
  CType elem = vtop->type, ct;
  const int bt = elem.t & VT_BTYPE;
  const int esize = CPLX_FP_ELEM_SIZE(bt);
  SValue dst;
  int loc, vr, k;

  elem.t &= VT_BTYPE | VT_LONG;
  elem.ref = NULL;
  ct = elem;
  ct.t |= VT_COMPLEX;
  if ((vtop[-1].r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST &&
      (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
  {
    CValue cv;
    memset(&cv, 0, sizeof cv);
    if (bt == VT_FLOAT)
    {
      union
      {
        float f;
        uint32_t u;
      } re, im;
      re.f = vtop[-1].c.f;
      im.f = vtop->c.f;
      cv.i = (uint64_t)re.u | ((uint64_t)im.u << 32);
    }
    else if (TYPE_IS_X87_LDOUBLE(bt))
      cplx_const_set(&cv, bt, vtop[-1].c.ld, vtop->c.ld);
    else
    {
      /* long double is double here (LDOUBLE_SIZE 8): .d holds either */
      cv.cplx[0] = bt == VT_LDOUBLE ? (double)vtop[-1].c.ld : vtop[-1].c.d;
      cv.cplx[1] = bt == VT_LDOUBLE ? (double)vtop->c.ld : vtop->c.d;
    }
    vpop();
    vpop();
    vsetc(&ct, VT_CONST, &cv);
    return;
  }
  loc = get_temp_local_var(2 * esize, esize, &vr);
  /* the imaginary part (on top) first, then the real part */
  for (k = 1; k >= 0; k--)
  {
    memset(&dst, 0, sizeof dst);
    dst.type = elem;
    dst.r = VT_LOCAL | VT_LVAL;
    dst.vr = vr;
    dst.c.i = loc + k * esize;
    vpushv(&dst);
    vswap();
    vstore();
    vpop();
  }
  memset(&dst, 0, sizeof dst);
  dst.type = ct;
  dst.r = VT_LOCAL | VT_LVAL;
  dst.vr = vr;
  dst.c.i = loc;
  vpushv(&dst);
}

static void gen_complex_negate_parts(int neg_real)
{
  int base_type = vtop->type.t & VT_BTYPE;
  int is_int_complex = !is_float(base_type);
  int elem_size;

  if (is_int_complex)
    elem_size = btype_size(base_type);
  else
    elem_size = CPLX_FP_ELEM_SIZE(base_type);

  /* Constant-folding fast path: if both parts are known at compile time,
   * produce the conjugate as a new constant without emitting any code. */
  if ((vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
  {
    if (is_int_complex)
    {
      int shift = elem_size * 8;
      uint64_t mask = (shift >= 64) ? ~0ULL : (1ULL << shift) - 1;
      int64_t real_part = (int64_t)(vtop->c.i & mask);
      int64_t imag_part = (shift >= 64) ? 0 : (int64_t)((vtop->c.i >> shift) & mask);
      imag_part = -imag_part;
      if (neg_real)
        real_part = -real_part;
      vtop->c.i = (uint64_t)(real_part & mask) | ((uint64_t)(imag_part & mask) << shift);
      return;
    }
    if (base_type == VT_FLOAT)
    {
      union
      {
        float f;
        uint32_t u;
      } r, im;
      r.u = (uint32_t)(vtop->c.i & 0xFFFFFFFF);
      im.u = (uint32_t)(vtop->c.i >> 32);
      im.f = -im.f;
      if (neg_real)
        r.f = -r.f;
      vtop->c.i = (uint64_t)r.u | ((uint64_t)im.u << 32);
      return;
    }
    /* double / ldouble complex */
    {
      long double src_real, src_imag;
      cplx_const_get(&vtop->c, base_type, &src_real, &src_imag);
      cplx_const_set(&vtop->c, base_type, neg_real ? -src_real : src_real, -src_imag);
      return;
    }
  }

  int result_size = elem_size * 2;
  int res_vr;
  int res_loc = get_temp_local_var(result_size, result_size > 8 ? 8 : result_size, &res_vr);

  /* Element type: strip VT_COMPLEX from the type */
  CType elem_type;
  elem_type = vtop->type;
  elem_type.t &= ~VT_COMPLEX;
  if (!is_int_complex)
  {
    if (elem_size == 4)
      elem_type.t = (elem_type.t & ~VT_BTYPE) | VT_FLOAT;
    else
      elem_type.t = (elem_type.t & ~VT_BTYPE) | (elem_size == 16 ? VT_LDOUBLE : VT_DOUBLE);
  }

  /* If the value is not already a local or lvalue (e.g. VT_CONST),
   * materialize it to a temp local so extraction below works uniformly. */
  if ((vtop->r & VT_VALMASK) != VT_LOCAL && !(vtop->r & VT_LVAL))
  {
    int mat_vr;
    int mat_loc = get_temp_local_var(result_size, result_size > 8 ? 8 : result_size, &mat_vr);

    CType orig_ctype = vtop->type;
    int is_const = (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;

    if (is_const && is_float(base_type))
    {
      /* Constant complex float/double: unpack and store each component */
      long double src_real = 0.0, src_imag = 0.0;
      cplx_const_get(&vtop->c, base_type, &src_real, &src_imag);
      vpop();

      /* Store real part */
      {
        SValue dst;
        memset(&dst, 0, sizeof(dst));
        dst.type = elem_type;
        dst.r = VT_LOCAL | VT_LVAL;
        dst.vr = mat_vr;
        dst.c.i = mat_loc;
        vpushv(&dst);
        CValue cv;
        memset(&cv, 0, sizeof(cv));
        if (base_type == VT_FLOAT)
          cv.f = (float)src_real;
        else if (elem_size == 16)
          cv.ld = src_real;
        else
          cv.d = (double)src_real;
        vsetc(&elem_type, VT_CONST, &cv);
        vstore();
        vpop();
      }
      /* Store imag part */
      {
        SValue dst;
        memset(&dst, 0, sizeof(dst));
        dst.type = elem_type;
        dst.r = VT_LOCAL | VT_LVAL;
        dst.vr = mat_vr;
        dst.c.i = mat_loc + elem_size;
        vpushv(&dst);
        CValue cv;
        memset(&cv, 0, sizeof(cv));
        if (base_type == VT_FLOAT)
          cv.f = (float)src_imag;
        else if (elem_size == 16)
          cv.ld = src_imag;
        else
          cv.d = (double)src_imag;
        vsetc(&elem_type, VT_CONST, &cv);
        vstore();
        vpop();
      }
    }
    else if (is_const && !is_float(base_type))
    {
      /* Constant complex integer: unpack and store each component */
      int shift = elem_size * 8;
      uint64_t packed = vtop->c.i;
      uint64_t mask = (base_type == VT_LLONG) ? 0xFFFFFFFFFFFFFFFFULL : ((1ULL << shift) - 1);
      int64_t src_real = (int64_t)(packed & mask);
      int64_t src_imag = (int64_t)((packed >> shift) & mask);
      vpop();

      /* Store real part */
      {
        SValue dst;
        memset(&dst, 0, sizeof(dst));
        dst.type = elem_type;
        dst.r = VT_LOCAL | VT_LVAL;
        dst.vr = mat_vr;
        dst.c.i = mat_loc;
        vpushv(&dst);
        vpushi(src_real);
        if (elem_size > 4)
          vtop->type.t = VT_LLONG;
        vstore();
        vpop();
      }
      /* Store imag part */
      {
        SValue dst;
        memset(&dst, 0, sizeof(dst));
        dst.type = elem_type;
        dst.r = VT_LOCAL | VT_LVAL;
        dst.vr = mat_vr;
        dst.c.i = mat_loc + elem_size;
        vpushv(&dst);
        vpushi(src_imag);
        if (elem_size > 4)
          vtop->type.t = VT_LLONG;
        vstore();
        vpop();
      }
    }
    else
    {
      /* Register or other non-const complex: store via temp */
      SValue mat_sv;
      memset(&mat_sv, 0, sizeof(mat_sv));
      mat_sv.type = orig_ctype;
      mat_sv.r = VT_LOCAL | VT_LVAL;
      mat_sv.vr = mat_vr;
      mat_sv.c.i = mat_loc;
      vpushv(&mat_sv);
      vswap();
      vstore();
      vpop();
    }

    /* Replace vtop with the materialized local */
    SValue mat_sv;
    memset(&mat_sv, 0, sizeof(mat_sv));
    mat_sv.type = orig_ctype;
    mat_sv.r = VT_LOCAL | VT_LVAL;
    mat_sv.vr = mat_vr;
    mat_sv.c.i = mat_loc;
    vpushv(&mat_sv);
  }

  /* Save the original complex value (now guaranteed VT_LOCAL or VT_LVAL) */
  SValue orig_val = *vtop;
  vpop();

  /* Extract real part */
  vpushv(&orig_val);
  if ((orig_val.r & VT_VALMASK) == VT_LOCAL)
  {
    vtop->type.t = (vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX) | (elem_type.t & VT_BTYPE);
  }
  else if (orig_val.r & VT_LVAL)
  {
    /* `~*p`, `-g`: the lvalue retyped is its first element */
    vtop->type.t = (vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX) | (elem_type.t & VT_BTYPE);
  }

  if (neg_real)
  {
    if (is_int_complex)
    {
      vpushi(0);
      vswap();
      gen_op('-');
    }
    else
      gen_opif(TOK_NEG);
  }

  /* Store real part to result[0] */
  SValue res_addr;
  memset(&res_addr, 0, sizeof(res_addr));
  res_addr.type = elem_type;
  res_addr.r = VT_LOCAL | VT_LVAL;
  res_addr.vr = res_vr;
  res_addr.c.i = res_loc;

  vpushv(&res_addr);
  vswap();
  vstore();
  vpop();

  /* Extract imaginary part */
  vpushv(&orig_val);
  if ((orig_val.r & VT_VALMASK) == VT_LOCAL)
  {
    vtop->c.i += elem_size;
    vtop->type.t = (vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX) | (elem_type.t & VT_BTYPE);
  }
  else if (orig_val.r & VT_LVAL)
  {
    vtop->type.t = (orig_val.type.t & ~VT_BTYPE & ~VT_COMPLEX) | (elem_type.t & VT_BTYPE);
    incr_offset(elem_size);
  }

  /* Negate the imaginary part */
  if (is_int_complex)
  {
    vpushi(0);
    vswap();
    gen_op('-');
  }
  else
  {
    gen_opif(TOK_NEG);
  }

  /* Store negated imaginary part */
  res_addr.c.i = res_loc + elem_size;
  vpushv(&res_addr);
  vswap();
  vstore();
  vpop();

  /* Push result as complex type */
  memset(&res_addr, 0, sizeof(res_addr));
  res_addr.type = orig_val.type;
  res_addr.r = VT_LOCAL | VT_LVAL;
  res_addr.vr = res_vr;
  res_addr.c.i = res_loc;
  vpushv(&res_addr);
}

void gen_complex_conjugate(void)
{
  gen_complex_negate_parts(0);
}

void gen_complex_negate(void)
{
  uint64_t re, im;
  if ((vtop->type.t & VT_BTYPE) == VT_LLONG && CPLX_STATIC_VALUE && cplx_int_const_parts(vtop, &re, &im))
  {
    const CType type = vtop->type;
    cplx_llong_const(&type, -re, -im);
    return;
  }
  gen_complex_negate_parts(1);
}

/* A complex operand held as a plain register value (r == 0): a `?:` result,
 * a division result, a call result.  The component decomposition below reads
 * the imaginary half through incr_offset(), which takes the operand's
 * address -- a value has none, so its bits would be used as an address. */
static int complex_rvalue_vreg(const SValue *sv)
{
  return tcc_state->ir && sv->r == 0 && sv->vr >= 0 && (sv->type.t & VT_COMPLEX);
}

/* Store such a value to a held frame slot before complex arithmetic
 * addresses its components, and leave the slot as vtop.  A standalone
 * complex value does not need this copy. */
static void gen_complex_float_materialize(void)
{
  if (nocode_wanted || !complex_rvalue_vreg(vtop))
    return;

  SValue src = *vtop, dst;
  int size, align;

  size = type_size(&src.type, &align);
  /* Keep this slot out of the reusable temp-local pool.  The next complex
   * operation may pop this result before allocating its own result slot. */
  loc = tcc_ir_frame_alloc(loc, size, -align);
  int res_loc = loc;

  svalue_init(&dst);
  dst.type = src.type;
  dst.r = VT_LOCAL | VT_LVAL;
  dst.vr = -1; /* a raw frame destination selects STORE, not vreg ASSIGN */
  dst.c.i = res_loc;
  tcc_ir_put(tcc_state->ir, TCCIR_OP_STORE, &src, NULL, &dst);

  vtop--;
  vpushv(&dst);
}

void gen_complex_float_arith(int op)
{
  /* Either side may be a plain scalar (mixed scalar+complex arithmetic);
   * take the element type from the complex operand. */
  int l_complex = (vtop[-1].type.t & VT_COMPLEX) != 0;
  int r_complex = (vtop[0].type.t & VT_COMPLEX) != 0;
  int bt = (l_complex ? vtop[-1].type.t : vtop[0].type.t) & VT_BTYPE;
  /* A complex-int operand (`7i`) mixed with a float scalar takes the float
   * operand's base type; the int parts are converted per component. */
  if (!is_float(bt))
  {
    int other = (l_complex ? vtop[0].type.t : vtop[-1].type.t) & VT_BTYPE;
    if (is_float(other))
      bt = other;
  }
  int elem_size = CPLX_FP_ELEM_SIZE(bt);
  int complex_size = elem_size * 2;
  /* On ARM a long double is a double with VT_LONG, which VT_BTYPE does not hold:
     the result is long double when either operand is */
  const int ld_flag = (bt == VT_DOUBLE && (((vtop[-1].type.t & VT_BTYPE) == VT_DOUBLE && (vtop[-1].type.t & VT_LONG)) ||
                                           ((vtop[0].type.t & VT_BTYPE) == VT_DOUBLE && (vtop[0].type.t & VT_LONG))))
                          ? VT_LONG
                          : 0;

  int l_const = (vtop[-1].r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;
  int r_const = (vtop[0].r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;

  /* Extract constant float/double component values. */
  CValue l_real_cv, l_imag_cv, r_real_cv, r_imag_cv;
  memset(&l_real_cv, 0, sizeof(CValue));
  memset(&l_imag_cv, 0, sizeof(CValue));
  memset(&r_real_cv, 0, sizeof(CValue));
  memset(&r_imag_cv, 0, sizeof(CValue));

  if (r_const)
    complex_const_components(&vtop[0], r_complex, bt, &r_real_cv, &r_imag_cv);
  if (l_const)
    complex_const_components(&vtop[-1], l_complex, bt, &l_real_cv, &l_imag_cv);
  if (l_const && r_const && (op == '+' || op == '-'))
  {
    /* Both constant: fold component-wise into a packed complex constant
     * (same packing as the imaginary literals / complex initializers). */
    CType rt = vtop[-1].type.t & VT_COMPLEX ? vtop[-1].type : vtop[0].type;
    CValue res;
    memset(&res, 0, sizeof(res));
    if (bt == VT_FLOAT)
    {
      union
      {
        float f;
        uint32_t u;
      } a, b;
      a.f = (op == '+') ? l_real_cv.f + r_real_cv.f : l_real_cv.f - r_real_cv.f;
      b.f = !l_complex ? (op == '+' ? r_imag_cv.f : -r_imag_cv.f)
            : !r_complex ? l_imag_cv.f : (op == '+') ? l_imag_cv.f + r_imag_cv.f : l_imag_cv.f - r_imag_cv.f;
      res.i = (uint64_t)a.u | ((uint64_t)b.u << 32);
    }
    else if (TYPE_IS_X87_LDOUBLE(bt))
    {
      long double a = (op == '+') ? l_real_cv.ld + r_real_cv.ld : l_real_cv.ld - r_real_cv.ld;
      long double b = !l_complex ? (op == '+' ? r_imag_cv.ld : -r_imag_cv.ld)
                      : !r_complex ? l_imag_cv.ld : (op == '+') ? l_imag_cv.ld + r_imag_cv.ld : l_imag_cv.ld - r_imag_cv.ld;
      cplx_const_set(&res, bt, a, b);
    }
    else
    {
      double a = (op == '+') ? l_real_cv.d + r_real_cv.d : l_real_cv.d - r_real_cv.d;
      double b = !l_complex ? (op == '+' ? r_imag_cv.d : -r_imag_cv.d)
                 : !r_complex ? l_imag_cv.d : (op == '+') ? l_imag_cv.d + r_imag_cv.d : l_imag_cv.d - r_imag_cv.d;
      memcpy(&res, &a, 8);
      memcpy((char *)&res + 8, &b, 8);
    }
    rt.t = (rt.t & ~VT_BTYPE & ~VT_UNSIGNED & ~VT_CONSTANT & ~VT_VOLATILE) | bt | ld_flag | VT_COMPLEX;
    vpop();
    vpop();
    vsetc(&rt, VT_CONST, &res);
    return;
  }
  /* The component decomposition below requires memory operands. */
  vswap();
  gen_complex_float_materialize();
  vswap();
  gen_complex_float_materialize();

  SValue saved_lhs = vtop[-1];
  SValue saved_rhs = vtop[0];
  vpop();
  vpop();

  /* Allocate a temp local for the complex result. */
  int res_vr;
  int res_loc = get_temp_local_var(complex_size, elem_size > 8 ? 8 : elem_size, &res_vr);

  /* --- Compute real parts --- */
  if (l_const)
  {
    CType ct = {0};
    ct.t = bt;
    vsetc(&ct, VT_CONST, &l_real_cv);
  }
  else
  {
    vpushv(&saved_lhs);
    vtop->type.t &= ~VT_COMPLEX;
  }
  if (r_const)
  {
    CType ct = {0};
    ct.t = bt;
    vsetc(&ct, VT_CONST, &r_real_cv);
  }
  else
  {
    vpushv(&saved_rhs);
    vtop->type.t &= ~VT_COMPLEX;
  }
  /* result.real = lhs.real op rhs.real (scalar float/double) */
  gen_op(op);
  /* Store to result temp at offset 0 (real part) */
  {
    SValue dst;
    memset(&dst, 0, sizeof(dst));
    dst.type.t = bt;
    dst.r = VT_LOCAL | VT_LVAL;
    dst.vr = res_vr;
    dst.c.i = res_loc;
    vpushv(&dst);
    vswap();
    vstore();
    vpop();
  }

  /* --- Compute imaginary parts ---
   * A runtime scalar operand has no imaginary half in memory — its imag is
   * the constant 0 (l_imag_cv/r_imag_cv are already zeroed). */
  if (!l_complex || !r_complex)
  {
    /* A real operand has no imaginary half: the result's is the complex
     * operand's own (negated for `real - complex`), not `0 op im`, which turns
     * -0.0 into +0.0 (C Annex G). */
    const int from_rhs = !l_complex;
    const int c_const = from_rhs ? r_const : l_const;
    if (c_const)
    {
      CType ct = {0};
      ct.t = bt;
      vsetc(&ct, VT_CONST, from_rhs ? &r_imag_cv : &l_imag_cv);
    }
    else
    {
      vpushv(from_rhs ? &saved_rhs : &saved_lhs);
      vtop->type.t &= ~VT_COMPLEX;
      incr_offset(elem_size);
    }
    if (from_rhs && op == '-')
      gen_opif(TOK_NEG);
  }
  else
  {
    if (l_const)
    {
      CType ct = {0};
      ct.t = bt;
      vsetc(&ct, VT_CONST, &l_imag_cv);
    }
    else
    {
      vpushv(&saved_lhs);
      vtop->type.t &= ~VT_COMPLEX;
      incr_offset(elem_size);
    }
    if (r_const)
    {
      CType ct = {0};
      ct.t = bt;
      vsetc(&ct, VT_CONST, &r_imag_cv);
    }
    else
    {
      vpushv(&saved_rhs);
      vtop->type.t &= ~VT_COMPLEX;
      incr_offset(elem_size);
    }
    /* result.imag = lhs.imag op rhs.imag (scalar float/double) */
    gen_op(op);
  }
  /* Store to result temp at offset +elem_size (imag part) */
  {
    SValue dst;
    memset(&dst, 0, sizeof(dst));
    dst.type.t = bt;
    dst.r = VT_LOCAL | VT_LVAL;
    dst.vr = res_vr;
    dst.c.i = res_loc + elem_size;
    vpushv(&dst);
    vswap();
    vstore();
    vpop();
  }

  /* Push result as complex lvalue. */
  {
    SValue result;
    memset(&result, 0, sizeof(result));
    result.type.t = bt | ld_flag | VT_COMPLEX;
    result.r = VT_LOCAL | VT_LVAL;
    result.vr = res_vr;
    result.c.i = res_loc;
    vpushv(&result);
  }
}

/* Decompose complex float `*` into component-wise scalar operations.
 *
 * Stack on entry:  [... lhs rhs]   at least one operand has VT_COMPLEX;
 *                                  base types are float/double (already promoted).
 * Stack on exit:   [... result]    complex lvalue in a temp local.
 *
 * Emits only the muls/adds/subs that are mathematically needed (scalar × complex
 * uses 2 muls, complex × complex uses 4 muls + add + sub).  Going through gen_op()
 * means the resulting scalar ops feed the regular IR codegen, so downstream
 * optimizer passes don't have to know that the underlying memory has a complex
 * memory layout — and we no longer rely on the backend's complex-aware MOP path.
 *
 * Division is intentionally NOT handled here: it falls through to the existing
 * __divsc3 / __divdc3 helpers, which use IEEE-compliant scaling for extreme
 * values that the naïve (c²+d²) formula would over/underflow on.
 */
void gen_complex_float_mul(int op)
{
  (void)op; /* dispatch only invokes this with '*' */
  int lhs_complex = (vtop[-1].type.t & VT_COMPLEX) != 0;
  int rhs_complex = (vtop[0].type.t & VT_COMPLEX) != 0;
  /* Use the complex operand's base type to determine result element size.
   * Both operands have already been promoted to the same fp width via
   * combine_types + gen_cast_s before reaching here. */
  int bt = (lhs_complex ? vtop[-1].type.t : vtop[0].type.t) & VT_BTYPE;
  int elem_size = CPLX_FP_ELEM_SIZE(bt);
  int complex_size = elem_size * 2;

  /* Mixed scalar × complex, both constant: fold component-wise
   * (scalar * real, scalar * imag), as the runtime path below does.
   * Converting the scalar to (scalar, 0) first would put this through
   * the four-product formula, where 0 * inf makes the real part NaN. */
  {
    int l_const = (vtop[-1].r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;
    int r_const = (vtop[0].r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;
    if (l_const && r_const && lhs_complex != rhs_complex)
    {
      int sbt = (lhs_complex ? vtop[0].type.t : vtop[-1].type.t) & VT_BTYPE;
      int rbt = bt;
      if (is_float(sbt) && CPLX_FP_ELEM_SIZE(sbt) > CPLX_FP_ELEM_SIZE(rbt))
        rbt = sbt;
      CValue l_re, l_im, r_re, r_im;
      memset(&l_re, 0, sizeof(l_re));
      memset(&l_im, 0, sizeof(l_im));
      memset(&r_re, 0, sizeof(r_re));
      memset(&r_im, 0, sizeof(r_im));
      complex_const_components(&vtop[-1], lhs_complex, rbt, &l_re, &l_im);
      complex_const_components(&vtop[0], rhs_complex, rbt, &r_re, &r_im);
      long double rr, ri;
      if (rbt == VT_FLOAT)
      {
        float s = lhs_complex ? r_re.f : l_re.f;
        float cr = lhs_complex ? l_re.f : r_re.f;
        float ci = lhs_complex ? l_im.f : r_im.f;
        rr = (long double)(s * cr);
        ri = (long double)(s * ci);
      }
      else if (TYPE_IS_X87_LDOUBLE(rbt))
      {
        long double s = lhs_complex ? r_re.ld : l_re.ld;
        long double cr = lhs_complex ? l_re.ld : r_re.ld;
        long double ci = lhs_complex ? l_im.ld : r_im.ld;
        rr = s * cr;
        ri = s * ci;
      }
      else
      {
        double s = lhs_complex ? r_re.d : l_re.d;
        double cr = lhs_complex ? l_re.d : r_re.d;
        double ci = lhs_complex ? l_im.d : r_im.d;
        rr = (long double)(s * cr);
        ri = (long double)(s * ci);
      }
      CType rt = lhs_complex ? vtop[-1].type : vtop[0].type;
      rt.t = (rt.t & ~VT_BTYPE & ~VT_UNSIGNED & ~VT_CONSTANT & ~VT_VOLATILE) | rbt | VT_COMPLEX;
      CValue res;
      memset(&res, 0, sizeof(res));
      cplx_const_set(&res, rbt, rr, ri);
      vpop();
      vpop();
      vsetc(&rt, VT_CONST, &res);
      return;
    }
  }

  CType scalar_type;
  scalar_type.t = bt;
  scalar_type.ref = NULL;

  /* The component decomposition below requires memory operands. */
  vswap();
  gen_complex_float_materialize();
  vswap();
  gen_complex_float_materialize();

  SValue saved_lhs = vtop[-1];
  SValue saved_rhs = vtop[0];
  vpop();
  vpop();

  /* Give the result a frame slot of its own (as complex_cast_result_slot
   * does for conversions), not a reusable temp local: a temp slot is only
   * kept while a value carries its vreg, so a product pushed with vr -1
   * could be handed to the next complex operation -- a widening conversion
   * of the product itself, or a second product in one expression -- and
   * overwrite a half still to be read.  A frame slot is never handed out
   * again, so the result is disjoint from both operands as well. */
  loc = tcc_ir_frame_alloc(loc, complex_size, -elem_size);
  int res_loc = loc;

/* Push the real (comp=0) or imag (comp=1) component of sv onto the vstack.
 * If sv is scalar (was_cplx=0), real is the scalar itself; imag is 0.0.
 * A VT_CONST complex carries both components packed in its CValue (floats
 * in the lo/hi words of c.i, doubles at byte offsets 0 and 8) — extract
 * from there; incr_offset() is only meaningful for lvalues and previously
 * turned `s * (1.0+1.0i)` into `s * 1.0` (constant's imag was lost). */
#define PUSH_FCOMP(sv, was_cplx, comp)                                                                                 \
  do                                                                                                                   \
  {                                                                                                                    \
    if (!(was_cplx))                                                                                                   \
    {                                                                                                                  \
      if ((comp) == 0)                                                                                                 \
      {                                                                                                                \
        vpushv(&(sv));                                                                                                 \
      }                                                                                                                \
      else                                                                                                             \
      {                                                                                                                \
        CValue _z;                                                                                                     \
        memset(&_z, 0, sizeof(_z));                                                                                    \
        if (bt == VT_FLOAT)                                                                                            \
          _z.f = 0.0f;                                                                                                 \
        else if (bt == VT_DOUBLE)                                                                                      \
          _z.d = 0.0;                                                                                                  \
        else                                                                                                           \
          _z.ld = 0.0;                                                                                                 \
        vsetc(&scalar_type, VT_CONST, &_z);                                                                            \
      }                                                                                                                \
    }                                                                                                                  \
    else if (((sv).r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)                                                   \
    {                                                                                                                  \
      CValue _c;                                                                                                       \
      memset(&_c, 0, sizeof(_c));                                                                                      \
      if (bt == VT_FLOAT)                                                                                              \
      {                                                                                                                \
        union { float f; uint32_t u; } _x;                                                                             \
        _x.u = (comp) == 0 ? (uint32_t)((sv).c.i & 0xFFFFFFFF) : (uint32_t)((sv).c.i >> 32);                           \
        _c.f = _x.f;                                                                                                   \
      }                                                                                                                \
      else if (TYPE_IS_X87_LDOUBLE(bt))                                                                                \
      {                                                                                                                \
        long double _re, _im;                                                                                          \
        cplx_const_get(&(sv).c, bt, &_re, &_im);                                                                       \
        _c.ld = (comp) ? _im : _re;                                                                                    \
      }                                                                                                                \
      else                                                                                                             \
      {                                                                                                                \
        memcpy(&_c.d, (char *)&(sv).c + ((comp) ? 8 : 0), 8);                                                          \
      }                                                                                                                \
      vsetc(&scalar_type, VT_CONST, &_c);                                                                              \
    }                                                                                                                  \
    else                                                                                                               \
    {                                                                                                                  \
      vpushv(&(sv));                                                                                                   \
      vtop->type.t &= ~VT_COMPLEX;                                                                                     \
      if ((comp) == 1)                                                                                                 \
        incr_offset(elem_size);                                                                                        \
    }                                                                                                                  \
  } while (0)

#define STORE_FCOMP(comp)                                                                                              \
  do                                                                                                                   \
  {                                                                                                                    \
    SValue _d;                                                                                                         \
    memset(&_d, 0, sizeof(_d));                                                                                        \
    _d.type = scalar_type;                                                                                             \
    _d.r = VT_LOCAL | VT_LVAL;                                                                                         \
    _d.vr = -1;                                                                                                        \
    _d.c.i = res_loc + (comp) * elem_size;                                                                             \
    vpushv(&_d);                                                                                                       \
    vswap();                                                                                                           \
    vstore();                                                                                                          \
    vpop();                                                                                                            \
  } while (0)

  if (!lhs_complex)
  {
    /* scalar × complex: a * (c + d*i) = (a*c) + (a*d)*i */
    PUSH_FCOMP(saved_lhs, 0, 0);
    PUSH_FCOMP(saved_rhs, 1, 0);
    gen_op('*');
    STORE_FCOMP(0);

    PUSH_FCOMP(saved_lhs, 0, 0);
    PUSH_FCOMP(saved_rhs, 1, 1);
    gen_op('*');
    STORE_FCOMP(1);
  }
  else if (!rhs_complex)
  {
    /* complex × scalar: (a+b*i) * c = (a*c) + (b*c)*i */
    PUSH_FCOMP(saved_lhs, 1, 0);
    PUSH_FCOMP(saved_rhs, 0, 0);
    gen_op('*');
    STORE_FCOMP(0);

    PUSH_FCOMP(saved_lhs, 1, 1);
    PUSH_FCOMP(saved_rhs, 0, 0);
    gen_op('*');
    STORE_FCOMP(1);
  }
  else
  {
    /* complex × complex: (a+b*i)(c+d*i) = (a*c - b*d) + (a*d + b*c)*i */
    PUSH_FCOMP(saved_lhs, 1, 0);
    PUSH_FCOMP(saved_rhs, 1, 0);
    gen_op('*');
    PUSH_FCOMP(saved_lhs, 1, 1);
    PUSH_FCOMP(saved_rhs, 1, 1);
    gen_op('*');
    gen_op('-');
    STORE_FCOMP(0);

    PUSH_FCOMP(saved_lhs, 1, 0);
    PUSH_FCOMP(saved_rhs, 1, 1);
    gen_op('*');
    PUSH_FCOMP(saved_lhs, 1, 1);
    PUSH_FCOMP(saved_rhs, 1, 0);
    gen_op('*');
    gen_op('+');
    STORE_FCOMP(1);
  }

#undef PUSH_FCOMP
#undef STORE_FCOMP

  /* Push result as complex lvalue. */
  {
    SValue result;
    memset(&result, 0, sizeof(result));
    result.type.t = bt | VT_COMPLEX;
    result.r = VT_LOCAL | VT_LVAL;
    result.vr = -1;
    result.c.i = res_loc;
    vpushv(&result);
  }
}
