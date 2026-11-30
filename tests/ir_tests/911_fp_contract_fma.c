/* Float multiply-add contraction (opt/ra/fma_fusion.c): VFMA / VFMS / VFNMS.F32.
 *
 * a = 1 + 2^-13, so a*a = 1 + 2^-12 + 2^-26 exactly, which rounds to
 * 1 + 2^-12 in single precision.  An expression that subtracts the rounded
 * value from the exact product shows whether the product was rounded:
 *   fused   -> +-2^-26 (0x32800000 / 0xb2800000)
 *   unfused -> 0
 *
 * EXPECT_FUSED (-D) says which the compile should give where the source allows
 * contraction (one expression, #pragma STDC FP_CONTRACT not OFF): 1 at -O1 and
 * up with an FPU, 0 at -O0, under -ffp-contract=off and -mfloat-abi=soft.
 * EXPECT_FAST: -ffp-contract=fast also fuses across statements.  Where the
 * source does not allow it the result is never fused (except under fast).
 * Prints only "done"; a wrong result prints its bits and returns 1. */
#include <stdio.h>

#ifndef EXPECT_FUSED
#define EXPECT_FUSED 0
#endif
#ifndef EXPECT_FAST
#define EXPECT_FAST 0
#endif

#define TINY 0x32800000u  /* 2^-26 */
#define NTINY 0xb2800000u /* -2^-26 */

volatile float va = 1.0f + 0x1p-13f;
volatile float vc = 1.0f + 0x1p-12f; /* round(a*a) */

static unsigned bits(float f)
{
  union
  {
    float f;
    unsigned u;
  } x;
  x.f = f;
  return x.u;
}

static int fails;

/* The result goes in as its bits: no float argument beside the integer ones
 * (docs/bugs/hardfloat_o0_call_arg_float_staged_in_int_arg_reg.md). */
static void check(const char *what, unsigned got, unsigned fused, unsigned unfused, int want_fused)
{
  unsigned want = want_fused ? fused : unfused;
  if (got != want)
  {
    printf("%s: got 0x%08x want 0x%08x\n", what, got, want);
    fails++;
  }
}

/* c + a*b -> VFMA */
__attribute__((noinline)) float fma_add(float a, float b, float c) { return c + a * b; }
/* a*b + c, product first */
__attribute__((noinline)) float fma_add_rev(float a, float b, float c) { return a * b + c; }
/* c - a*b -> VFMS */
__attribute__((noinline)) float fma_sub(float a, float b, float c) { return c - a * b; }
/* a*b - c -> VFNMS */
__attribute__((noinline)) float fma_nsub(float a, float b, float c) { return a * b - c; }
/* compound assignment */
__attribute__((noinline)) float fma_compound(float a, float b, float c)
{
  c += a * b;
  return c;
}
/* two products: one fuses, the other is the accumulator (complex multiply's real part) */
__attribute__((noinline)) float two_products(float a, float b, float c, float d) { return a * b - c * d; }

/* a dot product in a loop: s = s + x[i]*y[i] */
__attribute__((noinline)) float dot(const float *x, const float *y, int n)
{
  float s = 0;
  for (int i = 0; i < n; i++)
    s = s + x[i] * y[i];
  return s;
}

/* the product named by a variable: two expressions, never contracted under on */
__attribute__((noinline)) float named_product(float a, float b, float c)
{
  float p = a * b;
  return p - c;
}

/* the pragma turns contraction off from here ... */
#pragma STDC FP_CONTRACT OFF
__attribute__((noinline)) float pragma_off(float a, float b, float c) { return a * b - c; }
/* ... and back on (DEFAULT: what -ffp-contract says) */
#pragma STDC FP_CONTRACT DEFAULT
__attribute__((noinline)) float pragma_default(float a, float b, float c) { return a * b - c; }

/* the add's other operand is a constant; the multiplicand too */
__attribute__((noinline)) float const_acc(float a) { return a * a - (1.0f + 0x1p-12f); }
__attribute__((noinline)) float const_mul(float a, float c) { return a * (1.0f + 0x1p-13f) - c; }

/* many live values around the fused op: operands and the result in spills */
__attribute__((noinline)) float pressure(const float *v)
{
  float t0 = v[0], t1 = v[1], t2 = v[2], t3 = v[3], t4 = v[4], t5 = v[5], t6 = v[6], t7 = v[7];
  float t8 = v[8], t9 = v[9], t10 = v[10], t11 = v[11], t12 = v[12], t13 = v[13], t14 = v[14], t15 = v[15];
  float r = t0 * t1 - t2;
  return r + (t3 + t4 + t5 + t6 + t7 + t8 + t9 + t10 + t11 + t12 + t13 + t14 + t15) * 0.0f + t15 * 0.0f;
}

