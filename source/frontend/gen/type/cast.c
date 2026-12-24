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

/* cast.c -- Cast lowering, including vector and char/short narrowing casts.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

#if defined TCC_TARGET_ARM64 || defined TCC_TARGET_RISCV64 || defined TCC_TARGET_ARM || defined TCC_TARGET_X86_64
#define gen_cvt_itof1 gen_cvt_itof
#else
/* generic itof for unsigned long long case */
static void gen_cvt_itof1(int t)
{
  if ((vtop->type.t & (VT_BTYPE | VT_UNSIGNED)) == (VT_LLONG | VT_UNSIGNED))
  {

    if (t == VT_FLOAT)
      vpush_helper_func(TOK___floatundisf);
#if LDOUBLE_SIZE != 8
    else if (t == VT_LDOUBLE)
      vpush_helper_func(TOK___floatundixf);
#endif
    else
      vpush_helper_func(TOK___floatundidf);
    vrott(2);
    // gfunc_call(1);
    tcc_error("3 implement me");
    vpushi(0);
    PUT_R_RET(vtop, t);
  }
  else
  {
    gen_cvt_itof(t);
  }
}
#endif

/* Reduce a value to the bit-precise integer type it now has: an unsigned one
 * wraps at N bits, a signed one is sign-extended from bit N-1.  The value lives
 * in the container, and every step of the reduction stays inside the container's
 * own value bits — which is what the IR's value model says of an op whose result
 * is that type, so a fold and the emitted code agree (a shl+asr by the bits a
 * 32-bit register has above N does not: its intermediate leaves an int8 or
 * int16 value, and known_bits reads it back as the low bits only).  Mask to N
 * bits, then for a signed type fold the top half of the range down: with
 * sign = 2^(N-1), (v & mask) ^ sign - sign is v mod 2^N in
 * [-2^(N-1), 2^(N-1)) — the same value bitint_value() gives a constant.  The
 * mask and sign are not values of the type itself, so they are pushed as the
 * container's unsigned type.  A type that fills the width its value is computed
 * in needs nothing — but a byte or short container is only the storage: the
 * arithmetic runs in a 32-bit register, and a bit-precise type is not promoted,
 * so _BitInt(8) / _BitInt(16) wrap at 8 / 16 bits like any narrower width.
 * An lvalue is skipped: what a store left in one is reduced already, and
 * reading it back extends it as its own type says — the one case where it is
 * not, a value only now converted in from a wider type, is read out of its
 * storage by gen_bitint_convert, which calls this after it.
 * docs/bugs/bitint-up-to-64.md. */
