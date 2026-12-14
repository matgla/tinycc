# `.org func + N` places the location one byte too far when `func` is a Thumb function

**Status:** ready to verify · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The Thumb bit of the function symbol is counted as part of the address; the following code or data is at an odd address.

## Reproducer
`out/g.c`:

```c
// expect: 16
#include <stdio.h>
void fun_c(void);
__asm__(".text\n"
        ".thumb\n"
        ".balign 4\n"
        ".global fun_c\n"
        ".type fun_c, %function\n"
        "fun_c:\n"
        " bx lr\n"
        ".org fun_c + 16\n"
        ".global end_c\n"
        "end_c:\n"
        " bx lr\n");
extern char end_c[];
int main(void)
{
  unsigned a = (unsigned)&fun_c & ~1u;
  unsigned b = (unsigned)&end_c[0];
  printf("%u\n", b - a);
  return 0;
}
```

Expected (GNU as: `end_c` = 0x10, `fun_c` = 0) `16`; tcc prints `17`. Judge: `o0`. Verified on QEMU: the same wrong output at -O0, -O1, -O2 and -Os.

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`asm_parse_directive`, `case TOK_ASMDIR_org` (line 927): `n += esym->st_value` uses the raw value. Label arithmetic elsewhere uses `asm_sym_offset`, which strips bit 0.

Missing condition: the offset of a symbol inside its section excludes the Thumb bit.

## Regression lock
none

## Likely fix
`n += asm_sym_offset(esym);` (tccasm.c:317, masks the Thumb bit of an STT_FUNC symbol).

**Fix complexity:** S

## Fix (ready to verify)

- Problem: `asm_parse_directive`, `case TOK_ASMDIR_org` (source/frontend/tccasm.c:1177) added the raw `st_value` of a same-section symbol, which on ARM carries the interworking bit 0 of a Thumb function symbol, so `.org func + N` padded one byte too far and every label after it moved with it.
- Change: `n += asm_sym_offset(esym);` — the same helper the other label-arithmetic sites use, which masks bit 0 of an `STT_FUNC` symbol's value.
- Test: tests/ir_tests/1010_asm_org_thumb_func_symbol.c (fails on the unfixed compiler at -O0, -O1, -O2 and -Os: got `17`, expected `16`; passes at all four on the fixed compiler). It also keeps the neighbouring correct shapes: `.org func + 6` and `.org lbl + 4` on a plain label.
- Code size: finish.py totals -O1 7293692 -> 7293692 (+0), -O2 6218454 -> 6218454 (+0), -Os 6057684 -> 6057684 (+0); no function grew (the 7 "new" functions are the new test).
- Not covered: the sibling with the same raw `st_value` in `set_symbol` (`.set lbl, func + N`, source/frontend/tccasm.c:706) is reported but not fixed here: docs/bugs/asm-set-thumb-function-symbol-off-by-one.md (confirmed with `nm`: `dist` = 0x11 instead of 0x10).
