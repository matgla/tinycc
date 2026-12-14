/* docs/bugs/asm-movw-lower16-operator-rejected.md:
 * inline asm `movw rD, #:lower16:X` and `movt rD, #:upper16:X` -- the operand
 * modifier GNU as uses to build a 32-bit constant or address out of its two
 * halves -- was refused by the operand parser with "bad expression syntax [:]".
 * f() is the report's reproducer.  The rest keeps the shapes the fix must not
 * change: a half used as an ordinary immediate (half_add), the plain
 * movw/movt immediates (plain), and the symbol halves the pair reaches through
 * its relocation (half_sym, half_sym_off, half_sym_neg).  A plain symbol
 * immediate is a different defect, reported separately in
 * docs/bugs/asm-symbolic-immediate-dropped-operand.md: `movw rD, #target` is
 * still refused here, not encoded as 0. */
#include <stdio.h>

static int target = 0x5678;

#ifdef __arm__

/* the report's reproducer: #:lower16:0x12345 = 0x2345, plus its argument */
__attribute__((noinline)) static int f(int a)
{
  int r;
  __asm__ volatile("movw %0, #:lower16:0x12345\n\t"
                   "add %0, %0, %1"
                   : "=&r"(r)
                   : "r"(a)
                   : "r2", "r3", "cc");
  return r;
}

/* the pair builds the whole 32-bit constant from its two halves */
__attribute__((noinline)) static int halves(int a)
{
  int r;
  __asm__ volatile("movw %0, #:lower16:0x12345678\n\t"
                   "movt %0, #:upper16:0x12345678"
                   : "=&r"(r)
                   : "r"(a)
                   : "r2", "r3", "cc");
  return r + a;
}

/* a half used where an ordinary immediate operand is legal */
__attribute__((noinline)) static int half_add(int a)
{
  int r;
  __asm__ volatile("movw %0, %1\n\t"
                   "add %0, %0, #:lower16:0x12340f00"
                   : "=&r"(r)
                   : "r"(a)
                   : "cc");
  return r;
}

/* the halves of a symbol address: MOVW and MOVT carry them as the REL addend
 * of their R_ARM_THM_MOVW_ABS_NC / R_ARM_THM_MOVT_ABS relocation */
__attribute__((noinline)) static int half_sym(void)
{
  unsigned addr;
  __asm__ volatile("movw %0, #:lower16:target\n\t"
                   "movt %0, #:upper16:target"
                   : "=&r"(addr));
  return addr == (unsigned)(unsigned long)&target;
}

/* the same with an offset: the pair's relocation addend is that offset, which
 * the linker adds to the symbol before taking the half (it is signed, and it
 * must fit in the 16 bits the instruction's immediate fields hold) */
__attribute__((noinline)) static int half_sym_off(void)
{
  unsigned addr;
  __asm__ volatile("movw %0, #:lower16:target+4\n\t"
                   "movt %0, #:upper16:target+4"
                   : "=&r"(addr));
  return addr == (unsigned)(unsigned long)&target + 4;
}

__attribute__((noinline)) static int half_sym_neg(void)
{
  unsigned addr;
  __asm__ volatile("movw %0, #:lower16:target-8\n\t"
                   "movt %0, #:upper16:target-8"
                   : "=&r"(addr));
  return addr == (unsigned)(unsigned long)&target - 8;
}

/* unchanged shapes: movw/movt with plain immediates */
__attribute__((noinline)) static int plain(int a)
{
  int r;
  __asm__ volatile("movw %0, #0x2345\n\t"
                   "movt %0, #0x1234\n\t"
                   "add %0, %0, %1"
                   : "=&r"(r)
                   : "r"(a)
                   : "r2", "r3", "cc");
  return r;
}

int main(void)
{
  printf("%d\n", f(1));
  printf("%d\n", halves(2));
  printf("%d\n", half_add(1));
  printf("%d\n", half_sym());
  printf("%d\n", half_sym_off());
  printf("%d\n", half_sym_neg());
  printf("%d\n", plain(1));
  printf("%d\n", target);
  return 0;
}

#else

/* Host run: `#:lower16:` is ARM assembler syntax, so the host branch states
 * what the ARM program computes. */
int main(void)
{
  printf("%d\n", 0x2345 + 1);          /* #:lower16:0x12345 + 1 */
  printf("%d\n", 0x12345678 + 2);     /* #:lower16: + #:upper16: of a constant */
  printf("%d\n", 1 + 0x0f00);         /* a half as an ordinary immediate */
  printf("%d\n", 1);                  /* the halves of a symbol address */
  printf("%d\n", 1);                  /* ... and of that address plus an offset */
  printf("%d\n", 1);                  /* ... or minus one */
  printf("%d\n", 0x12342345 + 1);     /* plain movw / movt immediates */
  printf("%d\n", target);
  return 0;
}

#endif
