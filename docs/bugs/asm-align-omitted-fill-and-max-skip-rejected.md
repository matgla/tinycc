# `.p2align 4,,7` / `.balign 8,,7` / `.balign 8,0,7` are refused

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The alignment directives accept neither an empty fill argument nor the third (max skip) argument. GCC emits `.p2align N,,M` routinely.

## Reproducer
`out/h.c`:

```c
// expect: 5
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global tab\n"
        ".p2align 2,,3\n"
        "tab: .byte 5\n"
        ".text\n");
extern unsigned char tab[];
int main(void)
{
  printf("%d\n", tab[0]);
  return 0;
}
```

GNU as accepts it (expected `5`). tcc: `error: bad expression syntax [,]`; `.balign 8,0,7`: `end of line expected`. Judge: `error`. Related: a bare `.align` (no operand, valid in GNU as) gives `bad expression syntax` too (GNU as aligns `.byte 1` / `.align` / `.byte 2` to 4).

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`asm_parse_directive`, lines 679 and 710-714.

Missing condition: the fill argument may be empty, a third argument limits the padding, and `.align` may have none.

## Regression lock
none

## Likely fix
Parse the optional empty fill and max-skip; skip the padding when it exceeds max-skip.

**Fix complexity:** S
