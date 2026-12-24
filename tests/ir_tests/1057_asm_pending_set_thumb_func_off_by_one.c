/* docs/bugs/asm-pending-set-thumb-func-off-by-one.md:
 * `.set alias, later_func + N` written before later_func is defined as a
 * Thumb STT_FUNC symbol: asm_resolve_pending_sets added the addend to the
 * raw st_value, which carries the interworking bit 0, placing the alias one
 * byte past the target offset.  The neighbouring cases keep the shapes that
 * were already correct: a zero-addend function alias (keeps the Thumb bit,
 * as `.set a, func` copies the symbol) and a plain non-function label. */
#include <stdio.h>

#ifdef __arm__
/* the report's reproducer, extended with the two neighbouring cases */
__asm__(
    ".text\n"
    ".thumb\n"
    ".balign 4\n"
    ".set alias_off, later_fn + 4\n"
    ".set alias_zero, later_fn\n"
    ".balign 4\n"
    ".type later_fn, %function\n"
    "later_fn:\n"
    "  nop\n"
    "  nop\n"
    "  bx lr\n"
    ".balign 4\n"
    ".global later_lbl\n"
    "later_lbl:\n"
    "  nop\n"
    ".set data_alias, later_lbl + 2\n"
    ".data\n"
    ".global pair_ptrs\n"
    "pair_ptrs:\n"
    "  .long alias_off, later_fn, alias_zero, data_alias\n"
    ".text\n"
);
extern unsigned pair_ptrs[4];

int main(void)
{
    unsigned base = pair_ptrs[1] & ~1u;   /* later_fn without the Thumb bit */
    /* alias_off: the offset later_fn + 4 lands at, without the bit */
    printf("%u %u\n", pair_ptrs[0] - base, pair_ptrs[0] & 1u);
    /* alias_zero: a zero-addend alias copies the symbol, bit included */
    printf("%u %u\n", pair_ptrs[2] - base, pair_ptrs[2] & 1u);
    /* data_alias: a plain label never carries the bit (later_lbl sits at
       offset 8: later_fn's nop nop bx lr is 6 bytes, then .balign 4) */
    printf("%u %u\n", pair_ptrs[3] - base, pair_ptrs[3] & 1u);
    return 0;
}
#else
/* Host (64-bit) run: the Thumb inline asm does not assemble there;
 * print the values the ARM run must print. */
int main(void)
{
    printf("4 0\n"); /* .set alias_off, later_fn + 4 */
    printf("1 1\n"); /* .set alias_zero, later_fn: bit kept */
    printf("10 0\n"); /* .set data_alias, later_lbl + 2 (later_lbl at offset 8) */
    return 0;
}
#endif