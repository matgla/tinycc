# ssa:loop_unroll counts one trip too few when the exit test comes before the increment

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (card of `try_eliminate_loop_symbolic`) · **Reported by:** claude-opus-5-5

## Summary

`s += 3; if (i >= n) break; i++;` adds n + 1 times; the closed form is `n * 3`. Wrong code at -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(int n)
{
  int s = 0, i = 0;
  if (i < n)
    for (;;) { s += 3; if (i >= n) break; i++; }
  return s;
}
int main(void) { printf("%d %d\n", f(5), f(-5)); return 0; }
```

`18 0` at -O0, -O1 and in clang, **`15 0`** at -O2 and -Os.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O2"`. clang with `-fsanitize=undefined,address` is silent and
prints the -O0 values. Right with `TCC_DISABLE_PASS=ssa:loop_unroll`; `TCC_IR_EXEC=200` names that pass.

## Root cause

`source/opt/flat/loop/loop_eliminate.c`, `try_eliminate_loop_symbolic`: `find_loop_exit_condition_op` gives the test and the
condition, but nothing compares `cmp_idx` with the counter's `def_idx` or with the accumulator's. The formula is right for a test
before all updates (top-tested) or after all of them (rotated, behind the guard), not for one in the middle.

Missing condition: **at the exit test, the number of updates of the accumulator is the value of the counter**.

## Regression lock

None.

## Likely fix

Accept only: the test before every IV update of the body, or after every one. `try_eliminate_loop` shares the body check and has no
such test either: look at it in the same fix.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: try_eliminate_loop_symbolic in opt/flat/loop/loop_eliminate.c only needs to compare cmp_idx with the IV and accumulator def_idx positions and refuse a test between updates.)
