#include <stdio.h>

/* docs/bugs/asm-align-omitted-fill-and-max-skip-rejected.md: the alignment
 * directives refuse an empty fill argument (`.p2align 4,,7`, which GCC emits
 * routinely), the third max-skip argument (`.balign 8,0,7`) and a bare
 * `.align` with no operand.  GNU as accepts all of them: an empty fill is
 * the fill omitted (zero padding, or nop in an executable section), and a
 * max-skip larger than the needed padding still pads, while a smaller one
 * leaves the address unaligned.  The unfixed compiler stops with
 * "bad expression syntax [,]" / "end of line expected" and the test fails
 * to build at every -O level. */

/* the report's reproducer, unchanged: `.p2align 2,,3` with an empty fill
 * argument must be accepted and tab[0] must read back as 5. */
#ifdef __arm__
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global tab\n"
        ".p2align 2,,3\n"
        "tab: .byte 5\n"
        ".text\n");
#else
__asm__(".data\n"
        ".global tab\n"
        ".p2align 2,,3\n"
        "tab: .byte 5\n"
        ".text\n");
#endif
extern unsigned char tab[];

/* empty fill + max skip, the needed padding fits (3 == 3): the padding is
 * emitted, ma1 is 4 bytes past ma0.  A fresh section starts at offset 0. */
__asm__(".pushsection .align_ms_fit,\"aw\"\n"
        ".global ma0, ma1\n"
        "ma0:\n"
        ".byte 0x11\n"
        ".p2align 2,,3\n"
        "ma1:\n"
        ".byte 0x22\n"
        ".popsection\n");

/* empty fill + max skip, the needed padding exceeds it (3 > 2): no
 * padding, mb1 stays 1 byte past mb0. */
__asm__(".pushsection .align_ms_over,\"aw\"\n"
        ".global mb0, mb1\n"
        "mb0:\n"
        ".byte 0x11\n"
        ".p2align 2,,2\n"
        "mb1:\n"
        ".byte 0x22\n"
        ".popsection\n");

/* the report's `.balign 8,,7` shape: empty fill, max skip 7, at offset 1
 * exactly 7 bytes are needed (== max skip) -> pad with zero.  mc1 is 8
 * bytes past mc0 and the padding reads back as zero. */
__asm__(".pushsection .align_balign8,\"aw\"\n"
        ".global mc0, mc1\n"
        "mc0:\n"
        ".byte 0x11\n"
        ".balign 8,,7\n"
        "mc1:\n"
        ".byte 0x22\n"
        ".popsection\n");

/* the report's `.balign 8,0,7` shape: explicit zero fill + max skip, the
 * padding fits (7 == 7) -> nd1 is 8 bytes past nd0. */
__asm__(".pushsection .align_balign8b,\"aw\"\n"
        ".global nd0, nd1\n"
        "nd0:\n"
        ".byte 0x11\n"
        ".balign 8,0,7\n"
        "nd1:\n"
        ".byte 0x22\n"
        ".popsection\n");

/* one less than the needed padding (7 > 6), even with an explicit fill:
 * no padding, ne1 stays 1 byte past ne0. */
__asm__(".pushsection .align_balign8c,\"aw\"\n"
        ".global ne0, ne1\n"
        "ne0:\n"
        ".byte 0x11\n"
        ".balign 8,0,6\n"
        "ne1:\n"
        ".byte 0x22\n"
        ".popsection\n");

/* a bare `.align` (no operand): accepted.  GAS on ARM aligns it to 4 bytes
 * (= `.align 2`); an x86 bare `.align` is a no-op, so the host branch
 * spells the same 4-byte alignment as `.p2align 2`, which means the same
 * on both targets. */
#ifdef __arm__
__asm__(".pushsection .align_bare,\"aw\"\n"
        ".global pf0, pf1\n"
        "pf0:\n"
        ".byte 0x11\n"
        ".align\n"
        "pf1:\n"
        ".byte 0x22\n"
        ".popsection\n");
#else
__asm__(".pushsection .align_bare,\"aw\"\n"
        ".global pf0, pf1\n"
        "pf0:\n"
        ".byte 0x11\n"
        ".p2align 2\n"
        "pf1:\n"
        ".byte 0x22\n"
        ".popsection\n");
#endif

/* neighbouring cases the fix must keep: `.p2align 2` with no fill at all
 * still zero-pads data (pg1 is 4 past pg0), `.space` keeps its explicit
 * fill (ph0[-1] and ph0[-3] are 0x5A, ph0[-4] the 0x22 before them). */
__asm__(".pushsection .align_keep,\"aw\"\n"
        ".global pg0, pg1, ph0\n"
        "pg0:\n"
        ".byte 0x11\n"
        ".p2align 2\n"
        "pg1:\n"
        ".byte 0x22\n"
        ".space 3,0x5A\n"
        "ph0:\n"
        ".popsection\n");

/* ... and `.p2align 2,0xAA` with an explicit fill still fills: pi1[-1]
 * is 0xAA, pi1[-4] the 0x11 before them. */
__asm__(".pushsection .align_keep2,\"aw\"\n"
        ".global pi0, pi1\n"
        "pi0:\n"
        ".byte 0x11\n"
        ".p2align 2,0xAA\n"
        "pi1:\n"
        ".popsection\n");

/* empty fill in an executable section: the padding must be nop, not
 * 0x0000 (`movs r0, r0` clobbers the flags), exactly as for a directive
 * with no fill at all (docs/bugs/asm-balign-pads-code-with-zeros.md).
 * `.p2align 2,,10` pads the 2-byte gap after the cmp with nops, so the
 * comparison flags survive and both cases print the right value; a zero
 * padding would print 0 0 instead of 1 0. */
#ifdef __arm__
__attribute__((noinline)) int fe(int a, int b)
{
  int r;
  __asm__ volatile("cmp %1, %2\n .p2align 2,,10\n bne 1f\n mov %0, #1\n b 2f\n1: mov %0, #0\n2:" : "=&r"(r) : "r"(a), "r"(b) : "cc");
  return r;
}
#else
__attribute__((noinline)) int fe(int a, int b)
{
  int r;
  __asm__ volatile("cmpl %2, %1\n .p2align 2,,10\n jne 1f\n movl $1, %0\n jmp 2f\n1: movl $0, %0\n2:" : "=&r"(r) : "r"(a), "r"(b) : "cc");
  return r;
}
#endif
extern unsigned char ma0[], ma1[], mb0[], mb1[], mc0[], mc1[];
extern unsigned char nd0[], nd1[], ne0[], ne1[], pf0[], pf1[];
extern unsigned char pg0[], pg1[], ph0[], pi0[], pi1[];

int main(void)
{
  printf("%d\n", tab[0]);
  printf("%d %d\n", (int)(ma1 - ma0), (int)(mb1 - mb0));
  printf("%d %d\n", (int)(mc1 - mc0), (int)mc1[-1]);
  printf("%d %d\n", (int)(nd1 - nd0), (int)(ne1 - ne0));
  printf("%d\n", (int)(pf1 - pf0));
  printf("%d %d %d %d\n", (int)(pg1 - pg0), (int)ph0[-1], (int)ph0[-3], (int)ph0[-4]);
  printf("%d %d %d\n", (int)(pi1 - pi0), (int)pi1[-1], (int)pi1[-4]);
  printf("%d %d\n", fe(5, 5), fe(5, 6));
  return 0;
}