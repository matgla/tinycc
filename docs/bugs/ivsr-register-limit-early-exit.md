# IV strength reduction: a register limit overflows the end pointer when the loop can leave early

Found by the IR interpreter (`docs/ir_checks.md`) on `gcc.c-torture/compile/pr41101.c`. Wrong code at -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int g(const int *p, unsigned n, int v)
{
  int s = 0;
  for (unsigned i = 0; i < n; i++) {
    s += p[i];
    if (s > v)
      break;
  }
  return s;
}
int a[8] = {0, 1, 2, 3, 5, 6, 7, 8};
int main(void) { printf("%d %d %d\n", g(a, 8, 9), g(a, 0x40000000, 9), g(a, -1u, 9)); return 0; }
```

`11 11 11` at -O0, -O1 and in gcc; **`11 0 0`** at -O2. "The caller knows there is a terminator, so the limit is
`SIZE_MAX`" is a common idiom (`strnlen(s, -1)`). pr41101's `bug()` hangs for `N = -1ul`.

## What happens

`try_eliminate_iv_counter` (`source/opt/flat/loop/iv_strength_reduction.c`) replaces `CMP i, n` by `CMP p, end` with
`end = base + (n << k)` in the preheader. The comment before `if (limit_is_reg)` states the assumption:

> Inside the loop the pointer test is safe: the body reads base[i] for every i < R, so base + R*elem is at most one
> past the object.

That is true only when every iteration runs to the end. With a `break` or `return` in the body the program may read
three elements and still pass `n = 0x40000000`: `n * 4` wraps to 0, and the loop ends at once.

## The condition that is missing

One of:

- the loop has a single exit, the limit test (and no call in it may fail to return);
- `n * elem + base` cannot wrap: `ssa:vrp` proves `n <= 0x7fffffff / elem`, or the limit comes from a narrow type.

## Direction

Refuse `limit_is_reg` when an instruction of the loop body other than the two limit tests jumps or returns out of the
loop. Measure: search loops lose the pointer test, sum/copy loops keep it. The constant-limit path has the same
assumption, but `limit_val * elem` is known there; check that it refuses a wrapping product.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: try_eliminate_iv_counter (opt/flat/loop/iv_strength_reduction.c) must refuse a register limit when the loop has an exit other than the limit test; loop_exit_analysis.c already has the exit information.)
