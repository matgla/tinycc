/* The ACLE DSP / SIMD32 / saturation intrinsics of include/arm_acle.h, each
 * on a set of operands chosen to hit lane overflow, saturation, sign and the
 * exchanged-halves forms.  Operands come through volatile arrays, so nothing
 * is folded; the expected output is what arm-none-eabi-gcc's own arm_acle.h
 * gives for the same program on a Cortex-M33. */
#include <arm_acle.h>
#include <stdint.h>
#include <stdio.h>

#if !defined(__ARM_FEATURE_DSP) || !defined(__ARM_FEATURE_SIMD32) || !defined(__ARM_FEATURE_SAT)
#error "the DSP extension feature macros are missing"
#endif

#ifndef __TINYC__
/* gcc's arm_acle.h (the reference run) leaves out ACLE's multiply-only
 * halfword forms: the accumulating ones with a zero accumulator */
#define __smulbb(a, b) __smlabb(a, b, 0)
#define __smulbt(a, b) __smlabt(a, b, 0)
#define __smultb(a, b) __smlatb(a, b, 0)
#define __smultt(a, b) __smlatt(a, b, 0)
#define __smulwb(a, b) __smlawb(a, b, 0)
#define __smulwt(a, b) __smlawt(a, b, 0)
#endif

static volatile uint32_t in[] = {0x00000000u, 0x00010002u, 0x7fff8000u, 0x80007fffu, 0xffffffffu,
                                 0x12345678u, 0x9abcdef0u, 0x7f80ff01u, 0x80000000u, 0x7fffffffu};
#define N ((int)(sizeof(in) / sizeof(in[0])))

static uint32_t h; /* running hash: one line per intrinsic */

static void mix(uint32_t v)
{
  h = (h ^ v) * 16777619u;
}

#define START() (h = 2166136261u)
#define DONE(name) printf("%-9s %08lx\n", name, (unsigned long)h)

