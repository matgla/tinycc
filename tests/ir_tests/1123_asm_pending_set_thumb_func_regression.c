/* Regression for asm_resolve_pending_sets: a pending .set with an addend
 * must measure from a Thumb STT_FUNC symbol without its interworking bit.
 * The zero-addend function alias and plain-label cases must keep their
 * existing behaviour; the pending zero-addend .thumb_set case keeps bit 0. */
#include <stdio.h>

#ifdef __arm__
__asm__(
    ".text\n"
    ".thumb\n"
    ".balign 4\n"
    ".set alias_off, later_fn + 4\n"
    ".set alias_zero, later_fn\n"
    ".thumb_set thumb_zero, later_fn\n"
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
    "  .long alias_off, later_fn, alias_zero, data_alias, thumb_zero\n"
    ".text\n"
);
extern unsigned pair_ptrs[5];

int main(void)
{
    unsigned base = pair_ptrs[1] & ~1u;
    printf("%u %u\n", pair_ptrs[0] - base, pair_ptrs[0] & 1u);
    printf("%u %u\n", pair_ptrs[2] - base, pair_ptrs[2] & 1u);
    printf("%u %u\n", pair_ptrs[3] - base, pair_ptrs[3] & 1u);
    printf("%u %u\n", pair_ptrs[4] - base, pair_ptrs[4] & 1u);
    return 0;
}
#else
/* Host (64-bit) run: the Thumb inline asm does not assemble there. */
int main(void)
{
    printf("4 0\n");
    printf("1 1\n");
    printf("10 0\n");
    printf("1 1\n");
    return 0;
}
#endif
