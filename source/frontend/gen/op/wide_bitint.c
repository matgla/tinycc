/*
 * C23 _BitInt values wider than 64 bits.
 *
 * A wide value is an aggregate of 32-bit limbs in memory.  The type descriptor
 * is shared by all occurrences of a given width; the frontend lowers arithmetic
 * and conversions to the helpers in lib/bitint.c.  Keeping the value in memory
 * also gives it the AAPCS aggregate argument and return convention.
 */
#include "gen_priv.h"

#define WIDE_MAX_LIMBS 4

Sym *bitint_wide_ref(int n)
{
  static Sym refs[TCC_BITINT_MAXWIDTH - 64];
  Sym *s;
  int i = n - 65;
  if (i < 0 || i >= TCC_BITINT_MAXWIDTH - 64)
    tcc_error("internal: invalid wide _BitInt width %d", n);
  s = &refs[i];
  if (!s->type.t)
  {
    memset(s, 0, sizeof *s);
    s->v = SYM_FIELD;
    s->type.t = VT_INT | VT_UNSIGNED; /* one limb; the object itself is wider */
    s->c = ((n + 63) >> 6) << 3;
    s->r = 8;
  }
  return s;
}

CType bitint_type_c(int n, int uns)
{
  CType t;
  t.t = bitint_type(n, uns);
  t.ref = n > 64 ? bitint_wide_ref(n) : NULL;
  return t;
}

static SValue wide_int_const(int v)
{
  SValue s;
  svalue_init(&s);
  s.type.t = VT_INT;
  s.r = VT_CONST;
  s.c.i = v;
  return s;
}

static SValue wide_null_ptr(void)
{
  SValue s;
  svalue_init(&s);
  s.type.t = VT_PTR;
  s.r = VT_CONST;
  s.c.i = 0;
  return s;
}

static SValue wide_alloc(CType type)
{
  SValue s;
  int align, vr;
  int size = type_size(&type, &align);
  svalue_init(&s);
  s.c.i = get_temp_local_var(size, align > 8 ? 8 : align, &vr);
  s.type = type;
  s.r = VT_LOCAL | VT_LVAL;
  s.vr = vr;
  return s;
}

static int wide_plain_constant(const SValue *sv)
{
  return (sv->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;
}

/* Make the value on top of the stack an addressable wide lvalue. */
static void wide_materialize_top(void)
{
  SValue src, dst;
  if (vtop->r & VT_LVAL)
    return;
  src = *vtop;
  dst = wide_alloc(src.type);
  if (wide_plain_constant(&src))
  {
    uint32_t limbs[WIDE_MAX_LIMBS];
    memcpy(limbs, &src.c, sizeof limbs);
    for (int i = 0; i < WIDE_MAX_LIMBS; i++)
    {
      SValue d = dst;
      CValue cv;
      d.type.t = VT_INT | VT_UNSIGNED;
      d.type.ref = NULL;
      d.vr = -1;
      d.c.i = dst.c.i + 4 * i;
      vpushv(&d);
      cv.i = limbs[i];
      vsetc(&d.type, VT_CONST, &cv);
      vstore();
      vpop();
    }
    *vtop = dst;
  }
  else
  {
    vpushv(&dst);
    vswap();
    vstore();
  }
}

void wide_bitint_materialize(void)
{
  if (IS_BITINT_WIDE(vtop->type.t) && wide_plain_constant(vtop))
    wide_materialize_top();
}

/* Push a constant of a wide type.  The full CValue is used: c.i alone holds
 * only the low 64 bits. */
void wide_push_int_constant(int t, int64_t v)
{
  CType ct;
  CValue cv;
  ct.t = t;
  ct.ref = bitint_wide_ref(BITINT_WIDTH(t));
  memset(&cv, 0, sizeof cv);
  if (v < 0)
    memset(&cv, 0xff, 16);
  memcpy(&cv, &v, 8);
  vsetc(&ct, VT_CONST, &cv);
}

/* Take the address of an already materialized wide lvalue. */
static void wide_addr(const SValue *sv, SValue *out)
{
  vpushv((SValue *)sv);
  gaddrof();
  *out = *vtop;
  out->type = char_pointer_type;
  vpop();
}

static void wide_byte_addr(const SValue *sv, SValue *out)
{
  wide_addr(sv, out);
  out->type = char_pointer_type;
}

static void wide_call_void(const char *name, SValue *args, int argc)
{
  const int call_id = tcc_state->ir->next_call_id++;
  SValue param;
  svalue_init(&param);
  param.vr = -1;
  param.r = VT_CONST;
  for (int i = 0; i < argc; i++)
  {
    param.c.i = TCCIR_ENCODE_PARAM(call_id, i);
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &args[i], &param, NULL);
  }
  vpush_helper_func(tok_alloc_const(name));
  SValue call_id_sv = tcc_ir_svalue_call_id_argc(call_id, argc);
  tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVOID, &vtop[0], &call_id_sv, NULL);
  --vtop; /* the helper function symbol */
}

