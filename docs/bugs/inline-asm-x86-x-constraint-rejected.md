# x86_64 inline asm rejects the SSE register constraint `x`

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `ssa_fold_nonneg_fcmp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

x86_64-tcc stops with `error: unknown constraint 'x'` on a GNU C asm operand with the constraint `x` (any SSE
register), which gcc and clang accept on x86_64. Every level, -O0 included. Target: x86_64.

## Reproducer

```c
#include <stdio.h>
int main(void) {
  double a = 1.5, b = 2.25, r;
  __asm__("movapd %1, %0\n\taddsd %2, %0" : "=&x"(r) : "x"(a), "x"(b));
  printf("%g\n", r);
  return 0;
}
```

| compiler | result |
|---|---|
| gcc -O0 / -O2, clang -O2 (x86_64) | `3.75` |
| x86_64-tcc -ccompat -O0 / -O1 / -O2 / -Os | `x.c:4: error: unknown constraint 'x'` |

The pack's program `out/b.c` (`"=&x"(d) : "x"(x*x+1.0)`) fails the same way.

## Root cause

Pass: none (front end / x86_64 inline asm backend).

`source/backend/arch/x86_64/x86_64-asm.c:1257`: `constraint_priority` has no `case 'x'` and errors out; the solver
`asm_compute_constraints` (1326, register cases at 1431-1483) only allocates the integer registers (`asm_any_regs`,
`NB_ASM_REGS`) and the x87 stack (`t`/`u`), so there is no xmm register class to give the operand. xmm registers
appear only as clobbers, which are accepted and ignored (1953-1954, "the IR keeps no value in an xmm register across an
asm").

Missing condition: an operand constrained `x` gets a free xmm register (loaded from / stored to the operand's value by
asm_gen_code), as gcc does.

## Regression lock

None.

## Likely fix

Add `x` (priority like `r`) to `constraint_priority`, and an xmm class to `asm_compute_constraints` that picks a free
xmm0-15 not clobbered; load inputs with movsd/movss (by operand type) and store outputs the same way in
`asm_gen_code`, and let `%N` print `%xmmK`. Not verified.

**Fix complexity:** M
