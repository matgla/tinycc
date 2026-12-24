/* docs/bugs/asm-vcmpe-assembled-as-vcmp.md: the inline assembler assembled
 * vcmpe.f32 as vcmp.f32 -- the 'e' that selects the signalling encoding was
 * never looked at, so a quiet NaN operand did not raise Invalid Operation
 * (FPSCR.IOC stayed 0).  The report's reproducer is kept unchanged; the
 * vcmpeq case keeps the fix from being too broad: vcmpeq is vcmp + eq, not
 * vcmpe, and must keep the quiet encoding.  The non-ARM build prints the
 * same values the fixed ARM build produces on QEMU. */
#include <stdio.h>

/* Report's reproducer: a quiet compare of a quiet NaN keeps IOC 0. */
__attribute__((noinline)) static unsigned quiet(unsigned bits)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvmsr fpscr, %2\n\tvcmp.f32 s0, s0\n\tvmrs %0, fpscr"
                   : "=r"(r) : "r"(bits), "r"(0u) : "s0");
#else
  r = 0;
#endif
  return r & 1u;
}

/* Report's reproducer: a signalling compare of a quiet NaN raises IOC. */
__attribute__((noinline)) static unsigned signalling(unsigned bits)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvmsr fpscr, %2\n\tvcmpe.f32 s0, s0\n\tvmrs %0, fpscr"
                   : "=r"(r) : "r"(bits), "r"(0u) : "s0");
#else
  r = 1;
#endif
  return r & 1u;
}

/* Neighbour: vcmpeq is vcmp with the eq condition, not vcmpe: it must keep
 * the quiet encoding (IOC 0 for a quiet NaN). */
__attribute__((noinline)) static unsigned quiet_cond(unsigned bits)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvmsr fpscr, %2\n\tvcmpeq.f32 s0, s0\n\tvmrs %0, fpscr"
                   : "=r"(r) : "r"(bits), "r"(0u) : "s0");
#else
  r = 0;
#endif
  return r & 1u;
}

int main(void)
{
  printf("vcmp %u\n", quiet(0x7fc00000u));
  printf("vcmpe %u\n", signalling(0x7fc00000u));
  printf("vcmpeq %u\n", quiet_cond(0x7fc00000u));
  return 0;
}