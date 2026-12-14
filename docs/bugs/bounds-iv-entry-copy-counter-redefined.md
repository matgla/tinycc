# `ssa:bounds_iv` uses a counter's old value as its loop-entry guard after the counter is incremented

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (targeted review of `biv_loop`) · **Reported by:** Kimi K3.1 Pro (found), Claude Opus 5.5 (judged `hit` 2026-12-04, irexec ssa:bounds_iv)

## Summary

An entry guard such as `if (i++ < n)` compares the old value of `i`, but the loop starts with the incremented value. `biv_loop` follows the guard's temporary back to `i` without checking for the intervening increment, incorrectly concludes that current `i < n`, and deletes the loop's opposite compare. This affects `-O1`, `-O2`, and `-Os`.

## Reproducer

`-O1`, `-O2`, `-Os` wrong; `-O0` and the hosts right.

```c
#include <stdio.h>

__attribute__((noinline)) static unsigned f(unsigned n)
{
  unsigned i = 0, s = 0;
  if (i++ < n)
    do {
      if (i < n)
        s += 7;
      else
        s += 100;
      i++;
    } while (i < n);
  return s;
}

int main(void)
{
  printf("%u\n", f(0));
  printf("%u\n", f(1));
  printf("%u\n", f(2));
  printf("%u\n", f(3));
  return 0;
}
```

With the hosts (clang with ASan/UBSan, clang `-O2`, gcc `-O2`) and TinyCC `-O0`, the output is:

```
0
100
7
14
```

At TinyCC `-O1`, `-O2`, and `-Os`, the output is:

```
0
7
7
14
```

Before `ssa:bounds_iv`, the relevant IR is:

```
0002: T0 <-- V0 [ASSIGN]
0003: V0 <-- T0 ADD #1
0004: CMP T0,P0
0005: JMP to 15 if ">=U"
0006: CMP V0,P0
0007: JMP to 10 if ">=U"
```

The pass NOPs instructions 6 and 7. For `n == 1`, the entry guard compares old `i == 0`, while the deleted loop compare must test current `i == 1`.

## Root cause

`source/opt/flat/loop/bounds_iv.c:biv_loop`, lines 394-396, accepts the entry guard through `biv_cmp_of`. That helper uses `biv_through_copy` (lines 152-166) to treat `T0` as `V0`, but neither the helper nor this caller checks whether `V0` is redefined between the copy and the compare. The in-loop uses are protected by the single-definition and increment-position checks; the pre-loop guard is not.

Missing condition: when an entry guard reads `V` through a copy, `V` must have no definition between that copy and the guard compare.

## Regression lock

None.

## Likely fix

For the entry-guard case, require the CMP to read `V` directly rather than through `biv_through_copy`, or reject it if `biv_count_defs` finds a definition of `V` after any copied temporary's defining instruction and before the guard CMP. Keep copy following for the in-loop compares, where the existing one-definition/position proof makes it valid.

**Fix complexity:** S
