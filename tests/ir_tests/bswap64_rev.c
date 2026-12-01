/* __builtin_bswap64 at run time: two REVs with the words swapped
   (asm/bswap64_rev.c checks the code).  Every byte distinct, top bits set, so
   a byte in the wrong place, a word not swapped, or a lost sign shows. */
#include <stdio.h>
#include <stdint.h>

static uint64_t __attribute__((noinline)) sw(uint64_t x) { return __builtin_bswap64(x); }
static uint64_t __attribute__((noinline)) swp(const volatile uint64_t *p) { return __builtin_bswap64(*p); }
static uint64_t __attribute__((noinline)) swadd(uint64_t x, uint64_t y) { return __builtin_bswap64(x) + y; }

int main(void)
{
  static const struct { uint64_t in, out; } cases[] = {
      {0x0102030405060708ull, 0x0807060504030201ull},
      {0x8899aabbccddeeffull, 0xffeeddccbbaa9988ull},
      {0xff00000000000000ull, 0x00000000000000ffull},
      {0x00000000000000ffull, 0xff00000000000000ull},
      {0x00000000ffffffffull, 0xffffffff00000000ull},
      {0, 0},
  };
  int errors = 0;
  for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++)
  {
    volatile uint64_t v = cases[i].in;
    if (sw(v) != cases[i].out || swp(&v) != cases[i].out || sw(sw(v)) != cases[i].in)
    {
      printf("case %u: 0x%08lx%08lx\n", i, (unsigned long)(sw(v) >> 32), (unsigned long)sw(v));
      errors++;
    }
  }
  /* swapped low word 0xffffffff + 1 carries into the high word */
  if (swadd(0xffffffff00000000ull, 1) != 0x100000000ull)
    errors++, printf("swadd carry\n");
  if (swadd(0xff00000000000000ull, 1) != 0x100ull)
    errors++, printf("swadd low\n");
  printf(errors ? "FAIL\n" : "OK\n");
  return errors;
}
