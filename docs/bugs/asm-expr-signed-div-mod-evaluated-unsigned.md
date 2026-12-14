# Assembler expressions `/` and `%` divide a negative operand as unsigned (GAS: signed)

**Status:** open · **Severity:** correctness (wrong data, assembler, every level) · **Found:** 2026-12-09 (Sonnet review of `asm_expr_prod`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`ExprValue.v` is `uint64_t`. `asm_expr_prod` applies `/` and `%` to it directly, so a negative left operand is divided
as a huge unsigned number. GAS evaluates `/` and `%` signed (truncating). `asm_expr_cmp` already casts to `int64_t`;
`asm_expr_prod` does not. (`>>` is not affected: GAS shifts right logically on its 64-bit value too, and tcc matches it.)

## Reproducer
`out/t1.c` (stated output, checked against arm-none-eabi-as 2.47):
```c
#include <stdio.h>
__asm__(".data\n.balign 4\n.globl tv\ntv:\n"
 ".word (-7)/2\n.word (-7)%2\n.word (-8)>>33\n.word (-7)<2\n.word 1<<3\n");
extern int tv[5];
int main(void){ for (int i=0;i<5;i++) printf("%d\n", tv[i]); return 0; }
```

| build | output |
|---|---|
| arm-none-eabi-as (the same directives assembled, words read back) | `-3` / `-1` / `2147483647` / `-1` / `8` |
| tcc -O0, -O1 | `-4` / `1` / `2147483647` / `-1` / `8` |

Judge verdict `o0`; -O1 was run on QEMU (`tcc_run`) with the same output (the assembler does not depend on -O).

## Root cause
Pass: none (assembler front end).
`source/frontend/tccasm.c: asm_expr_prod`, line 352 (`pe->v /= e2.v`) and line 357 (`pe->v %= e2.v`).
Missing condition: `/` and `%` must operate on `(int64_t)pe->v` and `(int64_t)e2.v`, as GAS does.
Aside (not shown by a program): a shift count outside 0..63 at lines 360 and 364 is undefined behaviour in tcc itself.

## Regression lock
none

## Likely fix
`pe->v = (int64_t)pe->v / (int64_t)e2.v` and the same for `%`, with a guard for INT64_MIN / -1; leave `>>` logical.

**Fix complexity:** S
