# ssa:loop_unroll replaces a loop and loses the path that skips it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (card of `try_eliminate_loop_symbolic`) · **Reported by:** claude-opus-5-5

## Summary

`try_eliminate_loop_symbolic` turns the zero-trip test and the loop into `s = n > 0 ? n * step : 0` and deletes the test's branch
and the init of `s`. It assumes that the skipping path goes to the loop's exit, finds `s == 0` there, and that no other path reads
the init. Wrong code at -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
#define N __attribute__((noinline))
/* the skipping path goes elsewhere */
N int a(int n) { int s = 0, i = 0; if (i < n) { do { s += 3; i++; } while (i < n); return s + 1; } return s + 200; }
/* s is zeroed after the test: the skipping path has 7 */
N int b(int n) { int s = 7, i = 0; if (i < n) { s = 0; do { s += 3; i++; } while (i < n); } return s; }
/* a branch between the init and the test still needs s = 0 */
N int c(int c, int n, int k) { int s = 0, i = 0; if (c) goto out; for (; i < n; i++) s += 3; out: return s * k + c + n; }
int main(void) { printf("%d %d  %d %d  %d\n", a(5), a(-5), b(5), b(-5), c(1, 7, 10)); return 0; }
```

`16 200  15 7  8` at -O0, -O1 and in clang. At -O2 and -Os **`16 1  15 0`** and for the last one a value that is whatever was in the register.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O2"`. clang with `-fsanitize=undefined,address` is silent and
prints the -O0 values. Right with `TCC_DISABLE_PASS=ssa:loop_unroll`; `TCC_IR_EXEC=200` names that pass.

## Root cause

`source/opt/flat/loop/loop_eliminate.c`, `try_eliminate_loop_symbolic`:

- `a`: 152-153 ask only that the guard's target lies behind the loop, not that it is the exit.
- `b`: 216-218 delete the init of the accumulator wherever it stands, also between the guard and the loop.
- `c`: the same lines, and 203 for the counter: no test that the only way on from the init is the guard.

Missing condition: **on every path that leaves between the init and the loop, the program after it sees the same `s`**.

## Regression lock

None.

## Likely fix

As in [the compare report](loop-elim-symbolic-compare-too-early.md): keep the guard and the inits, put only `s = n * step` into the
body. Then all three paths stay as they were.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: try_eliminate_loop_symbolic (opt/flat/loop/loop_eliminate.c) must keep the guard, the counter init and the accumulator init and emit only s = n*step inside the body, which rewrites its select-path layout rather than adding a check.)