#define T2(fn)                                                                 \
  do                                                                           \
  {                                                                            \
    START();                                                                   \
    for (int i = 0; i < N; i++)                                                \
      for (int j = 0; j < N; j++)                                              \
        mix((uint32_t)fn(in[i], in[j]));                                       \
    DONE(#fn);                                                                 \
  } while (0)

#define T3(fn)                                                                 \
  do                                                                           \
  {                                                                            \
    START();                                                                   \
    for (int i = 0; i < N; i++)                                                \
      for (int j = 0; j < N; j++)                                              \
        mix((uint32_t)fn(in[i], in[j], in[(i + j) % N]));                      \
    DONE(#fn);                                                                 \
  } while (0)

#define TL(fn)                                                                 \
  do                                                                           \
  {                                                                            \
    START();                                                                   \
    for (int i = 0; i < N; i++)                                                \
      for (int j = 0; j < N; j++)                                              \
      {                                                                        \
        int64_t acc = (int64_t)(((uint64_t)in[(i + j) % N] << 32) | in[(i * 3 + j) % N]); \
        int64_t r = fn(in[i], in[j], acc);                                     \
        mix((uint32_t)r);                                                      \
        mix((uint32_t)((uint64_t)r >> 32));                                    \
      }                                                                        \
    DONE(#fn);                                                                 \
  } while (0)

static void sat_tests(void)
{
  START();
  for (int i = 0; i < N; i++)
  {
    int32_t x = (int32_t)in[i];
    mix((uint32_t)__ssat(x, 1));
    mix((uint32_t)__ssat(x, 8));
    mix((uint32_t)__ssat(x, 16));
    mix((uint32_t)__ssat(x, 32));
    mix(__usat(x, 0));
    mix(__usat(x, 8));
    mix(__usat(x, 31));
    mix((uint32_t)__ssat16(x, 1));
    mix((uint32_t)__ssat16(x, 8));
    mix((uint32_t)__ssat16(x, 16));
    mix(__usat16(x, 0));
    mix(__usat16(x, 7));
    mix(__usat16(x, 15));
  }
  DONE("sat");
}

static void single_tests(void)
{
  START();
  for (int i = 0; i < N; i++)
  {
    mix((uint32_t)__qdbl((int32_t)in[i]));
    mix((uint32_t)__sxtb16(in[i]));
    mix(__uxtb16(in[i]));
  }
  DONE("single");
}

/* __sel picks by the GE flags the add/sub before it left */
static void sel_tests(void)
{
  START();
  for (int i = 0; i < N; i++)
    for (int j = 0; j < N; j++)
    {
      uint32_t s;
      __asm__ volatile("usub8 %0, %1, %2" : "=r"(s) : "r"(in[i]), "r"(in[j]));
      mix(s);
      mix(__sel(in[i], in[j]));
    }
  DONE("sel");
}

int main(void)
{
  /* a few values written out, for a reader */
  printf("smuad(0x00030002, 0x00050004) = %ld\n", (long)__smuad(0x00030002, 0x00050004));
  printf("smlabb(-3, 7, 100) = %ld\n", (long)__smlabb(-3, 7, 100));
  printf("smultb(0x00050000, 0x0000fffe) = %ld\n", (long)__smultb(0x00050000, 0x0000fffe));
  printf("qadd(0x7fffffff, 1) = %08lx\n", (unsigned long)(uint32_t)__qadd(0x7fffffff, 1));
  printf("qsub(5, 7) = %ld\n", (long)__qsub(5, 7));
  printf("smlald(0x00020003, 0x00040005, 1<<40) = %lld\n",
         (long long)__smlald(0x00020003, 0x00040005, (int64_t)1 << 40));
  printf("usad8(0x01020304, 0x04030201) = %lu\n", (unsigned long)__usad8(0x01020304u, 0x04030201u));
  printf("ssat(300, 8) = %ld, usat(-5, 8) = %lu\n", (long)__ssat(300, 8), (unsigned long)__usat(-5, 8));

  T2(__qadd);
  T2(__qsub);
  T2(__smulbb);
  T2(__smulbt);
  T2(__smultb);
  T2(__smultt);
  T2(__smulwb);
  T2(__smulwt);
  T3(__smlabb);
  T3(__smlabt);
  T3(__smlatb);
  T3(__smlatt);
  T3(__smlawb);
  T3(__smlawt);

  T2(__sadd8);
  T2(__ssub8);
  T2(__sadd16);
  T2(__ssub16);
  T2(__sasx);
  T2(__ssax);
  T2(__qadd8);
  T2(__qsub8);
  T2(__qadd16);
  T2(__qsub16);
  T2(__qasx);
  T2(__qsax);
  T2(__shadd8);
  T2(__shsub8);
  T2(__shadd16);
  T2(__shsub16);
  T2(__shasx);
  T2(__shsax);
  T2(__uadd8);
  T2(__usub8);
  T2(__uadd16);
  T2(__usub16);
  T2(__uasx);
  T2(__usax);
  T2(__uqadd8);
  T2(__uqsub8);
  T2(__uqadd16);
  T2(__uqsub16);
  T2(__uqasx);
  T2(__uqsax);
  T2(__uhadd8);
  T2(__uhsub8);
  T2(__uhadd16);
  T2(__uhsub16);
  T2(__uhasx);
  T2(__uhsax);

  T2(__usad8);
  T3(__usada8);
  T2(__sxtab16);
  T2(__uxtab16);

  T2(__smuad);
  T2(__smuadx);
  T2(__smusd);
  T2(__smusdx);
  T3(__smlad);
  T3(__smladx);
  T3(__smlsd);
  T3(__smlsdx);
  TL(__smlald);
  TL(__smlaldx);
  TL(__smlsld);
  TL(__smlsldx);

  sat_tests();
  single_tests();
  sel_tests();
  return 0;
}