void gen_bitint_reduce(void)
{
  CType orig_type = vtop->type;
  int t = orig_type.t;
  uint64_t mask, sign;
  if (!IS_BITINT(t) || IS_BITINT_WIDE(t) || (vtop->r & VT_LVAL))
    return;
  if (BITINT_WIDTH(t) >= bitint_compute_bits(t))
    return;
  if ((vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
  {
    vtop->c.i = bitint_value(vtop->c.i, t);
    return;
  }
  mask = BITINT_MASK(t);
  vpush64(BITINT_CONTAINER(t), mask);
  gen_opic('&');
  if (t & VT_UNSIGNED)
  {
    vtop->type = orig_type;
    return;
  }
  sign = (uint64_t)1 << (BITINT_WIDTH(t) - 1);
  vpush64(BITINT_CONTAINER(t), sign);
  gen_opic('^');
  vpush64(BITINT_CONTAINER(t), sign);
  gen_opic('-');
  vtop->type = orig_type;
}

/* Is a value of type 'src' already a value of the bit-precise type 'dst', so
 * that converting it cannot change it?  Every value the source can hold must
 * lie in the target's range: a source wider than the target brings values the
 * target does not hold, a signed source has negative values no unsigned target
 * holds, and an unsigned one reaches above a signed target's top value unless
 * it is strictly narrower (C23 6.3.1.3). */
static int bitint_values_fit(int src, int dst)
{
  int m = fe_int_bits(src), n = BITINT_WIDTH(dst);
  if (m > n)
    return 0;
  if ((src & VT_UNSIGNED) == (dst & VT_UNSIGNED))
    return 1;
  return (src & VT_UNSIGNED) && m < n;
}

/* The end of a conversion.  Into a bit-precise type it reduces the value, and
 * that is needed even when the container is unchanged: 'src' says what the
 * value now held is, and gen_cast reaches 'done' with it still in the source's
 * storage whenever the two types share a container (the sbt == dbt shortcut,
 * and the same-size one with the signedness changed).  Reading that storage as
 * the target keeps the container's bits, which are the target's value only
 * when every value of the source already is one.  So read the value first, and
 * reduce it.  docs/bugs/bitint-up-to-64.md. */
static void gen_bitint_convert(int src)
{
  int t = vtop->type.t;
  /* a type that fills its container: the container's bits are its value */
  if (!IS_BITINT(t) || IS_BITINT_WIDE(t) || BITINT_WIDTH(t) >= bitint_container_bits(t))
    return;
  if ((vtop->r & VT_LVAL) && !bitint_values_fit(src, t) && !(nocode_wanted & DATA_ONLY_WANTED))
    gv(RC_TYPE(t));
  gen_bitint_reduce();
}

/* special delayed cast for char/short */
void force_charshort_cast(void)
{
  /* VT_MUSTCAST uses bits VT_MUSTCAST (0x0100) and VT_MUSTCAST<<1 (0x0200)
   * as a 2-bit field: value 1 = from int, value 2 = from long long.
   * BFGET(vtop->r, VT_MUSTCAST) doesn't work correctly for the 1-bit mask
   * when the value is 2, so extract manually. */
  int mustcast_bits = (vtop->r & (VT_MUSTCAST | (VT_MUSTCAST << 1)));
  int sbt = (mustcast_bits == BFVAL(VT_MUSTCAST, 2)) ? VT_LLONG : VT_INT;
  int dbt = vtop->type.t;
  vtop->r &= ~(VT_MUSTCAST | (VT_MUSTCAST << 1));
  vtop->type.t = sbt;
  gen_cast_s(dbt == VT_BOOL ? VT_BYTE | VT_UNSIGNED : dbt);
  vtop->type.t = dbt;
}

void gen_cast_s(int t)
{
  CType type;
  type.t = t;
  type.ref = NULL;
  gen_cast(&type);
}

/* Reinterpret-cast involving at least one GCC vector type.
 * GCC vector casts are always bitwise reinterpretations; sizes must match.
 * Three sub-cases:
 *   vec  → vec    (e.g. V2USI→V2SI):   pure type relabeling, same lvalue
 *   vec  → scalar (e.g. V2SI→long long): type relabeling, source already in mem
 *   scalar → vec  (e.g. 0LL→V2SI):     store scalar to temp, return vec lvalue
 */
static void gen_cast_vector(CType *dst_type)
{
  int src_is_vec = is_vector_type(&vtop->type);
  int src_align, dst_align;
  int src_size = type_size(&vtop->type, &src_align);
  int dst_size = type_size(dst_type, &dst_align);

  if (src_size != dst_size)
    tcc_error("cannot reinterpret-cast vector/scalar of different sizes (%d vs %d bytes)", src_size, dst_size);

  if (src_is_vec)
  {
    /* vec→vec or vec→scalar: source is already an lvalue in memory.
     * Just relabel the type; the subsequent LOAD (if any) uses the new width. */
    vtop->type = *dst_type;
    return;
  }

  /* scalar→vec: must materialise the scalar value into a stack slot and
   * hand it back as a vector lvalue.  Skip code emission during size-only
   * passes (DIF_SIZE_ONLY) — a pure type relabel is enough there. */
  if (nocode_wanted)
  {
    vtop->type = *dst_type;
    return;
  }

  /* If the scalar source is already an lvalue in memory and the byte size
   * matches, the bytes are already laid out as the vector representation —
   * a relabel suffices and avoids an extra temp + copy.  This is common in
   * cast chains like (V2SI)(long long)v where the round-trip would otherwise
   * spill through a fresh local. */
    /* a local or parameter that lives in a register has no memory image */
  if ((vtop->r & VT_LVAL) && src_size == dst_size && !(vtop->r & VT_PARAM) &&
      !((vtop->r & VT_VALMASK) == VT_LOCAL && vtop->vr != -1))
  {
    vtop->type = *dst_type;
    return;
  }

  int vr_tmp;
  int loc = get_temp_local_var(dst_size, dst_size > 8 ? 8 : dst_size, &vr_tmp);

  /* Push a destination SValue typed as the *scalar* source so vstore() emits
   * the correct-width STORE instruction. */
  SValue dst_sv;
  memset(&dst_sv, 0, sizeof(dst_sv));
  dst_sv.type = vtop->type; /* scalar type — correct store width */
  dst_sv.r = VT_LOCAL | VT_LVAL;
  dst_sv.vr = vr_tmp;
  dst_sv.c.i = loc;

  vpushv(&dst_sv); /* stack: ..., scalar, temp_dst  */
  vswap();         /* stack: ..., temp_dst, scalar   */
  vstore();        /* emit STORE scalar→temp; stack: ..., scalar */
  vtop--;          /* drop scalar; stack: ...        */

  /* Return the temp slot as a vector lvalue. */
  dst_sv.type = *dst_type;
  vpushv(&dst_sv);
}

/* The result of a complex conversion: its parts are stored by stack offset
 * (vr -1, not ASSIGNs to a temp vreg), and a temp slot is only kept while a
 * value carries its vreg -- the next temp reused it under the pushed result
 * (`e * f` with f converted read the product's own temp).  A frame slot of its
 * own is never handed out again.  Constant conversions use this too: two
 * operands converted in one expression must not share a temporary. */
static int complex_cast_result_slot(int size, int align)
{
  loc = tcc_ir_frame_alloc(loc, size, -align);
  return loc;
}

static int complex_element_size(int bt)
{
  if (is_float(bt))
    return CPLX_FP_ELEM_SIZE(bt);
  return btype_size(bt);
}

/* Lower a runtime conversion involving a complex value one element at a time.
 * The scalar cast machinery cannot represent a complex integer as one value on
 * ARMv8-M: _Complex long long is a 16-byte pair, while the IR scalar path only
 * knows about one 64-bit value.  Going through a temporary also gives rvalues
 * (including call results) an address before their two elements are read. */
static void gen_cast_complex_runtime(CType *dst_type, int sbt, int dbt)
{
  int src_complex = (vtop->type.t & VT_COMPLEX) != 0;
  int dst_complex = (dst_type->t & VT_COMPLEX) != 0;
  int src_bt = sbt & VT_BTYPE;
  int dst_bt = dbt & VT_BTYPE;
  int src_elem_size = complex_element_size(src_bt);
  int dst_elem_size = complex_element_size(dst_bt);

  if (src_complex && dst_bt == VT_BOOL && !dst_complex)
  {
    /* complex -> _Bool is `z != 0`: false only when both parts are zero (the real element alone is not the value) */
    gen_test_zero(TOK_NE);
    gen_cast(dst_type);
    return;
  }

  if (!src_complex && dst_complex)
  {
    int result_loc = complex_cast_result_slot(2 * dst_elem_size, dst_elem_size);
    CType dst_elem_type = *dst_type;
    dst_elem_type.t &= ~VT_COMPLEX;

    SValue source = *vtop;
    vpop();

    /* real = converted source */
    vpushv(&source);
    gen_cast(&dst_elem_type);
    {
      SValue dst;
      memset(&dst, 0, sizeof(dst));
      dst.type = dst_elem_type;
      dst.r = VT_LOCAL | VT_LVAL;
      /* A component store must carry its byte offset; ASSIGN treats one
       * temp-local vreg as a single value and would collapse both halves. */
      dst.vr = -1;
      dst.c.i = result_loc;
      vpushv(&dst);
      vswap();
      vstore();
      vpop();
    }

    /* imag = 0 */
    {
      SValue dst;
      memset(&dst, 0, sizeof(dst));
      dst.type = dst_elem_type;
      dst.r = VT_LOCAL | VT_LVAL;
      dst.vr = -1;
      dst.c.i = result_loc + dst_elem_size;
      vpushv(&dst);
      CValue zero;
      memset(&zero, 0, sizeof(zero));
      vsetc(&dst_elem_type, VT_CONST, &zero);
      vstore();
      vpop();
    }

    SValue result;
    memset(&result, 0, sizeof(result));
    result.type = *dst_type;
    result.r = VT_LOCAL | VT_LVAL;
    result.vr = -1;
    result.c.i = result_loc;
    vpushv(&result);
    return;
  }

  /* A complex rvalue has no address from which to select its real element. */
  if (!(vtop->r & VT_LVAL))
  {
    int source_vr;
    int source_loc = get_temp_local_var(2 * src_elem_size, src_elem_size, &source_vr);
    SValue source_slot;
    memset(&source_slot, 0, sizeof(source_slot));
    source_slot.type = vtop->type;
    source_slot.r = VT_LOCAL | VT_LVAL;
    source_slot.vr = source_vr;
    source_slot.c.i = source_loc;
    vpushv(&source_slot);
    vswap();
    vstore();
    vpop();
    vpushv(&source_slot);
  }

  if (src_complex && !dst_complex)
  {
    /* The real element is at offset zero; strip VT_COMPLEX before casting. */
    vtop->type.t &= ~VT_COMPLEX;
    gen_cast(dst_type);
    return;
  }

  /* complex -> complex, with different element widths */
  {
    int result_loc = complex_cast_result_slot(2 * dst_elem_size, dst_elem_size);
    SValue source = *vtop;
    vpop();

    CType source_elem_type = source.type;
    source_elem_type.t &= ~VT_COMPLEX;
    CType dst_elem_type = *dst_type;
    dst_elem_type.t &= ~VT_COMPLEX;

    for (int part = 0; part < 2; part++)
    {
      SValue component = source;
      component.type = source_elem_type;
      vpushv(&component);
      if (part)
        incr_offset(src_elem_size);
      gen_cast(&dst_elem_type);

      SValue dst;
      memset(&dst, 0, sizeof(dst));
      dst.type = dst_elem_type;
      dst.r = VT_LOCAL | VT_LVAL;
      dst.vr = -1;
      dst.c.i = result_loc + part * dst_elem_size;
      vpushv(&dst);
      vswap();
      vstore();
      vpop();
    }

    SValue result;
    memset(&result, 0, sizeof(result));
    result.type = *dst_type;
    result.r = VT_LOCAL | VT_LVAL;
    result.vr = -1;
    result.c.i = result_loc;
    vpushv(&result);
  }
}

/* -------------------------------------------------------------------------
 * binary16: _Float16, __fp16
 *
 * A half is a storage type.  An rvalue is the 16-bit IEEE 754 image in a core
 * register (is_float() is false for VT_HALF, so the register allocator and the
 * call lowering treat it as the 16-bit value it is), a half constant keeps
 * that image in CValue.i, and no arithmetic reads a half directly: every use
 * converts it, through float -- the type a half is converted to in an
 * expression (C23 6.3.1.5).  The runtime helpers are the libgcc names.
 * ------------------------------------------------------------------------- */

/* A constant as the float value it denotes: the form a conversion to a half
 * goes through at runtime too (an int becomes a float, then a half), so a
 * folded constant and the runtime helper agree on the result. */
static float half_const_as_float(const SValue *sv, int sbt)
{
  int bt = sbt & VT_BTYPE;
  if (bt == VT_FLOAT)
    return sv->c.f;
  if (bt == VT_BF16)
    return tcc_bf16_bits_to_float((uint16_t)sv->c.i); /* the image it stands for */
  if (bt == VT_DOUBLE)
    return (float)sv->c.d;
  if (bt == VT_LDOUBLE)
    return (float)sv->c.ld;
  if (bt == VT_LLONG)
    return (sbt & VT_UNSIGNED) ? (float)(uint64_t)sv->c.i : (float)(int64_t)sv->c.i;
  if (sbt & VT_UNSIGNED)
    return (float)(uint32_t)sv->c.i;
  return (float)(int32_t)sv->c.i;
}

/* A runtime conversion with a half in it, emitted as the helper calls the
 * soft-float runtime has: __gnu_h2f_ieee / __gnu_f2h_ieee for float,
 * __truncdfhf2 for double (the only one that is not a round trip through
 * float). */
static void gen_cvt_half_runtime(CType *type)
{
  int sbt = vtop->type.t & VT_BTYPE;
  int dbt = type->t & VT_BTYPE;

  if (dbt == VT_HALF)
  {
    if (sbt == VT_FLOAT)
      gen_builtin_libcall(TOK___gnu_f2h_ieee, 1, VT_HALF);
    else if (sbt == VT_DOUBLE || sbt == VT_LDOUBLE)
      gen_builtin_libcall(TOK___truncdfhf2, 1, VT_HALF);
    else
    {
      gen_cast_s(VT_FLOAT); /* the int becomes a float, as the runtime does */
      gen_builtin_libcall(TOK___gnu_f2h_ieee, 1, VT_HALF);
    }
    return;
  }

  /* from a half: the float it stands for, then the rest as any other float */
  gen_builtin_libcall(TOK___gnu_h2f_ieee, 1, VT_FLOAT);
  gen_cast(type);
}

/* -------------------------------------------------------------------------
 * bfloat16: __bf16
 *
 * The same storage-only scheme as the half above, with the conversions bf16
 * has: it is the top 16 bits of a float, so bf16 -> float is exact
 * (__extendbfsf2) and float -> bf16 rounds on bit 16 (__truncsfbf2), with
 * __truncdfbf2 for a double.  A bf16 constant keeps its 16-bit image in
 * CValue.i, like a half's.
 * ------------------------------------------------------------------------- */

/* A constant as the bf16 image it denotes.  A double (and a 32-bit integer,
 * which becomes a double first -- a double holds every int32/uint32 exactly, so
 * that is a single rounding, as gcc's is) rounds straight to bf16; a 64-bit
 * integer rounds directly so it does not round twice through double; a float
 * rounds on bit 16. */
static uint16_t bf16_const_bits(const SValue *sv, int sbt)
{
  int bt = sbt & VT_BTYPE;
  if (bt == VT_FLOAT)
    return tcc_float_to_bf16_bits(sv->c.f);
  if (bt == VT_DOUBLE)
    return tcc_double_to_bf16_bits(sv->c.d);
  if (bt == VT_LDOUBLE)
    return tcc_double_to_bf16_bits((double)sv->c.ld);
  if (bt == VT_LLONG)
    return (sbt & VT_UNSIGNED) ? tcc_u64_to_bf16_bits((uint64_t)sv->c.i) : tcc_i64_to_bf16_bits((int64_t)sv->c.i);
  if (sbt & VT_UNSIGNED)
    return tcc_double_to_bf16_bits((double)(uint32_t)sv->c.i);
  return tcc_double_to_bf16_bits((double)(int32_t)sv->c.i);
}

/* A runtime conversion with a bf16 in it, emitted as the helper calls the
 * soft-float runtime has: __extendbfsf2 for bf16 -> float, __truncsfbf2 for
 * float -> bf16, __truncdfbf2 for double (and for a 32-bit integer, which
 * becomes a double first, as gcc's does), __floatdibf/__floatundibf for
 * 64-bit integers. */
static void gen_cvt_bf16_runtime(CType *type)
{
  int sbt = vtop->type.t & VT_BTYPE;
  int dbt = type->t & VT_BTYPE;

  if (dbt == VT_BF16)
  {
    if (sbt == VT_FLOAT)
      gen_builtin_libcall(TOK___truncsfbf2, 1, VT_BF16);
    else if (sbt == VT_DOUBLE || sbt == VT_LDOUBLE)
      gen_builtin_libcall(TOK___truncdfbf2, 1, VT_BF16);
    else if (sbt == VT_LLONG)
      gen_builtin_libcall((vtop->type.t & VT_UNSIGNED) ? TOK___floatundibf : TOK___floatdibf, 1, VT_BF16);
    else
    {
      gen_cast_s(VT_DOUBLE); /* exact for 32-bit integers, so one rounding */
      gen_builtin_libcall(TOK___truncdfbf2, 1, VT_BF16);
    }
    return;
  }

  /* from a bf16: the float it stands for, then the rest as any other float */
  gen_builtin_libcall(TOK___extendbfsf2, 1, VT_FLOAT);
  gen_cast(type);
}

static void cplx_part_set(CValue *cv, int bt, long double v)
{
  memset(cv, 0, sizeof *cv);
  if (bt == VT_LDOUBLE)
    cv->ld = v;
  else
    cv->d = (double)v;
}

/* A constant _Complex long long (16 bytes): the real half is c.i, the
 * imaginary one the CValue's bytes 8-15.  Only a constant expression keeps
 * one (static initializers); code takes its halves from a slot. */
uint64_t cplx_llong_imag(const CValue *cv)
{
  uint64_t v;
  memcpy(&v, (const char *)cv + 8, sizeof v);
  return v;
}

/* vtop becomes the constant `re` + `im`i of `type`, a _Complex long long */
void cplx_llong_const(const CType *type, uint64_t re, uint64_t im)
{
  CValue cv;
  memset(&cv, 0, sizeof cv);
  memcpy(&cv, &re, sizeof re);
  memcpy((char *)&cv + 8, &im, sizeof im);
  vpop();
  vsetc((CType *)type, VT_CONST, &cv);
}

/* A constant floating complex on vtop to the integer _Complex `type`: each
 * part converts as a real constant of type `part_bt` does.  A _Complex long
 * long is 16 bytes: it is left on vtop as a slot. */
static __attribute__((noinline)) void cplx_const_to_int_complex(CType *type, int part_bt, long double re, long double im)
{
  CType elem = *type, part = {0};
  uint64_t v[2];
  elem.t &= ~VT_COMPLEX;
  part.t = part_bt;
  for (int i = 0; i < 2; i++)
  {
    CValue cv;
    cplx_part_set(&cv, part_bt, i ? im : re);
    vsetc(&part, VT_CONST, &cv);
    gen_cast(&elem);
    v[i] = vtop->c.i;
    vpop();
  }
  if ((type->t & VT_BTYPE) == VT_LLONG && CPLX_STATIC_VALUE)
  {
    cplx_llong_const(type, v[0], v[1]);
    return;
  }
  if ((type->t & VT_BTYPE) == VT_LLONG)
  {
    const int loc = complex_cast_result_slot(16, 8);
    SValue sv;
    memset(&sv, 0, sizeof(sv));
    sv.r = VT_LOCAL | VT_LVAL;
    sv.vr = -1;
    vpop();
    for (int i = 0; i < 2; i++)
    {
      sv.type = elem;
      sv.c.i = loc + i * 8;
      vpushv(&sv);
      vpush64(elem.t, v[i]);
      vstore();
      vpop();
    }
    sv.type = *type;
    sv.c.i = loc;
    vpushv(&sv);
    return;
  }
  const int shift = btype_size(type->t & VT_BTYPE) * 8;
  const uint64_t mask = (1ULL << shift) - 1;
  vtop->c.i = (v[1] & mask) << shift | (v[0] & mask);
  vtop->type = *type;
}

/* cast 'vtop' to 'type'. Casting to bitfields is forbidden. */
void gen_cast(CType *type)
{
  int sbt, dbt, sf, df, c, src_t;
  int dbt_bt, sbt_bt, ds, ss, bits, trunc;

  /* Casting a local array to a pointer decays it to an escaping pointer,
   * unless the result is immediately dereferenced or subscripted (an
   * lvalue find_sv_const_init can still match by offset). */
  if ((type->t & VT_BTYPE) == VT_PTR && tok != '*' && tok != '[')
    const_init_forget_local_addr(vtop);

  /* an error union is only ever cast to itself (gen_assign_cast) */
  if ((MAYBE_ERRUNION(&vtop->type) || MAYBE_ERRUNION(type)) &&
      (type_is_errunion(&vtop->type) || type_is_errunion(type)) && vtop->type.ref != type->ref)
  {
    if (!type_is_errunion(&vtop->type))
      tcc_error("a cast to an error union: assign the value instead");
    if ((type->t & VT_BTYPE) == VT_VOID)
      yasc_errunion_discarded();
    yasc_errunion_misuse();
  }

  /* a slice is only ever cast to itself, or to void (yasc_slice_assign
     converted what an assignment may) */
  if ((MAYBE_ERRUNION(&vtop->type) || MAYBE_ERRUNION(type)) && (type_is_slice(&vtop->type) || type_is_slice(type)) &&
      vtop->type.ref != type->ref && (type->t & VT_BTYPE) != VT_VOID)
  {
    if (!type_is_slice(&vtop->type))
      tcc_error("a cast to a slice: assign an array or a slice, or slice it, p[0:n]");
    yasc_slice_misuse();
  }

  if (type->t & VT_RODATA_REL)
    rodata_rel_store_error();

  if (IS_BITINT_WIDE(vtop->type.t) || IS_BITINT_WIDE(type->t))
  {
    wide_bitint_cast(type);
    return;
  }

  if (is_transparent_union_type(type))
  {
    CType *member_type = find_assignable_transparent_union_member(type);
    if (member_type)
    {
      gen_cast(member_type);
      return;
    }
  }

  /* special delayed cast for char/short */
  /* VT_MUSTCAST uses bits 0x100-0x200 as a 2-bit field, but VT_NONCONST
     also occupies bit 0x200.  VT_MUSTCAST only applies to register values
     (char/short stored in int registers), never to VT_CONST values.
     Skip when the value is a constant to avoid misinterpreting VT_NONCONST
     as part of the VT_MUSTCAST field. */
  if ((vtop->r & (VT_MUSTCAST | (VT_MUSTCAST << 1))) && (vtop->r & VT_VALMASK) != VT_CONST)
    force_charshort_cast();

  /* bitfields first get cast to ints */
  if (vtop->type.t & VT_BITFIELD)
    gv(RC_INT);
  /* a byte-reversed member is converted from its loaded value, never by
     relabelling the lvalue */
  if ((vtop->r & VT_LVAL) && vtop->sso_reversed && (type->t & VT_BTYPE) != VT_VOID)
    gv(RC_TYPE(vtop->type.t));

  if (IS_ENUM(type->t) && type->ref->c < 0)
    tcc_error("cast to incomplete type");

  /* GCC vector reinterpret cast: handle before the scalar btype machinery.
   * Skip void casts — (void)vec is handled by the normal path (just pops). */
  if ((type->t & VT_BTYPE) != VT_VOID && (is_vector_type(&vtop->type) || is_vector_type(type)))
  {
    gen_cast_vector(type);
    return;
  }

  dbt = type->t & (VT_BTYPE | VT_UNSIGNED);
  sbt = vtop->type.t & (VT_BTYPE | VT_UNSIGNED);
  if (sbt == VT_FUNC)
    sbt = VT_PTR;

  /* Constant complex float/double cast: intercept before sbt==dbt shortcut.
   * When VT_COMPLEX flag changes but base type is the same (e.g. double → _Complex double),
   * we still need to repack the CValue. Force entry into the main cast body. */
  if (sbt == dbt && ((vtop->type.t ^ type->t) & VT_COMPLEX) &&
      (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
  {
    /* Force sbt != dbt so we enter the main cast body below,
     * where the complex constant cast handler will pick this up. */
    goto process_cast;
  }

  /* Non-constant casts involving a complex value must be component-wise.
   * This includes different integer widths: the generic scalar machinery
   * would otherwise treat a complex pair as one scalar or pass the source
   * data as a pointer. */
  if ((type->t & VT_BTYPE) != VT_VOID &&
      ((vtop->type.t | type->t) & VT_COMPLEX) &&
      (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) != VT_CONST &&
      (!((vtop->type.t & VT_COMPLEX) && (type->t & VT_COMPLEX)) || sbt != dbt))
  {
    gen_cast_complex_runtime(type, sbt, dbt);
    return;
  }

  /* Complex → complex with a different float base (_Complex float ↔
   * _Complex double): convert component-wise through a temp local.  Without
   * this the generic scalar machinery below reinterprets the complex pair
   * as one scalar — `(_Complex double)a_complex_float` produced garbage. */
  if ((vtop->type.t & VT_COMPLEX) && (type->t & VT_COMPLEX) && (sbt & VT_BTYPE) != (dbt & VT_BTYPE) &&
      is_float(sbt & VT_BTYPE) && is_float(dbt & VT_BTYPE))
  {
    int src_bt2 = sbt & VT_BTYPE;
    int dst_bt2 = dbt & VT_BTYPE;
    int src_sz = CPLX_FP_ELEM_SIZE(src_bt2);
    int dst_sz = CPLX_FP_ELEM_SIZE(dst_bt2);

    if ((vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
    {
      /* Constant: extract both components from the packed CValue, convert
       * in the compiler, repack for the destination base type. */
      long double re, im;
      CValue cv;
      cplx_const_get(&vtop->c, src_bt2, &re, &im);
      cplx_const_set(&cv, dst_bt2, re, im);
      vtop->type = *type;
      vtop->c = cv;
      return;
    }

    /* Runtime: the source must be addressable; complex arithmetic results
     * and variables are lvalues already.  Spill a bare rvalue first. */
    if (!(vtop->r & VT_LVAL))
    {
      int sp_vr;
      int sp_loc = get_temp_local_var(2 * src_sz, src_sz, &sp_vr);
      SValue sp;
      memset(&sp, 0, sizeof(sp));
      sp.type = vtop->type;
      sp.r = VT_LOCAL | VT_LVAL;
      sp.vr = sp_vr;
      sp.c.i = sp_loc;
      vpushv(&sp);
      vswap();
      vstore();
      vpop();
      vpushv(&sp);
    }

    SValue src_sv = *vtop;
    vpop();

    int res_loc = complex_cast_result_slot(2 * dst_sz, dst_sz);
    for (int comp = 0; comp < 2; comp++)
    {
      SValue comp_sv = src_sv;
      comp_sv.type.t = src_bt2;
      vpushv(&comp_sv);
      if (comp)
        incr_offset(src_sz);
      gen_cast_s(dst_bt2);
      SValue dst;
      memset(&dst, 0, sizeof(dst));
      dst.type.t = dst_bt2;
      dst.r = VT_LOCAL | VT_LVAL;
      /* Component stores use the explicit stack offset, not ASSIGN to the
       * whole complex temp vreg. */
      dst.vr = -1;
      dst.c.i = res_loc + comp * dst_sz;
      vpushv(&dst);
      vswap();
      vstore();
      vpop();
    }

    SValue result;
    memset(&result, 0, sizeof(result));
    result.type = *type;
    result.r = VT_LOCAL | VT_LVAL;
    result.vr = -1;
    result.c.i = res_loc;
    vpushv(&result);
    return;
  }

again:
  if (sbt != dbt)
  {
  process_cast:
    sf = is_float(sbt);
    df = is_float(dbt);
    dbt_bt = dbt & VT_BTYPE;
    sbt_bt = sbt & VT_BTYPE;
    if (dbt_bt == VT_VOID)
    {
      /* `(void)*p` on volatile storage is a mandated read, and this cast is
       * where the type that says so disappears — so perform the load here,
       * before the operand becomes an untyped discard. */
      gv_discarded_volatile();
      goto done;
    }
    if (sbt_bt == VT_VOID)
    {
    error:
      cast_error(&vtop->type, type);
    }

    c = (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;
#if !defined TCC_IS_NATIVE && !defined TCC_IS_NATIVE_387
    /* don't try to convert to ldouble when cross-compiling
       (except when it's '0' which is needed for arm:gen_negf())
       Exception: complex constant casts use memcpy-based repacking that
       doesn't depend on the host's long double representation, so keep
       c=1 for those to avoid falling into the scalar float-to-float path
       which would corrupt the packed {real,imag} CValue. */
    if (dbt_bt == VT_LDOUBLE && !nocode_wanted && (sf || vtop->c.i != 0) && !((vtop->type.t | type->t) & VT_COMPLEX))
      c = 0;
#endif

    /* A half or bfloat16 constant beside a complex type.  Its stored image is
     * 16 bits no complex-constant path below reads as such (they take it for
     * an integer, or write a float where the image goes): a source becomes
     * the float it stands for, and a complex source for a half destination
     * gives its real part first; the half blocks further down finish. */
    if (c && !(vtop->type.t & type->t & VT_COMPLEX) && ((vtop->type.t | type->t) & VT_COMPLEX))
    {
      const int src_half = sbt_bt == VT_HALF || sbt_bt == VT_BF16;
      const int dst_half = dbt_bt == VT_HALF || dbt_bt == VT_BF16;
      if (src_half && !(vtop->type.t & VT_COMPLEX))
      {
        vtop->c.f = sbt_bt == VT_HALF ? tcc_half_bits_to_float((uint16_t)vtop->c.i)
                                      : tcc_bf16_bits_to_float((uint16_t)vtop->c.i);
        vtop->type.t = (vtop->type.t & ~(VT_BTYPE | VT_UNSIGNED | VT_LONG)) | VT_FLOAT;
        sbt = VT_FLOAT;
        goto again;
      }
      if (dst_half && (vtop->type.t & VT_COMPLEX))
      {
        gen_cast_s(vtop->type.t & ~VT_COMPLEX); /* the real part */
        sbt = vtop->type.t & (VT_BTYPE | VT_UNSIGNED);
        goto again;
      }
    }

    /* Handle complex integer constant casts */
    if (c && ((vtop->type.t & VT_COMPLEX) || (type->t & VT_COMPLEX)) && !is_float(vtop->type.t & VT_BTYPE) &&
        !is_float(type->t & VT_BTYPE))
    {
      int src_complex = (vtop->type.t & VT_COMPLEX) != 0;
      int dst_complex = (type->t & VT_COMPLEX) != 0;
      int src_bt = vtop->type.t & VT_BTYPE;
      int dst_bt = type->t & VT_BTYPE;

      if (!src_complex && dst_complex)
      {
        /* int → _Complex int: real = value, imag = 0 */
        uint64_t mask = (dst_bt == VT_LLONG) ? 0xFFFFFFFFFFFFFFFFULL : ((1ULL << (btype_size(dst_bt) * 8)) - 1);
        uint64_t real_val = vtop->c.i & mask;

        /* A _Complex long long is 16 bytes, so its zero imaginary half cannot
         * remain in the single 64-bit CValue used for scalar constants.  If
         * it did, call lowering would read the real half twice. */
        if (dst_bt == VT_LLONG)
        {
          int src_shift = btype_size(src_bt) * 8;
          uint64_t src_mask = (src_bt == VT_LLONG) ? ~0ULL : ((1ULL << src_shift) - 1);
          real_val = vtop->c.i & src_mask;
          if (!(vtop->type.t & VT_UNSIGNED) && src_shift < 64 && (real_val & (1ULL << (src_shift - 1))))
            real_val |= ~src_mask;
          if (CPLX_STATIC_VALUE)
          {
            cplx_llong_const(type, real_val, 0);
            goto done;
          }

          int mat_loc = complex_cast_result_slot(16, 8);
          CType elem_type = *type;
          elem_type.t &= ~VT_COMPLEX;
          vpop();
          for (int part = 0; part < 2; part++)
          {
            SValue dst;
            memset(&dst, 0, sizeof(dst));
            dst.type = elem_type;
            dst.r = VT_LOCAL | VT_LVAL;
            dst.vr = -1;
            dst.c.i = mat_loc + part * 8;
            vpushv(&dst);
            CValue cv;
            memset(&cv, 0, sizeof(cv));
            cv.i = part ? 0 : real_val;
            vsetc(&elem_type, VT_CONST, &cv);
            vstore();
            vpop();
          }
          SValue result;
          memset(&result, 0, sizeof(result));
          result.type = *type;
          result.r = VT_LOCAL | VT_LVAL;
          result.vr = -1;
          result.c.i = mat_loc;
          vpushv(&result);
          goto done;
        }
        vtop->c.i = real_val; /* imag = 0, real = truncated value */
      }
      else if (src_complex && dst_complex && dst_bt == VT_LLONG && src_bt != VT_LLONG)
      {
        /* Two 64-bit elements do not fit the packed 64-bit constant: widen
           into a temp local (sign/zero extension per the source type). */
        int src_shift = btype_size(src_bt) * 8;
        uint64_t src_mask = (1ULL << src_shift) - 1;
        uint64_t real_val = vtop->c.i & src_mask;
        uint64_t imag_val = (vtop->c.i >> src_shift) & src_mask;
        int is_unsigned = (vtop->type.t & VT_UNSIGNED) != 0;
        if (CPLX_STATIC_VALUE)
        {
          if (!is_unsigned && (real_val >> (src_shift - 1)) & 1)
            real_val |= ~src_mask;
          if (!is_unsigned && (imag_val >> (src_shift - 1)) & 1)
            imag_val |= ~src_mask;
          cplx_llong_const(type, real_val, imag_val);
          goto done;
        }
        int mat_loc = complex_cast_result_slot(16, 8);
        CType elem_type = *type;
        elem_type.t &= ~VT_COMPLEX;
        vpop();
        for (int part = 0; part < 2; part++)
        {
          uint64_t v = part ? imag_val : real_val;
          if (!is_unsigned && (v >> (src_shift - 1)) & 1)
            v |= ~src_mask;
          SValue dst;
          memset(&dst, 0, sizeof(dst));
          dst.type = elem_type;
          dst.r = VT_LOCAL | VT_LVAL;
          dst.vr = -1;
          dst.c.i = mat_loc + part * 8;
          vpushv(&dst);
          vpush64(dst_bt, v);
          vstore();
          vpop();
        }
        {
          SValue res;
          memset(&res, 0, sizeof(res));
          res.type = *type;
          res.r = VT_LOCAL | VT_LVAL;
          res.vr = -1;
          res.c.i = mat_loc;
          vpushv(&res);
        }
      }
      else if (src_complex && dst_complex && dst_bt == VT_LLONG)
      {
        /* _Complex long long to itself, or a signedness change: both halves
           stay as they are */
      }
      else if (src_complex && dst_complex)
      {
        /* _Complex int → _Complex int (different sizes): extract, truncate, repack */
        int src_shift = btype_size(src_bt) * 8;
        int dst_shift = btype_size(dst_bt) * 8;
        uint64_t src_mask = (src_bt == VT_LLONG) ? 0xFFFFFFFFFFFFFFFFULL : ((1ULL << src_shift) - 1);
        uint64_t dst_mask = (dst_bt == VT_LLONG) ? 0xFFFFFFFFFFFFFFFFULL : ((1ULL << dst_shift) - 1);
        uint64_t real_val = vtop->c.i & src_mask;
        uint64_t imag_val = (src_shift >= 64) ? cplx_llong_imag(&vtop->c) : (vtop->c.i >> src_shift) & src_mask;
        /* Widening a signed source must extend each part, not just mask it.
         * Otherwise -1 in a short part becomes 0xffff in an int part. */
        if (src_shift < dst_shift && src_shift < 64 && !(vtop->type.t & VT_UNSIGNED))
        {
          if ((real_val >> (src_shift - 1)) & 1)
            real_val |= ~src_mask;
          if ((imag_val >> (src_shift - 1)) & 1)
            imag_val |= ~src_mask;
        }
        real_val &= dst_mask;
        imag_val &= dst_mask;
        vtop->c.i = (imag_val << dst_shift) | real_val;
      }
      else if (src_complex && !dst_complex)
      {
        int src_shift = btype_size(src_bt) * 8;
        uint64_t src_mask = (src_bt == VT_LLONG) ? 0xFFFFFFFFFFFFFFFFULL : ((1ULL << src_shift) - 1);
        if (dst_bt == VT_BOOL)
        {
          /* _Complex int → _Bool: nonzero if either part is nonzero */
          uint64_t imag_val = (src_shift >= 64) ? cplx_llong_imag(&vtop->c) : (vtop->c.i >> src_shift) & src_mask;
          vtop->c.i = ((vtop->c.i & src_mask) != 0) || (imag_val != 0);
        }
        else
        {
          /* _Complex int → int: extract real part only */
          vtop->c.i = vtop->c.i & src_mask;
        }
      }
      vtop->type = *type;
      goto done;
    }

    /* Handle complex float/double constant casts.
     * Complex float is packed as {real_bits, imag_bits} in CValue.i (64 bits).
     * Complex double is packed as {real, imag} in CValue bytes [0:7] and [8:15].
     * This must be handled before the scalar constant folding code which would
     * corrupt the packed representation. */
    if (c && ((vtop->type.t & VT_COMPLEX) || (type->t & VT_COMPLEX)) &&
        (is_float(vtop->type.t & VT_BTYPE) || is_float(type->t & VT_BTYPE)))
    {
      int src_complex = (vtop->type.t & VT_COMPLEX) != 0;
      int dst_complex = (type->t & VT_COMPLEX) != 0;
      int src_bt = vtop->type.t & VT_BTYPE;
      int dst_bt = type->t & VT_BTYPE;

      /* Extract real and imaginary parts from the source CValue.  An
       * integer converts through double unless the destination is an x87
       * long double (the double rounding is what the other types get). */
#define CPLX_CVT_I(x) (TYPE_IS_X87_LDOUBLE(dst_bt) ? (long double)(x) : (long double)(double)(x))
      long double src_real = 0.0, src_imag = 0.0;
      if (src_complex)
      {
        if (!is_float(src_bt))
        {
          /* Complex int: parts packed as (imag << shift | real) in CValue.i */
          int shift = btype_size(src_bt) * 8;
          uint64_t mask = (shift >= 64) ? ~0ULL : ((1ULL << shift) - 1);
          uint64_t re_u = vtop->c.i & mask;
          uint64_t im_u = (shift >= 64) ? cplx_llong_imag(&vtop->c) : ((vtop->c.i >> shift) & mask);
          if (vtop->type.t & VT_UNSIGNED)
          {
            src_real = CPLX_CVT_I(re_u);
            src_imag = CPLX_CVT_I(im_u);
          }
          else
          {
            if (shift < 64)
            {
              uint64_t sign = 1ULL << (shift - 1);
              re_u = (re_u ^ sign) - sign;
              im_u = (im_u ^ sign) - sign;
            }
            src_real = CPLX_CVT_I((int64_t)re_u);
            src_imag = CPLX_CVT_I((int64_t)im_u);
          }
        }
        else if (src_bt == VT_FLOAT)
        {
          /* Complex float: packed as {float_real, float_imag} in CValue.i */
          union
          {
            float f;
            uint32_t u;
          } r, i;
          r.u = (uint32_t)(vtop->c.i & 0xFFFFFFFF);
          i.u = (uint32_t)(vtop->c.i >> 32);
          src_real = r.f;
          src_imag = i.f;
        }
        else
          cplx_const_get(&vtop->c, src_bt, &src_real, &src_imag);
      }
      else
      {
        /* Real scalar → complex: imag = 0 */
        if (src_bt == VT_FLOAT)
          src_real = vtop->c.f;
        else if (src_bt == VT_DOUBLE)
          src_real = vtop->c.d;
        else if (src_bt == VT_LDOUBLE)
          src_real = TYPE_IS_X87_LDOUBLE(src_bt) ? vtop->c.ld : (long double)(double)vtop->c.ld;
        else if (vtop->type.t & VT_UNSIGNED)
        {
          int sz = btype_size(src_bt);
          uint64_t u = (sz < 8) ? ((uint64_t)vtop->c.i & ((1ULL << (sz * 8)) - 1)) : (uint64_t)vtop->c.i;
          src_real = CPLX_CVT_I(u);
        }
        else
          src_real = CPLX_CVT_I((int64_t)vtop->c.i); /* integer to real */
        src_imag = 0.0;
      }

      if (!is_float(dst_bt) && dst_bt != VT_BOOL)
      {
        const int part_bt = TYPE_IS_X87_LDOUBLE(src_bt) ? VT_LDOUBLE : VT_DOUBLE;
        if (dst_complex)
        {
          cplx_const_to_int_complex(type, part_bt, src_real, src_imag);
          goto done;
        }
        /* The real part, converted as a real constant of the source is */
        vtop->type.t = part_bt;
        vtop->type.ref = NULL;
        cplx_part_set(&vtop->c, part_bt, src_real);
        sbt = part_bt;
        goto again;
      }
      else if (dst_complex)
      {
        /* Pack into destination complex format */
        cplx_const_set(&vtop->c, dst_bt, src_real, src_imag);
      }
      else if (dst_bt == VT_BOOL)
      {
        /* → _Bool: nonzero if either part is nonzero */
        vtop->c.i = (src_real != 0.0L || src_imag != 0.0L);
      }
      else
      {
        /* Complex → real scalar: extract real part only */
        if (dst_bt == VT_FLOAT)
          vtop->c.f = (float)src_real;
        else if (dst_bt == VT_DOUBLE)
          vtop->c.d = (double)src_real;
        else
          vtop->c.ld = TYPE_IS_X87_LDOUBLE(dst_bt) ? src_real : (long double)(double)src_real;
      }
#undef CPLX_CVT_I
      vtop->type = *type;
      goto done;
    }

    /* binary16: no arithmetic reads a half, and the IR has no half conversion.
       Fold it to the value it denotes, or emit the runtime conversion, and let
       the paths above finish the cast from float. */
    if (sbt_bt == VT_HALF || dbt_bt == VT_HALF)
    {
      if (sbt_bt == dbt_bt)
        goto done; /* signed or unsigned: the same 16 bits */
      if (c)
      {
        if (sbt_bt == VT_HALF)
        {
          /* the stored image becomes the float value it stands for */
          vtop->c.f = tcc_half_bits_to_float((uint16_t)vtop->c.i);
          vtop->type.t = (vtop->type.t & ~(VT_BTYPE | VT_UNSIGNED | VT_LONG)) | VT_FLOAT;
          sbt = VT_FLOAT;
          goto again;
        }
        if (sbt_bt == VT_DOUBLE)
          vtop->c.i = tcc_double_to_half_bits(vtop->c.d); /* one rounding, not double -> float -> half */
        else if (sbt_bt == VT_LDOUBLE)
          vtop->c.i = tcc_double_to_half_bits((double)vtop->c.ld);
        else
          vtop->c.i = tcc_float_to_half_bits(half_const_as_float(vtop, sbt));
        goto done;
      }
      if (nocode_wanted & DATA_ONLY_WANTED)
        goto done;
      gen_cvt_half_runtime(type);
      goto done;
    }

    /* bfloat16: the same scheme as the half above -- fold a constant to the
       image it denotes (or the float value it stands for), emit the runtime
       conversion otherwise.  A half on the other side composes: the value
       goes through float, which both formats convert to. */
    if (sbt_bt == VT_BF16 || dbt_bt == VT_BF16)
    {
      if (sbt_bt == dbt_bt)
        goto done; /* signed or unsigned: the same 16 bits */
      if (c)
      {
        if (sbt_bt == VT_BF16)
        {
          /* the stored image becomes the float value it stands for */
          vtop->c.f = tcc_bf16_bits_to_float((uint16_t)vtop->c.i);
          vtop->type.t = (vtop->type.t & ~(VT_BTYPE | VT_UNSIGNED | VT_LONG)) | VT_FLOAT;
          sbt = VT_FLOAT;
          goto again;
        }
        vtop->c.i = bf16_const_bits(vtop, sbt);
        goto done;
      }
      if (nocode_wanted & DATA_ONLY_WANTED)
        goto done;
      gen_cvt_bf16_runtime(type);
      goto done;
    }

    if (c)
    {
      /* constant case: we can do it now */
      /* XXX: in ISOC, cannot do it if error in convert */
      if (sbt == VT_FLOAT)
        vtop->c.ld = vtop->c.f;
      else if (sbt == VT_DOUBLE)
        vtop->c.ld = vtop->c.d;

      if (df)
      {
        if (sbt_bt == VT_LLONG)
        {
          if ((sbt & VT_UNSIGNED) || !(vtop->c.i >> 63))
            vtop->c.ld = vtop->c.i;
          else
            vtop->c.ld = -(long double)-vtop->c.i;
        }
        else if (!sf)
        {
          if ((sbt & VT_UNSIGNED) || !(vtop->c.i >> 31))
            vtop->c.ld = (uint32_t)vtop->c.i;
          else
            vtop->c.ld = -(long double)-(uint32_t)vtop->c.i;
        }

        if (dbt == VT_FLOAT)
          vtop->c.f = (float)vtop->c.ld;
        else if (dbt == VT_DOUBLE)
          vtop->c.d = (double)vtop->c.ld;
      }
      else if (sf && dbt == VT_BOOL)
      {
        vtop->c.i = (vtop->c.ld != 0);
      }
      else
      {
        if (sf)
        {
          if (dbt & VT_UNSIGNED)
          {
            /* Saturate: match ARM VCVT unsigned semantics */
            if (vtop->c.ld < 0)
              vtop->c.i = 0;
            else if (dbt_bt == VT_LLONG)
              vtop->c.i = (vtop->c.ld > 18446744073709551615.0L) ? 0xFFFFFFFFFFFFFFFFULL : (uint64_t)vtop->c.ld;
            else
              vtop->c.i = (vtop->c.ld > 4294967295.0L) ? 0xFFFFFFFFU : (uint64_t)vtop->c.ld;
          }
          else
          {
            /* Saturate: match ARM VCVT signed semantics */
            if (dbt_bt == VT_LLONG)
            {
              if (vtop->c.ld > 9223372036854775807.0L)
                vtop->c.i = 0x7FFFFFFFFFFFFFFFLL;
              else if (vtop->c.ld < -9223372036854775808.0L)
                vtop->c.i = 0x8000000000000000ULL;
              else
                vtop->c.i = (int64_t)vtop->c.ld;
            }
            else
            {
              if (vtop->c.ld > 2147483647.0L)
                vtop->c.i = 0x7FFFFFFF;
              else if (vtop->c.ld < -2147483648.0L)
                vtop->c.i = (uint64_t)(int64_t)-2147483648LL;
              else
                vtop->c.i = (int64_t)vtop->c.ld;
            }
          }
        }
        else if (sbt_bt == VT_LLONG || (PTR_SIZE == 8 && sbt == VT_PTR))
          ;
        else if (sbt & VT_UNSIGNED)
          vtop->c.i = (uint32_t)vtop->c.i;
        else
          vtop->c.i = ((uint32_t)vtop->c.i | -(vtop->c.i & 0x80000000));

        if (dbt_bt == VT_LLONG || (PTR_SIZE == 8 && dbt == VT_PTR))
          ;
        else if (dbt == VT_BOOL)
          vtop->c.i = (vtop->c.i != 0);
        else
        {
          uint32_t m = dbt_bt == VT_BYTE ? 0xff : dbt_bt == VT_SHORT ? 0xffff : 0xffffffff;
          vtop->c.i &= m;
          if (!(dbt & VT_UNSIGNED))
            vtop->c.i |= -(vtop->c.i & ((m >> 1) + 1));
        }
      }
      goto done;
    }
    else if (dbt == VT_BOOL && (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == (VT_CONST | VT_SYM) && !vtop->sym->a.weak)
    {
      /* addresses are considered non-zero (see tcctest.c:sinit23); a weak symbol's may be null */
      vtop->r = VT_CONST;
      vtop->c.i = 1;
      goto done;
    }

    /* cannot generate code for global or static initializers */
    if (nocode_wanted & DATA_ONLY_WANTED)
      goto done;

    /* non constant case: generate code */
    if (dbt == VT_BOOL)
    {
      gen_test_zero(TOK_NE);
      goto done;
    }

    if (sf || df)
    {
      /* A comparison still in the flags (`(double)!f()`, `d = a < b`) is
       * only a value once SETIF materialises it: vtop->vr names the
       * compared operand, so converting it as it stands converted the
       * operand -- toybox awk's "num = ! get_set_logical()" stored the
       * un-negated result and every awk loop body was skipped. */
      tcc_ir_codegen_cmp_jmp_set(tcc_state->ir);
      if (sf && df)
      {
        /* convert from fp to fp - emit IR operation */
        SValue dest;
        int dst_is_double = (dbt == VT_DOUBLE || dbt == VT_LDOUBLE);
        dest.type.t = dbt;
        dest.type.ref = NULL;
        dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
        dest.r = 0;
        dest.c.i = 0;
        /* Mark the temp vreg as float/double for register allocation */
        tcc_ir_set_float_type(tcc_state->ir, dest.vr, 1, dst_is_double);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_CVT_FTOF, vtop, NULL, &dest);
        vtop->vr = dest.vr;
        vtop->r = 0;
      }
      else if (df)
      {
        /* convert int to fp - emit IR operation */
        SValue dest;
        int dst_is_double = (dbt == VT_DOUBLE || dbt == VT_LDOUBLE);
        dest.type.t = dbt;
        dest.type.ref = NULL;
        dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
        /* Mark the temp vreg as float/double for register allocation */
        tcc_ir_set_float_type(tcc_state->ir, dest.vr, 1, dst_is_double);
        dest.r = 0;
        dest.c.i = 0;
        tcc_ir_put(tcc_state->ir, TCCIR_OP_CVT_ITOF, vtop, NULL, &dest);
        vtop->vr = dest.vr;
        vtop->r = 0;
      }
      else
      {
        /* convert fp to int - emit IR operation */
        SValue dest;
        sbt = dbt;
        if (dbt_bt != VT_LLONG && dbt_bt != VT_INT)
          sbt = VT_INT;
        dest.type.t = sbt;
        dest.type.ref = NULL;
        dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
        dest.r = 0;
        dest.c.i = 0;
        tcc_ir_put(tcc_state->ir, TCCIR_OP_CVT_FTOI, vtop, NULL, &dest);
        vtop->vr = dest.vr;
        vtop->r = 0;
        goto again; /* may need char/short cast */
      }
      goto done;
    }

    ds = btype_size(dbt_bt);
    ss = btype_size(sbt_bt);
    if (ds == 0 || ss == 0)
      goto error;

    /* same size and no sign conversion needed */
    if (ds == ss && ds >= 4)
      goto done;
    if (dbt_bt == VT_PTR || sbt_bt == VT_PTR)
    {
      tcc_warning_once_always("cast between pointer and integer of different size");
      if (sbt_bt == VT_PTR)
      {
        /* put integer type to allow logical operations below */
        vtop->type.t = (PTR_SIZE == 8 ? VT_LLONG : VT_INT);
      }
    }

/* processor allows { int a = 0, b = *(char*)&a; }
   That means that if we cast to less width, we can just
   change the type and read it still later. */
#define ALLOW_SUBTYPE_ACCESS 1

    if (ALLOW_SUBTYPE_ACCESS && (vtop->r & VT_LVAL) && !tcc_state->ir)
    {
      /* value still in memory.
       * NOTE: This optimization is disabled in IR mode because the IR
       * backend may promote stack lvalues to registers during register
       * allocation.  When that happens the byte/halfword memory load
       * that would have done the extension is replaced by a plain
       * register-to-register move, silently dropping the extension.
       * Falling through to the SHL+SAR path below generates explicit
       * IR instructions for the extension which survive regalloc. */
      if (ds <= ss)
      {
        /* For IR mode: when casting from long long to smaller type,
         * we need to generate a proper load of just the low word,
         * not rely on implicit truncation */
        if (ss == 8 && ds <= 4 && vtop->vr < 0)
        {
          /* Generate LOAD IR for the low word only by changing type first */
          vtop->type.t = (vtop->type.t & ~VT_BTYPE) | dbt_bt;
        }
        goto done;
      }
      /* ss <= 4 here */
      if (ds <= 4 && !(dbt == (VT_SHORT | VT_UNSIGNED) && sbt == VT_BYTE))
      {
        gv(RC_INT);
        goto done; /* no 64bit envolved */
      }
    }
    /* no code (a bound in a prototype): the halves cannot be built or taken
     * apart, so the value only changes type */
    if (!tcc_state->ir && nocode_wanted && (ds == 8 || ss == 8))
      goto done;
    gv(RC_INT);

    trunc = 0;
#if PTR_SIZE == 4
    if (ds == 8)
    {
      /* generate high word */
      if (sbt & VT_UNSIGNED)
      {
        /* IR mode: leave the high word as a constant 0 so lbuild's
         * high_is_const fast path fires (emits a single ZEXT op).
         * Non-IR mode still needs the value materialized in a register. */
        vpushi(0);
        if (!tcc_state->ir)
          gv(RC_INT);
      }
      else
      {
        int old_pc = tcc_state->ir ? tcc_state->ir->prevent_coalescing : 0;
        if (tcc_state->ir && vtop->vr >= 0)
          for (const SValue *sv = vstack; sv < vtop; sv++)
            if (sv->vr == vtop->vr)
            {
              tcc_state->ir->prevent_coalescing = 1;
              break;
            }
        gv_dup();
        if (tcc_state->ir)
          tcc_state->ir->prevent_coalescing = old_pc;
        vpushi(31);
        gen_op(TOK_SAR);
      }
      lbuild(dbt);
    }
    else if (ss == 8)
    {
      /* from long long: take low order word
       * IMPORTANT (IR mode): do NOT retag the existing 64-bit vreg as 32-bit.
       * That would break subsequent uses that still need the full 64-bit value
       * (e.g. high-word extraction via SHR #32), causing 32-bit shifts and
       * lost high words. Instead, materialize a new 32-bit temp. */
      if (tcc_state->ir && TCCIR_DECODE_VREG_TYPE(vtop->vr) > 0)
      {
        SValue low32;
        memset(&low32, 0, sizeof(low32));
        low32.type.t = VT_INT | (vtop->type.t & VT_UNSIGNED);
        low32.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
        low32.r = 0;
        int old_prevent_coalescing = tcc_state->ir->prevent_coalescing;
        tcc_state->ir->prevent_coalescing = 1;
        tcc_ir_put(tcc_state->ir, TCCIR_OP_ASSIGN, vtop, NULL, &low32);
        tcc_state->ir->prevent_coalescing = old_prevent_coalescing;
        /* Prevent the NEXT ASSIGN from coalescing with this truncation.
         * Without this, a subsequent gv_dup() (e.g. from gen_cast widening
         * in __builtin_mul_overflow) would coalesce its ASSIGN with the
         * truncation ASSIGN, erasing low32's vreg definition while other
         * vstack entries still reference it. */
        tcc_state->ir->basic_block_start = 1;
        vtop->type.t = low32.type.t;
        vtop->vr = low32.vr;
        vtop->r = 0;
      }
      else
      {
        lexpand();
        vpop();
      }
    }
    ss = 4;

#elif defined TCC_TARGET_X86_64
    /* No IR (a VLA parameter's bound while the parameters are declared):
     * nothing is emitted, so the value only changes type. */
    if (!tcc_state->ir && (ds == 8 || ss == 8))
    {
      vtop->type.t = (vtop->type.t & ~(VT_BTYPE | VT_UNSIGNED | VT_LONG)) | (dbt & (VT_BTYPE | VT_UNSIGNED | VT_LONG));
      goto done;
    }
    /* 64-bit registers, IR always on: a 32->64 widening is one 64-bit vreg
     * (ZEXT; signed adds SHL/SAR 32, which the backend turns into movsxd), a
     * 64->32 narrowing a fresh 32-bit temp (as the PTR_SIZE 4 IR path above:
     * the 64-bit vreg must keep its high word for its other uses). */
    if (ds == 8)
    {
      SValue wide;
      svalue_init(&wide);
      wide.type.t = VT_LLONG | (dbt & VT_UNSIGNED);
      wide.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
      wide.r = 0;
      tcc_ir_set_llong_type(tcc_state->ir, wide.vr);
      /* The register holds the int-promoted image of a char/short; ZEXT
       * extends from its source's width, so it must read a 32-bit source,
       * or a signed narrow value's sign bits would be known zero
       * (pr59747: (long long)short >> 56 folded to 0). */
      if (ss < 4)
        vtop->type.t = (vtop->type.t & ~VT_BTYPE) | VT_INT;
      tcc_ir_put(tcc_state->ir, TCCIR_OP_ZEXT, vtop, NULL, &wide);
      vtop->type.t = wide.type.t;
      vtop->vr = wide.vr;
      vtop->r = 0;
      if (!(sbt & VT_UNSIGNED))
      {
        vtop->type.t = VT_LLONG;
        vpushi(32);
        gen_op(TOK_SHL);
        vpushi(32);
        gen_op(TOK_SAR);
      }
      goto done;
    }
    else if (ss == 8)
    {
      SValue low32;
      svalue_init(&low32);
      low32.type.t = VT_INT | (vtop->type.t & VT_UNSIGNED);
      low32.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
      low32.r = 0;
      int old_prevent_coalescing = tcc_state->ir->prevent_coalescing;
      tcc_state->ir->prevent_coalescing = 1;
      tcc_ir_put(tcc_state->ir, TCCIR_OP_ASSIGN, vtop, NULL, &low32);
      tcc_state->ir->prevent_coalescing = old_prevent_coalescing;
      tcc_state->ir->basic_block_start = 1;
      vtop->type.t = low32.type.t;
      vtop->vr = low32.vr;
      vtop->r = 0;
    }
    ss = 4;

#elif PTR_SIZE == 8
    if (ds == 8)
    {
      /* need to convert from 32bit to 64bit */
      if (sbt & VT_UNSIGNED)
      {
#if defined(TCC_TARGET_RISCV64)
        /* RISC-V keeps 32bit vals in registers sign-extended.
           So here we need a zero-extension.  */
        trunc = 32;
#else
        goto done;
#endif
      }
      else
      {
        gen_cvt_sxtw();
        goto done;
      }
      ss = ds, ds = 4, dbt = sbt;
    }
    else if (ss == 8)
    {
      /* RISC-V keeps 32bit vals in registers sign-extended.
         So here we need a sign-extension for signed types and
         zero-extension. for unsigned types. */
#if !defined(TCC_TARGET_RISCV64)
      trunc = 32; /* zero upper 32 bits for non RISC-V targets */
#endif
    }
    else
    {
      ss = 4;
    }
#endif

    if (ds >= ss)
      goto done;
#if defined TCC_TARGET_I386 || defined TCC_TARGET_ARM64
    if (ss == 4)
    {
      gen_cvt_csti(dbt);
      goto done;
    }
#endif
    bits = (ss - ds) * 8;
    /* for unsigned, gen_op will convert SAR to SHR */
    vtop->type.t = (ss == 8 ? VT_LLONG : VT_INT) | (dbt & VT_UNSIGNED);
    vpushi(bits);
    gen_op(TOK_SHL);
    vpushi(bits - trunc);
    gen_op(TOK_SAR);
    vpushi(trunc);
    gen_op(TOK_SHR);
  }
done:
  /* The strip below is where a volatile access stops being recognisable: the
   * qualifier is gone before the IR operand is built, and a deref through a
   * register has no Sym to consult afterwards.  Record it first, from the old
   * type and the new one alike. */
  if ((vtop->type.t | type->t) & VT_VOLATILE)
    vtop->volatile_access = 1;
  /* what the value held before the relabel below: the conversion into a
     bit-precise type is reduced by that, not by the new type alone */
  src_t = vtop->type.t;
  vtop->type = *type;
  vtop->type.t &= ~(VT_CONSTANT | VT_VOLATILE | VT_ARRAY);
  /* into a bit-precise type: the container's width is wider than the type's,
     so the value is reduced to it now (docs/bugs/bitint-up-to-64.md) */
  gen_bitint_convert(src_t);
}
