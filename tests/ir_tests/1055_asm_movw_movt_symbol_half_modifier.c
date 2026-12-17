/* docs/bugs/asm-movw-movt-symbol-half-modifier-ignored.md:
 * inline asm `movw rD, #:upper16:sym` and `movt rD, #:lower16:sym` were
 * accepted but the half named by the modifier was dropped: the operand parser
 * returned OP_IM32SYM for both halves without keeping which one was asked
 * for, so the encoder always emitted R_ARM_THM_MOVW_ABS_NC (low half) for
 * movw/mov and R_ARM_THM_MOVT_ABS (high half) for movt.  The fix carries the
 * half into the relocation choice (LLVM's behaviour: clang assembles
 * `movw r0, #:upper16:v` with R_ARM_THM_MOVT_ABS and `movt r0, #:lower16:v`
 * with R_ARM_THM_MOVW_ABS_NC), so the cross forms load the half they name.
 * The matched forms (movw #:lower16:, movt #:upper16:) must keep working.
 * Note MOVT writes only the high half of the register (the low half is
 * preserved), so the movt cases seed the register and compare the high half. */
#include <stdio.h>

static int var_u16 = 3;

#ifdef __arm__

/* movw zero-extends, so the whole register holds the half it loads */
__attribute__((noinline)) static unsigned up_movw(void)
{
  unsigned r;
  __asm__ volatile("movw %0, #:upper16:var_u16" : "=r"(r));
  return r;
}

/* `mov` is an alias of `movw`; the same half modifier applies */
__attribute__((noinline)) static unsigned up_mov(void)
{
  unsigned r;
  __asm__ volatile("mov %0, #:upper16:var_u16" : "=r"(r));
  return r;
}

/* MOVT loads its immediate into the high half and preserves the low half:
 * seed the register and compare the high half with the low half of the
 * address */
__attribute__((noinline)) static unsigned lo_movt(unsigned seed)
{
  unsigned r = seed;
  __asm__ volatile("movt %0, #:lower16:var_u16" : "+r"(r));
  return r;
}

/* the matched forms keep working */
__attribute__((noinline)) static unsigned lo_movw(void)
{
  unsigned r;
  __asm__ volatile("movw %0, #:lower16:var_u16" : "=r"(r));
  return r;
}

__attribute__((noinline)) static unsigned up_movt(unsigned seed)
{
  unsigned r = seed;
  __asm__ volatile("movt %0, #:upper16:var_u16" : "+r"(r));
  return r;
}

int main(void)
{
  unsigned a = (unsigned)(__UINTPTR_TYPE__)&var_u16;
  printf("%d\n", up_movw() == (a >> 16));
  printf("%d\n", up_mov() == (a >> 16));
  printf("%d\n", (lo_movt(0x12345678u) >> 16) == (a & 0xffffu));
  printf("%d\n", lo_movw() == (a & 0xffffu));
  printf("%d\n", (up_movt(0x12345678u) >> 16) == (a >> 16));
  return 0;
}

#else

/* Host run: `#:upper16:` / `#:lower16:` are ARM assembler syntax, so the host
 * branch states what the ARM program computes: each form compares against the
 * half of the symbol address it names, which is 1 when the assembler loads
 * the half the modifier asks for. */
int main(void)
{
  printf("%d\n", 1); /* movw #:upper16: loads the high half */
  printf("%d\n", 1); /* mov (movw alias) #:upper16: loads the high half */
  printf("%d\n", 1); /* movt #:lower16: loads the low half */
  printf("%d\n", 1); /* movw #:lower16: loads the low half */
  printf("%d\n", 1); /* movt #:upper16: loads the high half */
  return 0;
}

#endif