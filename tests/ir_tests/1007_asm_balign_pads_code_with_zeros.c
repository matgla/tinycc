#include <stdio.h>

/* docs/bugs/asm-balign-pads-code-with-zeros.md: `.balign` without a fill
 * value padded with 0x00 bytes even in executable sections. In Thumb 0x0000
 * is `movs r0, r0`: it executes and sets N and Z from r0, so flags living
 * across the directive are lost. GAS pads Thumb code with `nop` (0xbf00) for
 * `.align`/`.balign`/`.p2align` alike. */

/* the report's reproducer, unchanged: the `.balign 4` between `cmp` and
 * `bne` must not clobber the comparison flags. Where the padding is emitted
 * (depends on the code before the asm, so on the -O level), the unfixed
 * compiler runs it as `movs r0, r0` and prints 0 0 instead of 1 0. */
__attribute__((noinline)) int f(int a, int b)
{
  int r;
  a = a + 1 - 1;
#ifdef __arm__
  __asm__ volatile("it al\n moval r3, r3\n cmp %1, %2\n .balign 4\n bne 1f\n mov %0, #1\n b 2f\n1: mov %0, #0\n2:" : "=&r"(r) : "r"(a), "r"(b) : "cc", "r3");
#else
  __asm__ volatile("cmpl %2, %1\n .balign 4\n jne 1f\n movl $1, %0\n jmp 2f\n1: movl $0, %0\n2:" : "=&r"(r) : "r"(a), "r"(b) : "cc");
#endif
  return r;
}

/* the same directive spelled `.p2align`, and spelled `.align N` (which the
 * ARM assembler rewrites to p2align): both must pad with nop too. The
 * function starts at its own section's offset 0 (-ffunction-sections), so the
 * `cmp` lands at 4 and the 2-byte gap is emitted at every -O level; the
 * unfixed compiler runs it as `movs r0, r0` and prints 0 0. */
__attribute__((noinline)) int fp(int a, int b)
{
  int r;
#ifdef __arm__
  __asm__ volatile("cmp %1, %2\n .p2align 2\n bne 1f\n mov %0, #1\n b 2f\n1: mov %0, #0\n2:" : "=&r"(r) : "r"(a), "r"(b) : "cc");
#else
  __asm__ volatile("cmpl %2, %1\n .p2align 2\n jne 1f\n movl $1, %0\n jmp 2f\n1: movl $0, %0\n2:" : "=&r"(r) : "r"(a), "r"(b) : "cc");
#endif
  return r;
}

__attribute__((noinline)) int fa(int a, int b)
{
  int r;
#ifdef __arm__
  __asm__ volatile("cmp %1, %2\n .align 2\n bne 1f\n mov %0, #1\n b 2f\n1: mov %0, #0\n2:" : "=&r"(r) : "r"(a), "r"(b) : "cc");
#else
  __asm__ volatile("cmpl %2, %1\n .align 2\n jne 1f\n movl $1, %0\n jmp 2f\n1: movl $0, %0\n2:" : "=&r"(r) : "r"(a), "r"(b) : "cc");
#endif
  return r;
}

/* neighbouring case the fix must keep: `.balign` without a fill in a data
 * section still pads with zero bytes. A fresh section starts at offset 0;
 * one .byte forces 15 bytes of padding before g7, which must all be zero. */
__asm__(".pushsection .balign_pad_data,\"aw\"\n"
        ".global g7\n"
        ".byte 0x11\n"
        ".balign 16\n"
        "g7:\n"
        ".popsection\n");
extern char g7[];

int main(void)
{
  printf("%d\n", f(5, 5));
  printf("%d\n", f(5, 6));
  printf("%d\n", fp(5, 5));
  printf("%d\n", fp(5, 6));
  printf("%d\n", fa(5, 5));
  printf("%d\n", fa(5, 6));
  int i, ok = 1;
  for (i = 15; i >= 1; --i)
    if ((unsigned char)g7[-i] != 0)
      ok = 0;
  printf("%d\n", ok);
  return 0;
}