/* more live floats than VFP registers: the fused op's multiplicands and its
 * result are spilled, so no S register is free and the emitter saves s13
 * around it (tcc_gen_machine_fma_mop).  Integer inputs: every result is exact,
 * fused or not, so it must equal the same body compiled unfused. */
#define PRESSURE3_BODY                                                                                         \
  float a0 = v[0], a1 = v[1], a2 = v[2], a3 = v[3], a4 = v[4], a5 = v[5], a6 = v[6], a7 = v[7], a8 = v[8];      \
  float a9 = v[9], a10 = v[10], a11 = v[11], a12 = v[12], a13 = v[13], a14 = v[14], a15 = v[15], a16 = v[16];   \
  float a17 = v[17], a18 = v[18], a19 = v[19];                                                                 \
  float r = a17 * a18 - a19;                                                                                   \
  o[1] = a0 * a1 + a2 * a3 + a4 * a5 + a6 * a7 + a8 * a9 + a10 * a11 + a12 * a13 + a14 * a15 + a16 * a17 +     \
         a18 * a19;                                                                                            \
  o[2] = a0 + a1 + a2 + a3 + a4 + a5 + a6 + a7 + a8 + a9 + a10 + a11 + a12 + a13 + a14 + a15 + a16 + a17 +     \
         a18 + a19;                                                                                            \
  o[3] = a19 * a18 * a17 * a16 * a15 * a14 * a13 * a12 * a11 * a10 * a9 * a8 * a7 * a6 * a5 * a4 * a3 * a2 *   \
         a1 * a0;                                                                                              \
  o[0] = r;

__attribute__((noinline)) void pressure3(const float *v, float *o) { PRESSURE3_BODY }
#pragma STDC FP_CONTRACT OFF
__attribute__((noinline)) void pressure3_ref(const float *v, float *o) { PRESSURE3_BODY }
#pragma STDC FP_CONTRACT DEFAULT

/* double: never fused (no double FMA here) */
__attribute__((noinline)) double dbl(double a, double b, double c) { return a * b - c; }

int main(void)
{
  float a = va, c = vc;
  check("fma_add", bits(fma_add(a, a, -c)), TINY, 0, EXPECT_FUSED);
  check("fma_add_rev", bits(fma_add_rev(a, a, -c)), TINY, 0, EXPECT_FUSED);
  check("fma_sub", bits(fma_sub(a, a, c)), NTINY, 0, EXPECT_FUSED);
  check("fma_nsub", bits(fma_nsub(a, a, c)), TINY, 0, EXPECT_FUSED);
  check("fma_compound", bits(fma_compound(a, a, -c)), TINY, 0, EXPECT_FUSED);
  check("two_products", bits(two_products(a, a, a, a)), NTINY, 0, EXPECT_FUSED);

  float x[2] = {a, a}, y[2] = {a, -a};
  check("dot", bits(dot(x, y, 2)), NTINY, 0, EXPECT_FUSED);

  check("named_product", bits(named_product(a, a, c)), TINY, 0, EXPECT_FAST);
  check("pragma_off", bits(pragma_off(a, a, c)), TINY, 0, EXPECT_FAST);
  check("pragma_default", bits(pragma_default(a, a, c)), TINY, 0, EXPECT_FUSED);
  check("const_acc", bits(const_acc(a)), TINY, 0, EXPECT_FUSED);
  check("const_mul", bits(const_mul(a, c)), TINY, 0, EXPECT_FUSED);

  float v[16];
  for (int i = 0; i < 16; i++)
    v[i] = 1.0f;
  v[0] = a;
  v[1] = a;
  v[2] = c;
  check("pressure", bits(pressure(v)), TINY, 0, EXPECT_FUSED);

  float pv[20], po[4], pr[4];
  for (int i = 0; i < 20; i++)
    pv[i] = (float)(i + 1);
  pressure3(pv, po);
  pressure3_ref(pv, pr);
  for (int i = 0; i < 4; i++)
    if (bits(po[i]) != bits(pr[i]))
    {
      printf("pressure3[%d]: got 0x%08x want 0x%08x\n", i, bits(po[i]), bits(pr[i]));
      fails++;
    }

  double da = 1.0 + 0x1p-27, dc = 1.0 + 0x1p-26;
  if (dbl(da, da, dc) != 0.0)
  {
    printf("dbl fused\n");
    fails++;
  }

  printf("done\n");
  return fails != 0;
}
