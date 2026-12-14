# `.type f, #function` is refused: "end of line expected"

**Status:** open · **Severity:** rejects valid program · **Found:** 2026-12-13 (review of `asm_parse_directive`) · **Reported by:** claude-opus-5-5 (program, verification)

## Summary
GNU as takes the symbol type with a `#`, `@`, `%` or quoted prefix. tcc accepts `@`, `%`, a string or the bare word,
not `#`. `#function` is the spelling of older ARM assembler sources.

## Reproducer
`out/v_typehash.c`:
```c
// expect: 7
#include <stdio.h>
int seven_v(void);
__asm__(".text\n"
        ".balign 4\n"
        ".global seven_v\n"
        ".type seven_v, #function\n"
        "seven_v:\n"
        " movs r0, #7\n"
        " bx lr\n");
int main(void)
{
  printf("%d\n", seven_v());
  return 0;
}
```

| | result |
|---|---|
| expected (GNU as accepts the text) | `7` |
| tcc, every level (the assembler does not depend on it) | `error: end of line expected` |

Judge verdict: `error`. With `%function` in place of `#function` the program builds.

## Root cause
Pass: none (integrated assembler). `source/frontend/tccasm.c:asm_parse_directive`, `case TOK_ASMDIR_type`, line 1092:
`if (tok == '@' || tok == '%') next();`. A `#` becomes the type name itself (its change is ignored) and `function` is
left on the line.

Missing condition: `#` is a type prefix too.

## Regression lock
none

## Likely fix
Add `tok == '#'` to the test at line 1092.

**Fix complexity:** S
