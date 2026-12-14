/* docs/bugs/abs-builtin-argument-not-converted.md:
 * __builtin_*abs must convert its argument to the builtin's parameter type
 * before computing the absolute value; the width, the helper and the result
 * type must come from the prototype, not from the argument's own type.
 * The three reproducers of the report (llabs_int.c, uabs_narrow.c,
 * const_float.c), merged into one main(). */
#include <stdio.h>

/* --- out/llabs_int.c --- */
__attribute__((noinline)) long long f(int x){ return __builtin_llabs(x); }
__attribute__((noinline)) long long g(unsigned x){ return __builtin_llabs(x); }

/* --- out/uabs_narrow.c --- */
#ifndef __TINYC__
static inline unsigned __builtin_uabs_(int x){ return x<0 ? -(unsigned)x : (unsigned)x; }
#define __builtin_uabs(x) __builtin_uabs_(x)
#endif
__attribute__((noinline)) int h(short x){ return __builtin_uabs(x) - 10 > 0; }
__attribute__((noinline)) int i(signed char x){ return (int)sizeof(__builtin_uabs(x)) * 1000 + __builtin_uabs(x); }
__attribute__((noinline)) unsigned j(long long x){ return __builtin_uabs(x) > 100u; }

/* neighbouring cases the fix must keep working */
__attribute__((noinline)) long long k(long long x){ return __builtin_llabs(x); }
__attribute__((noinline)) int m(int x){ return __builtin_abs(x); }

int main(void){
  /* out/llabs_int.c */
  printf("%lld\n", f(-2147483647-1));
  printf("%lld\n", g(4000000000u));
  printf("%d\n", (int)sizeof(__builtin_llabs(1)));
  /* out/uabs_narrow.c */
  printf("%d\n", h(-5));
  printf("%d\n", i(-128));
  printf("%u\n", j(0x1ffffffffLL));
  printf("%d\n", __builtin_uabs((short)-5) - 10 > 0);
  /* out/const_float.c */
  printf("%d\n", (int)__builtin_llabs(-2.5));
  printf("%d\n", (int)__builtin_labs(-7.0));
  /* neighbours */
  printf("%lld\n", k(-1234567890123LL));
  printf("%d\n", m(-5));
  printf("%d\n", __builtin_abs(-7));
  printf("%d\n", (int)__builtin_labs(-5L));
  return 0; }