static int wide_rel_op(int op)
{
  switch (op)
  {
  case TOK_EQ:
  case TOK_NE:
  case TOK_LT:
  case TOK_GT:
  case TOK_LE:
  case TOK_GE:
    return op;
  case TOK_ULT:
    return TOK_LT;
  case TOK_UGT:
    return TOK_GT;
  case TOK_ULE:
    return TOK_LE;
  case TOK_UGE:
    return TOK_GE;
  default:
    return op;
  }
}

/* Push the low 64 bits of a wide lvalue as an unsigned long long. */
static void wide_push_low64(const SValue *src)
{
  SValue p;
  wide_byte_addr(src, &p);
  for (int i = 0; i < 2; i++)
  {
    vpushv(&p);
    vpushi(4 * i);
    gen_op('+');
    vtop->type.t = VT_INT | VT_UNSIGNED;
    vtop->type.ref = NULL;
    vtop->r |= VT_LVAL;
    gv(RC_INT);
    gen_cast_s(VT_LLONG | VT_UNSIGNED);
  }
  vpushi(32);
  gen_op(TOK_SHL);
  gen_op('|');
}

void wide_bitint_cast(CType *type)
{
  int src_wide = IS_BITINT_WIDE(vtop->type.t);
  int dst_wide = IS_BITINT_WIDE(type->t);
  if ((type->t & VT_BTYPE) == VT_VOID)
  {
    vpop();
    return;
  }
  if (!src_wide && !dst_wide)
    return;
  if (src_wide && dst_wide && BITINT_WIDTH(vtop->type.t) == BITINT_WIDTH(type->t) &&
      ((vtop->type.t ^ type->t) & VT_UNSIGNED) == 0)
  {
    vtop->type = *type;
    return;
  }
  if (dst_wide && !src_wide)
  {
    int src_uns = !!(vtop->type.t & VT_UNSIGNED);
    SValue src, dst, args[4];
    if (is_float(vtop->type.t))
    {
      gen_cast_s(VT_DOUBLE);
      src = *vtop;
      dst = wide_alloc(*type);
      wide_addr(&dst, &args[0]);
      args[1] = src;
      args[2] = wide_int_const(BITINT_WIDTH(type->t));
      args[3] = wide_int_const(!!(type->t & VT_UNSIGNED));
      wide_call_void("__tcc_bitint_from_double", args, 4);
      *vtop = dst;
      return;
    }
    gen_cast_s(VT_LLONG | (src_uns ? VT_UNSIGNED : 0));
    src = *vtop;
    dst = wide_alloc(*type);
    wide_addr(&dst, &args[0]);
    args[1] = src;
    args[2] = wide_int_const(BITINT_WIDTH(type->t));
    args[3] = wide_int_const(src_uns);
    wide_call_void("__tcc_bitint_from_i64", args, 4);
    *vtop = dst;
    return;
  }
  if (src_wide && dst_wide)
  {
    SValue src, dst, args[6];
    wide_materialize_top();
    src = *vtop;
    dst = wide_alloc(*type);
    wide_addr(&dst, &args[0]);
    wide_addr(&src, &args[1]);
    args[2] = wide_int_const(BITINT_WIDTH(src.type.t));
    args[3] = wide_int_const(BITINT_WIDTH(type->t));
    args[4] = wide_int_const(!!(src.type.t & VT_UNSIGNED));
    args[5] = wide_int_const(!!(type->t & VT_UNSIGNED));
    wide_call_void("__tcc_bitint_convert", args, 6);
    *vtop = dst;
    return;
  }
  if (src_wide)
  {
    SValue src;
    wide_materialize_top();
    src = *vtop;
    if (is_float(type->t))
    {
      SValue args[3], saved;
      CType rt = *type;
      const char *name = (type->t & VT_BTYPE) == VT_FLOAT ? "__tcc_bitint_to_float" : "__tcc_bitint_to_double";
      wide_addr(&src, &args[0]);
      args[1] = wide_int_const(BITINT_WIDTH(src.type.t));
      args[2] = wide_int_const(!!(src.type.t & VT_UNSIGNED));
      rt.ref = NULL;
      gen_ir_call_args(args, 3, tok_alloc_const(name), &rt);
      saved = *vtop;
      vpop(); /* floating result */
      vpop(); /* wide source */
      vpushv(&saved);
      return;
    }
    wide_push_low64(&src);
    gen_cast_s(type->t);
    vswap();
    vpop(); /* the wide source below the converted scalar */
  }
}

