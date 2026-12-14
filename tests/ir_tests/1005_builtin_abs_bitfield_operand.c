/* Regression test for docs/bugs/abs-builtin-bitfield-operand-not-extracted.md:
 * the __builtin_abs-family helper-call paths (64-bit, and unsigned 32-bit)
 * must extract a bit-field operand before handing it to FUNCPARAMVAL. */
#include <stdio.h>
#include <stdlib.h>

/* Hosts have no __builtin_uabs; the report's programs use an equivalent. */
#ifndef __TINYC__
#define __builtin_uabs(x) ((x)<0 ? -(unsigned)(x) : (unsigned)(x))
#endif

/* out/bf64.c: __builtin_llabs of a 40-bit and a 20-bit field. */
struct S64 { long long c:40; long long d:20; };
__attribute__((noinline)) long long g64(struct S64 *s){ return __builtin_llabs(s->c); }
__attribute__((noinline)) long long h64(struct S64 *s){ return __builtin_llabs(s->d); }

/* out/bfu.c: __builtin_uabs of signed bit-fields. */
struct SU { int a:5; int b:11; };
__attribute__((noinline)) unsigned gu(struct SU *s){ return __builtin_uabs(s->a); }
__attribute__((noinline)) unsigned hu(struct SU *s){ return __builtin_uabs(s->b) + 100000u; }

/* out/misc.c: the abs family mixed over bit-fields and plain values. */
struct SM { int a:5; unsigned b:7; long long c:40; };
__attribute__((noinline)) int f(int a, int b){ return __builtin_labs(a && b) + __builtin_labs(a < b) * 10 + __builtin_labs(a || b)*100; }
__attribute__((noinline)) long long g(struct SM *s){ return __builtin_labs(s->a) + __builtin_labs(s->b)*100 + __builtin_llabs(s->c)*10000; }
__attribute__((noinline)) long long h(long long x, long long y, int c){ return x * 3 + llabs(c ? x : y) + __builtin_llabs(llabs(y) - x) + (c > 0 ? llabs(x) : 5); }
__attribute__((noinline)) int i(int *p, int c){ int r = abs(*p++); return r + abs(c > 3) + abs(c && *p) + __builtin_uabs(*p); }

/* Neighbours the fix must keep: the same builtins on plain (non-bit-field)
 * values, and the branchless signed path / ordinary call path on a bit-field. */
__attribute__((noinline)) long long plain_ll(long long x){ return __builtin_llabs(x); }
__attribute__((noinline)) unsigned plain_u(int x){ return __builtin_uabs(x); }
__attribute__((noinline)) int bf_branchless(struct SM *s){ return __builtin_labs(s->a) + abs(s->b); }

int main(void){
  struct S64 s64 = {-123456789, -77};
  printf("%lld\n", g64(&s64));
  printf("%lld\n", h64(&s64));
  struct SU su = {-7, -700};
  printf("%u\n", gu(&su));
  printf("%u\n", hu(&su));
  struct SM sm = {-7, 100, -123456789};
  int a[3] = {-4, -9, 0};
  printf("%d\n", f(1,2)); printf("%d\n", f(0,0));
  printf("%lld\n", g(&sm));
  printf("%lld\n", h(-5, 11, 0)); printf("%lld\n", h(-5000000000LL, -11, 1));
  printf("%d\n", i(a, 4));
  printf("%lld\n", plain_ll(-42));
  printf("%lld\n", plain_ll(42));
  printf("%u\n", plain_u(-42));
  printf("%d\n", bf_branchless(&sm));
  return 0;
}