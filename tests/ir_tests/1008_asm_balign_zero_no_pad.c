#include <stdio.h>
#include <string.h>

/* docs/bugs/asm-balign-zero-crashes-compiler.md: GAS treats `.balign 0` as
 * no alignment; tcc's asm_parse_directive let n = 0 through the power-of-two
 * check (0 & -1 == 0), computed offset = (ind + n - 1) & -n = 0 and
 * size = -ind, and handed the negative size to section_ptr_add/memset, which
 * segfaulted the compiler. */

/* the report's reproducer, unchanged: prints 11 22 33. The unfixed compiler
 * crashes on the `.balign 0` at section offset 8. */
__asm__(".data\n"
        ".global tab_a\n"
        "tab_a:\n"
        ".long 11\n"
        ".long 22\n"
        ".balign 0\n"
        ".long 33\n"
        ".text\n");
extern int tab_a[];

/* the same zero alignment at an odd offset, in every spelling: `.balign 0`,
 * `.balign 0, v` with a fill value, ARM's `.align 0` (2^0 = 1) and
 * `.p2align 0`. None may insert a byte, so the byte and the four longs stay
 * back to back. (`.align 0` / `.p2align 0` mean no padding on x86 too, so
 * the host gcc writes the same .expect.) */
__asm__(".data\n"
        ".global tab_zero\n"
        "tab_zero:\n"
        ".byte 7\n"
        ".balign 0\n"
        ".long 11\n"
        ".balign 0, 0xEE\n"
        ".long 22\n"
        ".align 0\n"
        ".long 33\n"
        ".p2align 0\n"
        ".long 44\n"
        ".text\n");
extern unsigned char tab_zero[];

/* neighbouring case the fix must keep: a non-zero `.balign` still pads. The
 * leading `.balign 4` puts tab_pad at a 4-aligned offset, so the byte leaves
 * the offset at 1 within it and `.balign 4` must insert 3 zero bytes before
 * the long, which then sits at tab_pad + 4. */
__asm__(".data\n"
        ".balign 4\n"
        ".global tab_pad\n"
        "tab_pad:\n"
        ".byte 9\n"
        ".balign 4\n"
        "pad_at:\n"
        ".long 55\n"
        ".text\n");
extern unsigned char tab_pad[];
extern char pad_at[];

static int rd4(const unsigned char *p)
{
    int v;
    memcpy(&v, p, 4);
    return v;
}

int main(void)
{
    printf("%d %d %d\n", tab_a[0], tab_a[1], tab_a[2]);
    printf("%d %d %d %d\n", tab_zero[0], rd4(tab_zero + 1),
           rd4(tab_zero + 5), rd4(tab_zero + 9));
    {
        int i, ok = 1;
        for (i = 1; i < 4; ++i)
            if (tab_pad[i] != 0)
                ok = 0;
        printf("%d %d\n", ok, rd4(tab_pad + 4));
        printf("%d\n", pad_at - (char *)tab_pad);
    }
    return 0;
}