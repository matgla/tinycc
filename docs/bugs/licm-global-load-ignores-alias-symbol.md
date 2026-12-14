# licm hoists a global's load out of a loop that stores to it under another name

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `tcc_ir_hoist_invariant_global_loads`) · **Reported by:** claude-sonnet-5-5

## Summary

Two symbols that name one object (`__attribute__((alias))`, or an `__asm__` label) are taken for two objects.

## Reproducer

```c
#include <stdio.h>
int g = 7;
extern int h __attribute__((alias("g")));
__attribute__((noinline)) int f(int n) { int s = 0, i = 0; do { s += g; h = s; i++; } while (i < n); return s; }
int main(void) { printf("%d\n", f(3)); return 0; }
```

clang with sanitizers and tcc -O0 print `28`; tcc -O1, -O2 and -Os print `21`. The same with `extern int h __asm__("g");`.
Right with `TCC_DISABLE_PASS=licm_global_load` at -O2.
`TCC_IR_EXEC=200` (alias form): `f: after ssa:licm: input 2: returns 0xfffffffa, was 0xfffffff8`.

## Root cause

`source/opt/flat/loop/licm.c`, `tcc_ir_hoist_invariant_global_loads` (402): `glh_note_write` records the stored `Sym *`, and `glh_writes_sym` (467) compares pointers.

Missing condition: **no write in the loop goes to another name of the loaded object**.

The same gap in other passes: [iglh-ignores-alias-symbol.md](iglh-ignores-alias-symbol.md),
[global-sl-fwd-ignores-alias-symbol.md](global-sl-fwd-ignores-alias-symbol.md).

## Regression lock

None.

## Likely fix

One shared "may be the same object" test for these passes, on the resolved section and value, not `Sym *`.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: Needs a shared may-alias-same-object test on resolved section and value for glh_writes_sym in licm.c and the two sibling passes (iglh, global_sl_fwd), replacing Sym* pointer compares.)
