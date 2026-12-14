# TCC_IR_SAVE merges two same-named block-scope statics into one object

**Status:** open · **Severity:** correctness (debug tool: the saved IR file means another program) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_tir_save`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`tcc_ir_tir_save()` declares each symbol in the saved file under its source name. Two distinct
block-scope statics named `c` become `static int c;` twice, which C accepts as one object (a
tentative definition repeated). No warning is printed and `unsupported` is not counted, so the
file loads back silently as a different program.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int two(int k) { int r = 0; { static int c; c += k; r += c; } { static int c; c += 10 * k; r += c; } return r; }
int main(void) { printf("%d\n", two(1)); printf("%d\n", two(2)); return 0; }
```
`TCC_IR_SAVE=dir armv8m-tcc -O0 -c` writes `dir/two.c` beginning `static int c; static int c;`
and both pairs of operands read `*sym(c)` (kept as `out/s_dupstatic/two.c`).
Judged program `out/dupstatic.c`: the saved text in the `__TINYC__` branch, the original C for the
hosts (the attribute spelled `PASTE(tcc_, ir)` so that the judge runs it rather than taking its
IR-only mode).

| | output |
|---|---|
| hosts (original C) | `11` `33` |
| tcc -O0 on the saved file | `12` `46` |

`scripts/tir_roundtrip.py -O 0,2` reports `two` as `differs`. With initializers
(`static int c = 1;` / `= 100;`) the saved file is rejected instead: `redefinition of 'c'`
(Sonnet's run, not repeated).

## Root cause
Pass: none (the IR writer). `source/ir/tir.c`: `tir_write_decls` (874; the declaration loop
913-955) and `tir_sym_name` (254-259) name a non-anonymous symbol by `get_tok_str(s->v)`;
`tcc_ir_tir_save` (1015; symbol collection 1022-1041) collects symbols by `Sym *` identity and
never checks for equal names.
Missing condition: two different symbols in `w.syms` must be written under different names.

## Regression lock
none

## Likely fix
Give later duplicates a unique name (with an `__asm__` label if the symbol is external), or count
them in `w.unsupported` so the writer warns.

**Fix complexity:** M
