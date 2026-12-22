#include <stdio.h>

/* A new section opened by `.section .text.NAME` with no flags argument got
 * `sh_flags = SHF_ALLOC` only, so `.balign` in it padded with 0x0000
 * (`movs r0, r0`, which sets N and Z from r0) instead of nop (0xbf00), and
 * flags living across the directive were lost. GAS gives a `.text` /
 * `.text.*` name the default flags `ax`. */

#ifdef __arm__
__asm__(".section .text.myfn\n"
        ".globl is5\n.type is5, %function\n.thumb_func\n"
        "is5:\n cmp r0, #5\n .balign 4\n beq 1f\n movs r0, #0\n bx lr\n"
        "1: movs r0, #1\n bx lr\n"
        /* neighbouring case: explicit flags "ax" — already executable, the
         * padding is nop, so the comparison flags survive */
        ".section .text.explicit, \"ax\"\n"
        ".globl is5_ax\n.type is5_ax, %function\n.thumb_func\n"
        "is5_ax:\n cmp r0, #5\n .balign 4\n beq 1f\n movs r0, #0\n bx lr\n"
        "1: movs r0, #1\n bx lr\n"
        /* neighbouring case: explicit flags "a" (no x) — must stay
         * non-executable: the padding is zero, the flags are lost and both
         * calls return 0 */
        ".section .text.noexec, \"a\"\n"
        ".globl is5_noexec\n.type is5_noexec, %function\n.thumb_func\n"
        "is5_noexec:\n cmp r0, #5\n .balign 4\n beq 1f\n movs r0, #0\n bx lr\n"
        "1: movs r0, #1\n bx lr\n"
        /* .pushsection shares the parsing: no flags, a .text.* name */
        ".pushsection .text.pushed\n"
        ".globl is5_push\n.type is5_push, %function\n.thumb_func\n"
        "is5_push:\n cmp r0, #5\n .balign 4\n beq 1f\n movs r0, #0\n bx lr\n"
        "1: movs r0, #1\n bx lr\n"
        ".popsection\n"
        /* neighbouring case: the exact `.text` name already has executable
         * defaults; keep that spelling covered too */
        ".section .text\n"
        ".globl is5_text\n.type is5_text, %function\n.thumb_func\n"
        "is5_text:\n cmp r0, #5\n .balign 4\n beq 1f\n movs r0, #0\n bx lr\n"
        "1: movs r0, #1\n bx lr\n");
#else
/* host gcc: the expected results, so the .expect is the fixed behaviour */
int is5(int v) { return v == 5; }
int is5_ax(int v) { return v == 5; }
int is5_push(int v) { return v == 5; }
int is5_text(int v) { return v == 5; }
int is5_noexec(int v) { (void)v; return 0; }
#endif

int main(void)
{
    printf("%d %d\n", is5(5), is5(6));
    printf("%d %d\n", is5_ax(5), is5_ax(6));
    printf("%d %d\n", is5_push(5), is5_push(6));
    printf("%d %d\n", is5_text(5), is5_text(6));
    printf("%d %d\n", is5_noexec(5), is5_noexec(6));
    return 0;
}
