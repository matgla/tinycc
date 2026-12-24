/* Regression for docs/bugs/asm-vfp-input-scratch-clobbers-earlier-input.md.
 * Hard-float VFP inputs must be moved directly to their asm destination
 * registers, without a scratch GPR that another input has already loaded. */
#include <stdio.h>

static unsigned float_bits(float f)
{
  union { float f; unsigned u; } v;
  v.f = f;
  return v.u;
}

/* The report's minimized out/r3.c reproducer, verbatim on ARM. */
__attribute__((noinline)) unsigned x(float a, float b)
{
  unsigned d;
#ifdef __arm__
  __asm__("eor %0, %1, %2" : "=r"(d) : "r"(a), "r"(b));
#else
  d = float_bits(a) ^ float_bits(b);
#endif
  return d;
}

/* Neighbouring variant: a non-commutative operation catches operand swaps. */
__attribute__((noinline)) unsigned x_sub(float a, float b)
{
  unsigned d;
#ifdef __arm__
  __asm__("sub %0, %1, %2" : "=r"(d) : "r"(a), "r"(b));
#else
  d = float_bits(a) - float_bits(b);
#endif
  return d;
}

/* A larger variant with the same two-input pattern in a lt() helper. */
__attribute__((noinline)) int lt(float a, float b)
{
  unsigned d;
#ifdef __arm__
  __asm__("eor %0, %1, %2" : "=r"(d) : "r"(a), "r"(b));
#else
  d = float_bits(a) ^ float_bits(b);
#endif
  return d == 0 ? 0 : (a < b);
}

/* Three inputs exercise the same scratch-allocation path with more operands. */
__attribute__((noinline)) unsigned x3(float a, float b, float c)
{
  unsigned d;
#ifdef __arm__
  __asm__("eor %0, %1, %2\n\teor %0, %0, %3"
          : "=r"(d) : "r"(a), "r"(b), "r"(c));
#else
  d = float_bits(a) ^ float_bits(b) ^ float_bits(c);
#endif
  return d;
}

/* The report's integer control: these inputs already live in GPRs. */
__attribute__((noinline)) unsigned x_int(unsigned a, unsigned b)
{
  unsigned d;
#ifdef __arm__
  __asm__("eor %0, %1, %2" : "=r"(d) : "r"(a), "r"(b));
#else
  d = a ^ b;
#endif
  return d;
}

int main(void)
{
  printf("%x\n", x(1.0f, 2.0f));
  printf("%x %x %x %x\n", x_sub(1.0f, 2.0f), x3(1.0f, 2.0f, 3.0f),
         x_int(0x3f800000u, 0x40000000u), x_int(7u, 11u));
  printf("%d %d %d\n", lt(1.0f, 2.0f), lt(2.0f, 1.0f), lt(1.0f, 1.0f));
  return 0;
}
