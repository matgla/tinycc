# ssa:loop_unroll compares the limit before it has its value (`for (int i = 0; i < n; i++) s += 3;` with a `short n`)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (card of `try_eliminate_loop_symbolic`) · **Reported by:** claude-opus-5-5

## Summary

A loop that only adds a constant, with a limit in a register, becomes `CMP n,#0; s = n * 3; s = n > 0 ? s : 0`. The CMP is
written where the counter was initialised, the rest where the zero-trip test was. What lies between the two is not looked at: it
may define `n`, or overwrite the flags. Wrong code at -O2 and -Os. A `short` or `char` parameter as the limit is enough.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(short n) { int s = 0; for (int i = 0; i < n; i++) s += 3; return s; }
__attribute__((noinline)) int g(int n, int k) { int i = 0; n = n * k + 1; int s = 0; for (; i < n; i++) s += 3; return s; }
__attribute__((noinline)) int h(int n, int c) { int s = 0, i = 0; if (c) goto out; for (; i < n; i++) s += 3; out: return s; }
int main(void) { printf("%d %d  %d %d  %d\n", f(5), f(-5), g(-5, -2), g(5, -2), h(5, 0)); return 0; }
```

`15 0  33 0  15` at -O0, -O1 and in clang, **`0 -15  0 -27  0`** at -O2 and -Os.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O2"`. clang with `-fsanitize=undefined,address` is silent and
prints the -O0 values. Right with `TCC_DISABLE_PASS=ssa:loop_unroll`; `TCC_IR_EXEC=200` names that pass.

## Root cause

`source/opt/flat/loop/loop_eliminate.c`, `try_eliminate_loop_symbolic`, 203-204. `f` after the pass:

```
0001: CMP T0,#0                       the counter's init was here
0002: T0 <-- P0 [LOAD]                the limit, defined one later
0004: V0 <-- T0 MUL #3
0005: V0 <-- V0 SELECT #0 [cond=0x9f]
```

In `h` a `TEST_ZERO P1` and its branch stand between the CMP and the SELECT, which then reads their flags.

Missing conditions: **the limit has its final value at the CMP**, and **nothing between the CMP and the SELECT writes the flags**.

## Regression lock

None.

## Likely fix

Leave the guard, the counter's init and the accumulator's init alone, and write one `s = n * step` into the emptied loop body: it is
reached only when n > 0. That needs no SELECT, and closes [the zero-trip report](loop-elim-symbolic-drops-skip-path.md) too.
Smaller: CMP, MUL and SELECT side by side in the guard's two slots and the first slot of the body.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: try_eliminate_loop_symbolic in opt/flat/loop/loop_eliminate.c must change its rewrite layout (keep guard and inits, place CMP/MUL/SELECT together or write into the emptied body), which affects the code shared with try_eliminate_loop.)
