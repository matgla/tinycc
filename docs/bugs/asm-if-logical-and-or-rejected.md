# Assembler expressions refuse `&&` and `||`: `.if (1 == 1) && (2 == 2)` is "end of line expected"

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-15 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GAS expressions have the logical operators `&&` and `||` (lowest precedence, result 1/0); `.if a && b` is common
in hand-written assembly. tcc's assembler expression parser stops at `&&`/`||`, and the directive then reports
"end of line expected". The same for `.long 1 && 2` and `.if 1 || 0`.

## Reproducer
`out/ifand.c` (the integrated assembler: every -O level):
```c
#include <stdio.h>
__asm__(".data\n.globl ia\nia:\n"
        ".if (1 == 1) && (2 == 2)\n.long 1\n.else\n.long 2\n.endif\n.text\n");
extern int ia;
int main(void) { printf("%d\n", ia); return 0; }
```
| build | output |
|---|---|
| gcc -m32, clang -m32 (GNU as / LLVM MC) | `1` |
| arm-none-eabi-gcc -c | assembles |
| tcc -O0 / -O1 / -O2 / -Os | `ifand.c:10: error: end of line expected` |

## Root cause
Pass: none (integrated assembler).
`source/frontend/tccasm.c`: the expression chain `asm_expr` -> `asm_expr_cmp` (lines 741-784) -> `asm_expr_sum` ->
`asm_expr_logic` (645-675, bitwise `& | ^` only) has no level for `TOK_LAND` / `TOK_LOR`; `asm_expr_cmp` breaks out
on them and `asm_parse_directive`'s `.if` case leaves `&&` unread.
Missing condition: `&&` and `||` are binary operators of the assembler expression grammar.

## Regression lock
none

## Likely fix
Add `asm_expr_land` / `asm_expr_lor` levels above `asm_expr_cmp` (both operands absolute, result `!!a && !!b` /
`!!a || !!b`, as GAS gives 1/0 for them), and make `asm_expr` call the top one.

**Fix complexity:** S
