#include <stdio.h>

/* docs/bugs/literal-pool-ldrld-width-dedup.md: the literal pool de-duplicates
   entries by (sym, imm) only, so a 64-bit LDRD of 0x12345678ull can share the
   pool entry of a 32-bit LDR of 0x12345678u and read the word that follows it
   as its high half. */

volatile unsigned g32;
volatile unsigned long long g64;

static inline unsigned key32(void) { return 0x12345678u; }

/* Report reproducer: with key32() inlined (-O1/-O2/-Os) the 32-bit literal
   lands in the same pool as the 64-bit one. */
__attribute__((noinline)) unsigned long long f_inline_key(int c)
{
  g32 = key32();
  return c ? 0x12345678ull : 0x1122334455667788ull;
}

/* Variant: the 32-bit store is written directly in f, so even -O0 shares. */
__attribute__((noinline)) unsigned long long f_direct(int c)
{
  g32 = 0x12345678u;
  return c ? 0x12345678ull : 0x1122334455667788ull;
}

/* Neighbouring case the fix must keep: a 32-bit load may share an existing
   wider (8-byte) entry of the same value, reading its low half. */
__attribute__((noinline)) unsigned narrow_after_wide(void)
{
  g64 = 0x12345678ull; /* 8-byte pool entry allocated first */
  return 0x12345678u;  /* 32-bit load: may share the low word of it */
}

/* Two 64-bit loads of the same value still share one 8-byte entry. */
__attribute__((noinline)) unsigned long long two_wide(void)
{
  g64 = 0x1122334455667788ull;
  return 0x1122334455667788ull;
}

int main(void)
{
  printf("%016llx\n", f_inline_key(1));
  printf("%016llx\n", f_inline_key(0));
  printf("%08x\n", g32);

  g32 = 0;
  printf("%016llx\n", f_direct(1));
  printf("%016llx\n", f_direct(0));
  printf("%08x\n", g32);

  printf("%08x\n", narrow_after_wide());
  printf("%016llx\n", g64);
  printf("%016llx\n", two_wide());
  printf("%016llx\n", g64);
  return 0;
}