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

/* float.c -- Floating-point operator lowering and negation.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

#if defined TCC_TARGET_I386
#define gen_negf gen_opf
#elif defined TCC_TARGET_ARM || defined TCC_TARGET_X86_64
void gen_negf(int op)
{
  /* IEEE 754: negate(x) must flip the sign bit, not compute 0-x.
   * 0-x produces +0 for -0 input and vice-versa, and also differs
   * for NaN payloads.  Use IR FNEG which XORs the sign bit. */
  tcc_ir_gen_f(tcc_state->ir, 'n');
}
#else
/* XXX: implement in gen_opf() for other backends too */
void gen_negf(int op)
{
  /* In IEEE negate(x) isn't subtract(0,x).  Without NaNs it's
     subtract(-0, x), but with them it's really a sign flip
     operation.  We implement this with bit manipulation and have
     to do some type reinterpretation for this, which TCC can do
     only via memory.  */

  int align, size, bt;

  size = type_size(&vtop->type, &align);
  bt = vtop->type.t & VT_BTYPE;
  gv(RC_TYPE(bt));
  vdup();
  incr_bf_adr(size - 1);
  vdup();
  vpushi(0x80); /* flip sign */
  gen_op('^');
  vstore();
  vpop();
}
#endif

/* A comparison against a constant NaN or infinity folds to `result`; the other
   operand is still read when that read is a volatile access. */
static void opif_fold_cmp(int result, SValue *other)
{
  if ((other->type.t & VT_VOLATILE) || other->volatile_access)
  {
    if (other != vtop)
      vswap();
    gv(RC_TYPE(vtop->type.t & VT_BTYPE));
    vpop();
    vpop();
  }
  else
    vtop -= 2;
  vpushi(result);
}

static double cplx_abs1(double x) { return x < 0 ? -x : x; }
static double cplx_sign1(double x, double s)
{
  union { double d; uint64_t u; } v = {x}, w = {s};
  v.u = (v.u & ~(1ULL << 63)) | (w.u & (1ULL << 63));
  return v.d;
}

/* (a+bi)/(c+di) of constants, as __divdc3 computes it: Smith's algorithm with
 * libgcc's scaling, then C Annex G's recovery of infinities and zeros. */
static __attribute__((noinline)) void cplx_const_divide(double a, double b, double c, double d, long double *re,
                                                        long double *im)
{
  /* DBL_MAX / 2, DBL_MIN, DBL_EPSILON, in hex: the device libc's strtod reads
     the decimal DBL_MAX 3 ulp low, and a self-built tcc would differ */
  const double big = 0x1.fffffffffffffp+1022, min = 0x1p-1022, min2 = 0x1p-52;
  const double up = 1 / min2, max2 = big * min2;
  double denom, ratio, x, y;
  /* c is the larger part of the divisor below; swapping the parts of both
   * sides negates the imaginary part of the quotient */
  const int swapped = cplx_abs1(c) < cplx_abs1(d);
  double p = a, q = b, r = c, s = d;
  if (swapped)
    p = b, q = a, r = d, s = c;
  if (cplx_abs1(r) >= big)
    p /= 2, q /= 2, r /= 2, s /= 2;
  if (cplx_abs1(r) < min2 || (cplx_abs1(p) < min && cplx_abs1(q) < max2 && cplx_abs1(r) < max2) ||
      (cplx_abs1(q) < min && cplx_abs1(p) < max2 && cplx_abs1(r) < max2))
    p *= up, q *= up, r *= up, s *= up;
  ratio = s / r;
  denom = s * ratio + r;
  if (cplx_abs1(ratio) > min)
  {
    x = (q * ratio + p) / denom;
    y = (q - p * ratio) / denom;
  }
  else
  {
    x = (p + s * (q / r)) / denom;
    y = (q - s * (p / r)) / denom;
  }
  if (swapped)
    y = -y;
  if (x != x && y != y)
  {
    const double inf = 1.0 / 0.0;
    if (c == 0.0 && d == 0.0 && (a == a || b == b))
    {
      x = cplx_sign1(inf, c) * a;
      y = cplx_sign1(inf, c) * b;
    }
    else if ((cplx_abs1(a) == inf || cplx_abs1(b) == inf) && ieee_finite(c) && ieee_finite(d))
    {
      a = cplx_sign1(cplx_abs1(a) == inf, a);
      b = cplx_sign1(cplx_abs1(b) == inf, b);
      x = inf * (a * c + b * d);
      y = inf * (b * c - a * d);
    }
    else if ((cplx_abs1(c) == inf || cplx_abs1(d) == inf) && ieee_finite(a) && ieee_finite(b))
    {
      c = cplx_sign1(cplx_abs1(c) == inf, c);
      d = cplx_sign1(cplx_abs1(d) == inf, d);
      x = 0.0 * (a * c + b * d);
      y = 0.0 * (b * c - a * d);
    }
  }
  *re = x;
  *im = y;
}

