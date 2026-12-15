# `.size name, N` before `name:` is defined is refused: "label not found"

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-15 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GAS accepts `.size sym, expr` for a symbol defined later in the file (it creates the symbol). tcc's `.size` looks the
label up and errors when it is not defined yet, although it then ignores the size anyway.

## Reproducer
`out/size2.c` (the integrated assembler: every -O level):
```c
#include <stdio.h>
__asm__(".data\n.size qq, 4\nqq: .long 3\n.globl qq\n.text\n");
extern int qq;
int main(void) { printf("%d\n", qq); return 0; }
```
| build | output |
|---|---|
| gcc -m32, clang -m32 (GNU as / LLVM MC) | `3` |
| arm-none-eabi-gcc -c | assembles |
| tcc -O0 / -O1 / -O2 / -Os | `size2.c:6: error: label not found: qq` |

## Root cause
Pass: none (integrated assembler).
`source/frontend/tccasm.c:asm_parse_directive`, case `TOK_ASMDIR_size` (lines 1915-1932): `asm_label_find(tok)`
returning NULL is a hard `tcc_error("label not found: ...")` (line 1923); the size is then ignored with a warning.
Missing condition: `.size` of a not-yet-defined symbol is valid (a forward reference).

## Regression lock
none

## Likely fix
Do not require the label: drop the error (or create the symbol as an undefined asm label with `asm_label_find` /
`asm_new_label` semantics, as `.globl` does) and keep skipping the expression.

**Fix complexity:** S
