/* Regression test: a function's __attribute__((aligned(N))) (N > 4) must
 * survive -ffunction-sections folding.  The per-function sections are folded
 * back into .text by the linker (split_text_by_function for objects,
 * coalesce_split_sections for the link); folding them at 4-byte alignment
 * dropped the alignment, so a and b landed at offsets 32/48 instead of
 * multiples of 64.  k exercises an explicit section(".text.hot.k") with
 * aligned(32).  Only aligned functions' low address bits are printed: an
 * unaligned function's address depends on layout, an aligned one's does not
 * (the image base is 64-aligned). */
#include <stdint.h>
#include <stdio.h>

__attribute__((noinline, aligned(64))) int a(int x) { return x + 1; }
__attribute__((noinline)) int pad(int x) { return x * 3; }
__attribute__((noinline, aligned(64))) int b(int x) { return x + 2; }
__attribute__((noinline, aligned(32), section(".text.hot.k"))) int k(int x)
{
  return x + 3;
}
__attribute__((noinline)) unsigned low64(int (*f)(int))
{
  return (unsigned)((uintptr_t)f & 62);
}
__attribute__((noinline)) unsigned low32(int (*f)(int))
{
  return (unsigned)((uintptr_t)f & 30);
}

int main(void)
{
  printf("%u %u %u %d\n", low64(a), low64(b), low32(k), a(1) + b(2) + pad(3) + k(4));
  return 0;
}
