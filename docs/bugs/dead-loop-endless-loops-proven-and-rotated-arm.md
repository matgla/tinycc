# Endless loops are deleted in two more places of ssa:dead_loop and by useless_function_body

**Status:** open (partial fix 2026-12-24: A already hangs on HEAD and B now requires `step == 1` in `dead_loop.c:1333`; C remains open — needs a frontend mark for `while (1)`/`goto` loops and a C11 6.8.5p6 design decision) · **Severity:** correctness (a program that must hang goes on) · **Found:** 2026-12-03 (attack on ssa:dead_loop) · **Reported by:** claude-opus-5-5

## Summary

[dead-loop-guarded-endless-loop.md](dead-loop-guarded-endless-loop.md) covers the guarded arm and calls the rotated arm safe. It is not, and neither is the proven arm. C17 6.8.5p6 allows
to assume that a loop ends only for an iteration statement whose controlling expression is not constant: not for `while (1)` and not for a loop made of `goto`.

## Reproducer

Use a time limit. The second line must never be printed.

```c
/* A: the proven arm, -O2 and -Os */
#include <stdio.h>
__attribute__((noinline)) int f(unsigned x)
{
  unsigned b = 0xfffffffeu - ((x ^ x) & 3), i = 0xfffffff0u;
  int a = 5;
  while (1) { if (i >= b) break; a = 9; i = i + 4; }
  return a;
}
int main(void) { printf("%d\n", f(3)); return 0; }                 /* prints nothing */
```

```c
/* B: the rotated arm, -O2 and -Os */
#include <stdio.h>
int out;
__attribute__((noinline)) int f(unsigned n)
{
  int a = 3; unsigned i = 0;
  if (0 < n) { L: a = 7; i += 4; if (i < n) goto L; }
  out = n;
  return a;
}
int main(void) { printf("%d\n", f(8)); printf("%d\n", f(0xfffffffeu)); return 0; }
```

```c
/* C: useless_function_body, -O1, -O2 and -Os */
#include <stdio.h>
__attribute__((noinline)) int f(unsigned n)
{ unsigned i = 0; while (1) { i += 4; if (i < n) continue; break; } return 5; }
int main(void) { printf("%d\n", f(8)); printf("%d\n", f(0xfffffffeu)); return 0; }
```

A hangs at -O0 and -O1 and prints **`9`** at -O2 and -Os. B prints `7` and hangs at -O0 and -O1, **`7 7`** at -O2 and -Os. C prints `5` and hangs at -O0, **`5 5`** at -O1,
-O2 and -Os. gcc -O2 hangs for all three. A and B are right with `TCC_DISABLE_PASS=ssa:dead_loop`; C has no knob, the loop stays when gdb makes `tcc_ir_opt_useless_function_body` return 0.

## Root cause

- A: `source/opt/ssa/loop/dead_loop.c`, `analyze_loop_entry` (411-422): `proven_runs` says that the loop starts, nothing says that it ends.
- B: `dl_cond_terminates` (1009) accepts TOK_ULT up and TOK_UGT down for every step. With a step above 1 an unsigned counter jumps over the limit and wraps: 0xfffffffc, 0, 4, ...
- C: `source/opt/flat/dce/body_essential.c`, `ir_opt_backward_jump_has_cond_exit` (422-467): any loop with an updated counter and a conditional exit counts as finite. The comments
  cite C11 6.8.5p6; its exception for constant controlling expressions is not there.

Missing condition: **the counter cannot jump over the limit, or the source lets us assume that the loop ends**.

## Regression lock

`tests/unit/arm/armv8m/test_opt_dce.c` and `test_opt_dce_cleanup.c` test `useless_function_body`; not read for this shape.

## Likely fix

For A and B as in the guarded report: step 1, or a constant limit for which the wrap is excluded. This loses `for (unsigned i = 0; i < n; i += 4)` unless the frontend marks loops
with a constant condition or a backward `goto`. C is a decision: the assumption is made on purpose, and the same mark would make it right.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: Needs a step-1 or constant-limit condition in dl_cond_terminates (dead_loop.c), a termination condition for the proven arm in analyze_loop_entry, and a frontend mark for while(1) and goto loops that body_essential.c also reads; a design decision about C11 6.8.5p6.)
