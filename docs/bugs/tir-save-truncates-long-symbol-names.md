# TCC_IR_SAVE cuts a symbol name to 63 characters in operands

**Status:** open · **Severity:** correctness (debug tool: the saved IR file reads another object) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_tir_save`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The declaration carries the full name, but an operand's `sym(...)` is formatted into
`char nb[64]`. A name of 64 or more characters is cut to 63; if another symbol is spelled like the
63-character prefix, the file silently uses that one (otherwise it names an undeclared symbol).

## Reproducer
`G` stands for 63 letters `g` (`out/c.c` has the C spelled out):
```c
#include <stdio.h>
int G = 1;
int Gx = 2;
__attribute__((noinline)) int rd(void) { return Gx + 10 * G; }
int main(void) { printf("%d\n", rd()); return 0; }
```
`TCC_IR_SAVE=dir armv8m-tcc -O0 -c` writes `dir/rd.c`: both declarations are whole, both operands
read `*sym(G)` (kept as `out/s_longname/rd.c`). Judged program `out/longname.c` (saved text in the
`__TINYC__` branch, the original C for the hosts):

| | output |
|---|---|
| hosts (original C) | `12` |
| tcc -O0 on the saved file | `11` |

`scripts/tir_roundtrip.py -O 0,2` reports `rd` as `differs`.

## Root cause
Pass: none (the IR writer). `source/ir/tir.c`: `tir_write_op` (`char nb[64]` at 348, used at 439)
and `tir_write_written` (`char nb[64]` at 834, used at 840) pass a 64-byte buffer to
`tir_sym_name` (254), whose `snprintf` (258) truncates without a check. `tcc_ir_tir_save` writes
the operands at 1178 and 1183.
Missing condition: a name written as an operand must be the whole name of the symbol.

## Regression lock
none

## Likely fix
Print `get_tok_str(s->v, NULL)` directly for named symbols instead of copying it into a fixed
buffer (or size the buffer from the name).

**Fix complexity:** S
