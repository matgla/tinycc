#include <stdio.h>
#include <stdint.h>
#include <string.h>

/* 1. compare-types-enum-errunion-slice-ignores-qualifiers (_Generic) */
enum CmpE { CMP_A = 1, CMP_B = 2 };

static __attribute__((noinline)) int test_enum_generic(void) {
  enum CmpE e = CMP_A;
  const enum CmpE ce = CMP_B;
  volatile enum CmpE ve = CMP_A;
  return _Generic(&e, enum CmpE *: 1, const enum CmpE *: 2, volatile enum CmpE *: 3, default: 0) * 100 +
         _Generic(&ce, enum CmpE *: 1, const enum CmpE *: 2, volatile enum CmpE *: 3, default: 0) * 10 +
         _Generic(&ve, enum CmpE *: 1, const enum CmpE *: 2, volatile enum CmpE *: 3, default: 0);
}

/* 2. complex-const-div-by-zero-or-inf-folds-to-nan */
static __attribute__((noinline)) void check_cdiv(void) {
  _Complex float a = __builtin_complex(1.0f, 1.0f) / __builtin_complex(0.0f, 0.0f);
  _Complex float b = __builtin_complex(1.0f, 1.0f) / 0.0f;
  _Complex float c = __builtin_complex(1.0f, 1.0f) / __builtin_inff();
  _Complex float d = __builtin_complex(1.0f, 1.0f) / __builtin_complex(__builtin_inff(), 0.0f);
  printf("cdiv=%d%d %d%d %d%d %d %d %d %d\n",
         __builtin_isinf(__real__ a) != 0, __builtin_isnan(__real__ a) != 0,
         __builtin_isinf(__real__ b) != 0, __builtin_isnan(__real__ b) != 0,
         __builtin_isinf(__imag__ b) != 0, __builtin_isnan(__imag__ b) != 0,
         __real__ c == 0.0f, __imag__ c == 0.0f,
         __real__ d == 0.0f, __imag__ d == 0.0f);
}

/* 3. complex-const-from-ull-converted-as-signed */
static __attribute__((noinline)) void check_cull(void) {
  _Complex double a = (_Complex double)18446744073709551615ULL;
  _Complex float b = (_Complex float)9223372036854775808ULL;
  _Complex double c = (_Complex double)0xF000000000000000ULL;
  printf("cull=%.1f %.1f %.1f %.1f %.1f %.1f\n",
         __real__ a, __imag__ a,
         (double)__real__ b, (double)__imag__ b,
         __real__ c, __imag__ c);
}

/* 4. complex-const-mul-folds-with-double-rounding */
static __attribute__((noinline)) void check_cmul_round(void) {
  _Complex double c = __builtin_complex(0x1.27365a6456ba5p+0, 0.0) *
                      __builtin_complex(0x1.63fdaf7759a4fp+0, 0.0);
  _Complex double d = __builtin_complex(0x1.9dc6db51c7e3ep+0, 0.0) *
                      __builtin_complex(0x1.38a962921b56bp+0, 0.0);
  uint64_t uc, ud;
  double rc = __real__ c, rd = __real__ d;
  memcpy(&uc, &rc, sizeof(uc));
  memcpy(&ud, &rd, sizeof(ud));
  printf("cmul=%08x%08x %08x%08x\n",
         (unsigned)(uc >> 32), (unsigned)uc,
         (unsigned)(ud >> 32), (unsigned)ud);
}

/* 5. complex-conversion-through-pointer-reads-real-twice */
static __attribute__((noinline)) void conv_cll(_Complex long long *a, _Complex double *o) { *o = *a; }
static __attribute__((noinline)) void conv_ci(_Complex int *a, _Complex double *o) { *o = *a; }
static __attribute__((noinline)) void conv_cf(_Complex float *a, _Complex double *o) { *o = *a; }

static __attribute__((noinline)) void check_cptr_conv(void) {
  _Complex long long a;
  __real__ a = 1LL;
  __imag__ a = 2LL;
  _Complex int b;
  __real__ b = 3;
  __imag__ b = 4;
  _Complex float c = __builtin_complex(5.0f, 6.0f);
  _Complex double o[3];
  conv_cll(&a, &o[0]);
  conv_ci(&b, &o[1]);
  conv_cf(&c, &o[2]);
  printf("cptr=%d %d %d %d %d %d\n",
         (int)__real__ o[0], (int)__imag__ o[0],
         (int)__real__ o[1], (int)__imag__ o[1],
         (int)__real__ o[2], (int)__imag__ o[2]);
}

/* 6. complex-eq-real-operand-no-imag */
static __attribute__((noinline)) int cmp_ci_ne(_Complex int z, int s) { return z != s; }
static __attribute__((noinline)) int cmp_ci_eq(int s, _Complex int z) { return s == z; }
static __attribute__((noinline)) int cmp_cd_eq(_Complex double z, double s) { return z == s; }
static __attribute__((noinline)) int cmp_cf_ne(_Complex float z, double s) { return z != s; }

int main(void) {
  _Complex int zi;
  __real__ zi = -1;
  __imag__ zi = 0;
  _Complex int zi2;
  __real__ zi2 = -1;
  __imag__ zi2 = 7;
  _Complex double zd = __builtin_complex(1.0, 0.0);
  _Complex float zf = __builtin_complex(2.5f, 0.0f);

  printf("enum=%d\n", test_enum_generic());
  check_cdiv();
  check_cull();
  check_cmul_round();
  check_cptr_conv();
  printf("ceq=%d %d %d %d %d\n",
         cmp_ci_ne(zi, -1), cmp_ci_eq(-1, zi), cmp_ci_ne(zi2, -1),
         cmp_cd_eq(zd, 1.0) && (zd == 1.0), cmp_cf_ne(zf, 2.5));
  return 0;
}
