# ssa:dead_loop deletes a loop that never ends: `while (1) { if (i == n) break; i += 2; }`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (second reading of the card of `rewrite_loop_exit_phis_guarded`) · **Reported by:** claude-opus-5-5

## Summary

The guarded arm deletes a counting loop without asking whether the counter reaches the limit. With an unsigned counter wrapping is
defined, and a loop whose controlling expression is constant (`while (1)`, `for (;;)`) may not be assumed to terminate (C17 6.8.5p6).
The program goes on where it must hang. -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(unsigned n)
{
  int a = 5;
  unsigned i = 0;
  while (1) { if (i == n) break; a = 9; i = i + 2u; }
  return a;
}
int main(void)
{
  printf("%d %d\n", f(0), f(4));       /* 5 9 */
  printf("%d\n", f(3));                /* never printed */
  return 0;
}
```

`5 9` and then nothing at -O0, -O1 and in gcc -O0/-O2 and clang -O0; at -O2 and -Os it prints **`9`** too and exits. The same with
`if (i >= 0xffffffffu) break; i += 2u;` and with `if (i <= 0u) break; i -= 2u;` from 5.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O2"`. Use a time limit. Right with `TCC_DISABLE_PASS=ssa:dead_loop`. `TCC_IR_EXEC` says nothing: it has no
event to compare in a run that does not end.

## Root cause

`source/opt/ssa/loop/dead_loop.c`, `rewrite_loop_exit_phis_guarded`. `analyze_loop_entry` (371-408) demands a constant step > 0, any
step, and any exit condition; the direction is used for `proven_runs` only.

Missing condition: **the loop ends for every value of the limit**. The rotated arm asks (`dl_cond_terminates`, 1009).

## Regression lock

None.

## Likely fix

`while (i != n)` and `for (; i < n; )` may be assumed to end, but the IR no longer says which loop was written how. So demand an exit
condition that the counter cannot jump over: as in `dl_cond_terminates`, plus `==` with step 1.
For an unsigned `<` or `>` with a step above 1 the wrap has to be excluded too.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: analyze_loop_entry (opt/ssa/loop/dead_loop.c) must demand an exit condition the counter cannot skip, reusing dl_cond_terminates plus == with step 1.)
