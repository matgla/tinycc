# An "m" input naming an always_inline parameter with a constant argument becomes an immediate: valid asm refused at -O1 up

**Status:** open · **Severity:** correctness (valid program refused at -O1+) · **Found:** 2026-12-14 (Sonnet review of `asm_instr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In an always_inline function called with a constant argument, tcc replaces an inline-asm input operand naming the
parameter by the constant (`maybe_substitute_inline_const_arg`). It does so for a memory operand too: `"m"(v)` becomes
the constant, the template prints an immediate where an address belongs, and the assembler stops with
`bad expression syntax [#]`. -O0 does not inline and is right.

(The other half of the Sonnet draft, an asm output `"=r"(v)` not counted as a write of the parameter, out/wr1.c and
out/c2.c, is the known second way of `inline-body-writes-ident-misses-parenthesised-write.md`.)

## Reproducer
`out/rdm.c` (also the `rd(5)` line of `out/c.c`); ARM asm, output stated:
```c
#include <stdio.h>
static inline __attribute__((always_inline)) int rd(int v)
{
  int r;
  __asm__("ldr %0, %1" : "=r"(r) : "m"(v));
  return r;
}
int main(void)
{
  printf("%d\n", rd(5));
  return 0;
}
```

| | output |
|---|---|
| stated; arm-none-eabi-gcc 15.2 -O1 compiles it | `5` |
| tcc -O0 | `5` |
| tcc -O1, -O2, -Os | `rdm.c:13: error: bad expression syntax [#]` |

Judge verdict `hit` (compile error at -O1/-O2/-Os); -O0 rerun with `tcc_run`, `5`; -O1 compile rerun, same error.

## Root cause
Pass: none (front end, always_inline constant-argument map).
source/frontend/tccasm.c `parse_asm_operands`, line 2959: every input operand goes through
`maybe_substitute_inline_const_arg` (2906-2921), which replaces a `VT_LOCAL|VT_LVAL` value matching a recorded
parameter by the constant SValue, before the constraint is looked at. For a memory constraint the operand must stay
an lvalue with an address (asm_instr 3257-3273 then marks it addrtaken), and a constant has none.

Missing condition: an operand with a memory constraint (`m`, `Q`, `o`, `V`) is never replaced by the constant argument.

## Regression lock
none

## Likely fix
In `parse_asm_operands`, read the constraint first and skip `maybe_substitute_inline_const_arg` when it contains a
memory constraint letter.

**Fix complexity:** S
