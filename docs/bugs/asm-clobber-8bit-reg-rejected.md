# x86_64 inline asm rejects an 8-bit register clobber ("al", "cl", "dl", "bl", "ah"...)

**Status:** open · **Severity:** rejects valid program (x86_64 inline asm) · **Found:** 2026-12-10 (Sonnet review of `asm_clobber`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC and clang accept `"al"` (and the other legacy byte registers) in an asm clobber list. x86_64-tcc stops with `invalid clobber register 'al'`.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f(int a)
{
    __asm__ volatile("movb $1, %%al" ::: "al");
    return a + 1;
}
int main(void)
{
    printf("%d\n", f(3));
    return 0;
}
```
| build | result |
|---|---|
| gcc -O2, clang -O2 | `4` |
| x86_64-tcc -O0 | `c4.c:4: error: invalid clobber register 'al'` |
| x86_64-tcc -O1 | same error |

Judge verdict `error` (out/c4.c; also out/c1.c and out/c3.c, which clobber `al` next to other registers). The other byte registers take the same path (by reading: no branch maps TOK_ASM_al..TOK_ASM_bh).

## Root cause
source/backend/arch/x86_64/x86_64-asm.c: asm_clobber, lines 1964-1974. Only the eax..edi, ax..di, rax..rdi token ranges and r8-r15 names are mapped. TOK_ASM_al..TOK_ASM_bh (i386-tok.h 81-88: al cl dl bl ah ch dh bh) fall through: asm_parse_numeric_reg returns < 0 for them and tcc_error at 1973 fires.

Pass: none (inline-asm front end of the x86_64 backend).

Missing condition: a token in the byte-register range (al, cl, dl, bl, ah, ch, dh, bh) must map to register number (tok - TOK_ASM_al) & 3 (the parent of the high-byte forms).

## Regression lock
none

## Likely fix
Add a branch before the `asm_parse_numeric_reg` call: `else if (reg >= TOK_ASM_al && reg <= TOK_ASM_bh) reg = (reg - TOK_ASM_al) & 3;`, (token order checked: i386-tok.h 81-88 is al, cl, dl, bl, ah, ch, dh, bh, so `& 3` maps ah..bh to their parents).

**Fix complexity:** S