int wide_bitint_binary(int op)
{
  int t1 = vtop[-1].type.t, t2 = vtop[0].type.t;
  int op_class = op;
  CType comb;
  SValue lhs, rhs, result, args[7];
  int argc = 0, is_cmp, is_shift, is_div, is_mod;
  if (!IS_BITINT_WIDE(t1) && !IS_BITINT_WIDE(t2))
    return 0;
  if (op == TOK_SHR || op == TOK_SAR || op == TOK_SHL)
  {
    op_class = SHIFT_OP;
    if (!IS_BITINT_WIDE(t1))
      return 0; /* the generic path converts a wide shift count to int */
  }
  else if (TOK_ISCOND(op))
    op_class = CMP_OP;
  if (!combine_types(&comb, vtop - 1, vtop, op_class) || !IS_BITINT_WIDE(comb.t))
    return 0;
  is_cmp = op_class == CMP_OP;
  is_shift = op_class == SHIFT_OP;
  is_div = op == '/' || op == TOK_UDIV;
  is_mod = op == '%' || op == TOK_UMOD;

  /* Usual arithmetic conversions, before taking operand addresses. */
  if (is_shift)
  {
    CType count_type;
    count_type.t = VT_INT;
    count_type.ref = NULL;
    gen_cast(&count_type);
    vswap();
    gen_cast(&comb);
    vswap();
    gv(RC_INT); /* the shift count */
    vswap();
    wide_materialize_top();
    vswap();
  }
  else
  {
    gen_cast(&comb);
    vswap();
    gen_cast(&comb);
    vswap();
    wide_materialize_top();
    vswap();
    wide_materialize_top();
    vswap();
  }
  lhs = vtop[-1];
  rhs = vtop[0];

  if (!is_cmp)
    result = wide_alloc(comb);

  if (is_cmp)
  {
    wide_addr(&lhs, &args[argc++]);
    wide_addr(&rhs, &args[argc++]);
    args[argc++] = wide_int_const(BITINT_WIDTH(comb.t));
    args[argc++] = wide_int_const(!!(comb.t & VT_UNSIGNED));
  }
  else if (is_div || is_mod)
  {
    /* divmod's argument order is q, rem, a, b, bits, unsigned. */
    if (is_div)
    {
      wide_addr(&result, &args[argc++]);
      args[argc++] = wide_null_ptr();
    }
    else
    {
      args[argc++] = wide_null_ptr();
      wide_addr(&result, &args[argc++]);
    }
    wide_addr(&lhs, &args[argc++]);
    wide_addr(&rhs, &args[argc++]);
    args[argc++] = wide_int_const(BITINT_WIDTH(comb.t));
    args[argc++] = wide_int_const(!!(comb.t & VT_UNSIGNED));
  }
  else if (is_shift)
  {
    wide_addr(&result, &args[argc++]);
    wide_addr(&lhs, &args[argc++]);
    args[argc++] = rhs;
    args[argc++] = wide_int_const(BITINT_WIDTH(comb.t));
    args[argc++] = wide_int_const(!!(comb.t & VT_UNSIGNED));
    args[argc++] = wide_int_const(op == TOK_SHL);
  }
  else
  {
    int code = op == '+' ? 0 : op == '-' ? 1 : op == '*' ? 2 : op == '&' ? 3 : op == '|' ? 4 : 5;
    wide_addr(&result, &args[argc++]);
    wide_addr(&lhs, &args[argc++]);
    wide_addr(&rhs, &args[argc++]);
    args[argc++] = wide_int_const(code);
    args[argc++] = wide_int_const(BITINT_WIDTH(comb.t));
    args[argc++] = wide_int_const(!!(comb.t & VT_UNSIGNED));
  }

  if (is_cmp)
  {
    CType rt;
    SValue saved;
    rt.t = VT_INT;
    rt.ref = NULL;
    gen_ir_call_args(args, argc, tok_alloc_const("__tcc_bitint_compare"), &rt);
    saved = *vtop;
    vpop();
    vpop();
    vpop();
    vpushv(&saved);
    vpushi(0);
    gen_op(wide_rel_op(op));
  }
  else
  {
    if (is_div || is_mod)
      wide_call_void("__tcc_bitint_divmod", args, argc);
    else if (is_shift)
      wide_call_void("__tcc_bitint_shift", args, argc);
    else
      wide_call_void("__tcc_bitint_binary", args, argc);
    vpop();
    vpop();
    vpushv(&result);
  }
  return 1;
}
