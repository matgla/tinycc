# `.org new-lc, fill` is refused

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The optional fill byte of `.org` is not parsed.

## Reproducer
`out/j.c`:

```c
// expect: 255
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global tab\n"
        "tab:\n"
        ".org 4, 0xff\n"
        ".text\n");
extern unsigned char tab[];
int main(void)
{
  printf("%d\n", tab[3]);
  return 0;
}
```

GNU as accepts it (expected `255`). tcc: `error: end of line expected`; judge: `error`.

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`asm_parse_directive`, `case TOK_ASMDIR_org`: sets `v = 0` and jumps to `zero_pad` without looking for `,`.

Missing condition: `.org` takes an optional fill value.

## Regression lock
none

## Likely fix
Parse `, expr` into `v` before `goto zero_pad`.

**Fix complexity:** S