/* generate a floating point operation with constant propagation */
void gen_opif(int op)
{
  int c1, c2, i, bt;
  SValue *v1, *v2;
#if defined _MSC_VER && defined __x86_64__
  /* avoid bad optimization with f1 -= f2 for f1:-0.0, f2:0.0 */
  volatile
#endif
      long double f1,
      f2;

  v1 = vtop - 1;
  v2 = vtop;
  if (op == TOK_NEG)
    v1 = v2;
  bt = v1->type.t & VT_BTYPE;

  /* currently, we cannot do computations with forward symbols */
  c1 = (v1->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;
  c2 = (v2->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;

  /* Complex float/double constant folding: operate component-wise */
  if (c1 && c2 && ((v1->type.t | v2->type.t) & VT_COMPLEX))
  {
    long double r1 = 0, i1 = 0, r2 = 0, i2 = 0, rr, ri;

    /* Extract components (a real operand of a complex fold is its own real
     * part: cplx_const_get reads it as such only if it is complex) */
    if (v1->type.t & VT_COMPLEX)
      cplx_const_get(&v1->c, bt, &r1, &i1);
    else
      r1 = (bt == VT_FLOAT) ? v1->c.f : TYPE_IS_X87_LDOUBLE(bt) ? v1->c.ld : v1->c.d;
    int bt2v = v2->type.t & VT_BTYPE;
    if (v2->type.t & VT_COMPLEX)
      cplx_const_get(&v2->c, bt2v, &r2, &i2);
    else
      r2 = (bt2v == VT_FLOAT) ? v2->c.f : TYPE_IS_X87_LDOUBLE(bt2v) ? v2->c.ld : v2->c.d;

    switch (op)
    {
    case '+':
      if (bt == VT_DOUBLE)      { rr = (double)r1 + (double)r2; ri = (double)i1 + (double)i2; }
      else if (bt == VT_FLOAT)  { rr = (float)r1 + (float)r2;   ri = (float)i1 + (float)i2; }
      else                      { rr = r1 + r2; ri = i1 + i2; }
      break;
    case '-':
      if (bt == VT_DOUBLE)      { rr = (double)r1 - (double)r2; ri = (double)i1 - (double)i2; }
      else if (bt == VT_FLOAT)  { rr = (float)r1 - (float)r2;   ri = (float)i1 - (float)i2; }
      else                      { rr = r1 - r2; ri = i1 - i2; }
      break;
    case '*':
      if (bt == VT_DOUBLE)
      {
        double dr1 = (double)r1, di1 = (double)i1, dr2 = (double)r2, di2 = (double)i2;
        rr = (double)(dr1 * dr2) - (double)(di1 * di2);
        ri = (double)(dr1 * di2) + (double)(di1 * dr2);
      }
      else if (bt == VT_FLOAT)
      {
        float fr1 = (float)r1, fi1 = (float)i1, fr2 = (float)r2, fi2 = (float)i2;
        rr = (float)(fr1 * fr2) - (float)(fi1 * fi2);
        ri = (float)(fr1 * fi2) + (float)(fi1 * fr2);
      }
      else
      {
        rr = r1 * r2 - i1 * i2;
        ri = r1 * i2 + i1 * r2;
      }
      break;
    case '/':
    {
      long double denom;
      if (CONST_WANTED && !TYPE_IS_X87_LDOUBLE(bt))
      {
        cplx_const_divide((double)r1, (double)i1, (double)r2, (double)i2, &rr, &ri);
        if (bt == VT_FLOAT)
          rr = (float)rr, ri = (float)ri;
        break;
      }
      if (bt == VT_DOUBLE)
      {
        double dr1 = (double)r1, di1 = (double)i1, dr2 = (double)r2, di2 = (double)i2;
        double ddenom = dr2 * dr2 + di2 * di2;
        rr = (double)(dr1 * dr2 + di1 * di2) / ddenom;
        ri = (double)(di1 * dr2 - dr1 * di2) / ddenom;
        denom = ddenom;
      }
      else if (bt == VT_FLOAT)
      {
        float fr1 = (float)r1, fi1 = (float)i1, fr2 = (float)r2, fi2 = (float)i2;
        float fdenom = fr2 * fr2 + fi2 * fi2;
        rr = (float)(fr1 * fr2 + fi1 * fi2) / fdenom;
        ri = (float)(fi1 * fr2 - fr1 * fi2) / fdenom;
        denom = fdenom;
      }
      else
      {
        denom = r2 * r2 + i2 * i2;
        rr = (r1 * r2 + i1 * i2) / denom;
        ri = (i1 * r2 - r1 * i2) / denom;
      }
      if (denom == 0.0L || !ieee_finite(denom) || !ieee_finite(r1) || !ieee_finite(i1) ||
          !ieee_finite(r2) || !ieee_finite(i2) || !ieee_finite(rr) || !ieee_finite(ri))
      {
        if (!CONST_WANTED)
          goto general_case;
        /* Static initializer Annex G recovery: 0 divisor -> scaled inf, finite / inf -> signed 0 */
        if (r2 == 0.0L && i2 == 0.0L && r1 == r1 && i1 == i1 && (r1 != 0.0L || i1 != 0.0L))
        {
          long double inf = 1.0L / r2;
          rr = inf * r1;
          ri = inf * i1;
        }
        else if (ieee_finite(r1) && ieee_finite(i1) && (!ieee_finite(r2) || !ieee_finite(i2)))
        {
          long double x2 = !ieee_finite(r2) ? (r2 > 0.0L ? 1.0L : -1.0L) : 0.0L;
          long double y2 = !ieee_finite(i2) ? (i2 > 0.0L ? 1.0L : -1.0L) : 0.0L;
          rr = 0.0L * (r1 * x2 + i1 * y2);
          ri = 0.0L * (i1 * x2 - r1 * y2);
        }
      }
      break;
    }
    case TOK_EQ:
      i = (r1 == r2) && (i1 == i2);
      vtop -= 2;
      vpushi(i);
      return;
    case TOK_NE:
      i = (r1 != r2) || (i1 != i2);
      vtop -= 2;
      vpushi(i);
      return;
    default:
      goto general_case;
    }

    vtop--;
    /* Pack result */
    cplx_const_set(&v1->c, bt, rr, ri);
    return;
  }

  /* IEEE 754: any ordered comparison with NaN yields false,
     unordered (!=) yields true.  If exactly one operand is a
     compile-time NaN constant, fold the comparison. */
  if ((c1 || c2) && !(c1 && c2))
  {
    int is_cmp = (op == TOK_EQ || op == TOK_NE || op == TOK_LT || op == TOK_LE || op == TOK_GT || op == TOK_GE);
    if (is_cmp)
    {
      SValue *cv = c1 ? v1 : v2;
      long double fv;
      if (bt == VT_FLOAT)
        fv = cv->c.f;
      else if (bt == VT_DOUBLE)
        fv = cv->c.d;
      else
        fv = cv->c.ld;
      /* NaN is the only value where fv != fv */
      if (fv != fv)
      {
        opif_fold_cmp(op == TOK_NE, c1 ? v2 : v1);
        return;
      }
      /* Strict comparison beyond infinity is always false:
         x > +inf, +inf < x, x < -inf, -inf > x */
      if (!ieee_finite(fv))
      {
        int fold = 0;
        if (fv > 0)
        { /* +inf */
          if ((c2 && op == TOK_GT) || (c1 && op == TOK_LT))
            fold = 1;
        }
        else
        { /* -inf */
          if ((c2 && op == TOK_LT) || (c1 && op == TOK_GT))
            fold = 1;
        }
        if (fold)
        {
          opif_fold_cmp(0, c1 ? v2 : v1);
          return;
        }
      }
    }
  }

  if (c1 && c2)
  {
    if (bt == VT_FLOAT)
    {
      f1 = v1->c.f;
      f2 = v2->c.f;
    }
    else if (bt == VT_DOUBLE)
    {
      f1 = v1->c.d;
      f2 = v2->c.d;
    }
    else
    {
      f1 = v1->c.ld;
      f2 = v2->c.ld;
    }
    /* NOTE: we only do constant propagation if finite number (not
       NaN or infinity) (ANSI spec).  Comparison operators are safe
       to fold with NaN/Inf since they don't raise FP exceptions. */
    if (!(ieee_finite(f1) || !ieee_finite(f2)) && !CONST_WANTED)
    {
      int is_cmp = (op == TOK_EQ || op == TOK_NE || op == TOK_LT || op == TOK_LE || op == TOK_GT || op == TOK_GE);
      if (!is_cmp)
        goto general_case;
    }
    /* Fold VT_DOUBLE operands in double precision (and VT_FLOAT in float),
       not through the shared 80-bit long double f1/f2.  Rounding the
       long-double result down to double at the store below would round a
       SECOND time (double-rounding), so `d / d` folded here could differ by
       1 ULP from both gcc and tcc's own (correct) runtime softfloat routine.
       Computing in the operand's native precision and widening back is exact,
       so the later `v1->c.d = f1` is an identity round-trip.  (fuzz float
       206597/268558) */
    switch (op)
    {
    case '+':
      if (bt == VT_DOUBLE)      { double d = (double)f1 + (double)f2; f1 = d; }
      else if (bt == VT_FLOAT)  { float s = (float)f1 + (float)f2; f1 = s; }
      else f1 += f2;
      break;
    case '-':
      if (bt == VT_DOUBLE)      { double d = (double)f1 - (double)f2; f1 = d; }
      else if (bt == VT_FLOAT)  { float s = (float)f1 - (float)f2; f1 = s; }
      else f1 -= f2;
      break;
    case '*':
      if (bt == VT_DOUBLE)      { double d = (double)f1 * (double)f2; f1 = d; }
      else if (bt == VT_FLOAT)  { float s = (float)f1 * (float)f2; f1 = s; }
      else f1 *= f2;
      break;
    case '/':
      if (f2 == 0.0)
      {
        union
        {
          float f;
          unsigned u;
        } x1, x2, y;
        /* If not in initializer we need to potentially generate
           FP exceptions at runtime, otherwise we want to fold.  */
        if (!CONST_WANTED)
          goto general_case;
        /* the run-time result of 0.0/0.0 on x87, also of other compilers
           when used to compile the f1 /= f2 below, would be -nan */
        x1.f = f1, x2.f = f2;
        if (f1 == 0.0 || f1 != f1) /* 0 / 0 and NaN / 0 */
          y.u = 0x7fc00000; /* nan */
        else
          y.u = 0x7f800000;                /* infinity */
        y.u |= (x1.u ^ x2.u) & 0x80000000; /* set sign */
        f1 = y.f;
        break;
      }
      if (bt == VT_DOUBLE)      { double d = (double)f1 / (double)f2; f1 = d; }
      else if (bt == VT_FLOAT)  { float s = (float)f1 / (float)f2; f1 = s; }
      else f1 /= f2;
      break;
    case TOK_NEG:
      f1 = -f1;
      goto unary_result;
    case TOK_EQ:
      i = f1 == f2;
    make_int:
      vtop -= 2;
      print_vstack("gen_opif(0)");
      vpushi(i);
      return;
    case TOK_NE:
      i = f1 != f2;
      goto make_int;
    case TOK_LT:
      i = f1 < f2;
      goto make_int;
    case TOK_GE:
      i = f1 >= f2;
      goto make_int;
    case TOK_LE:
      i = f1 <= f2;
      goto make_int;
    case TOK_GT:
      i = f1 > f2;
      goto make_int;
    default:
      goto general_case;
    }
    vtop--;
    print_vstack("gen_opif(1)");
  unary_result:
    /* XXX: overflow test ? */
    if (bt == VT_FLOAT)
    {
      v1->c.f = f1;
    }
    else if (bt == VT_DOUBLE)
    {
      v1->c.d = f1;
    }
    else
    {
      v1->c.ld = f1;
    }
  }
  else
  {
  general_case:
    if (op == TOK_NEG)
    {
      gen_negf(op);
    }
    else
    {
      /* Canonicalize commutative float/double ops to keep the constant as the
       * second helper argument (r2:r3), mirroring gen_opic's integer
       * "put c2 as constant" rule.  The non-constant operand is far more
       * likely to already be live in the return pair r0:r1 (it is typically a
       * previous __aeabi_d* result), so making it the first argument lets it
       * stay in r0:r1 instead of being shuffled into r2:r3 while the constant
       * is loaded into r0:r1.  Saves a 64-bit register move per op in chained
       * soft-float expressions (e.g. pr58574 Horner polynomials). */
      if (c1 && !c2 && (op == '+' || op == '*'))
        vswap();
      // gen_opf(op);
      tcc_ir_gen_f(tcc_state->ir, op);
    }
  }
}
