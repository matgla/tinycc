# `ssa:decrement_to_carry` misses a counter read reachable only from the zero-trip guard and rewrites without a fixup

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (targeted CFG audit) · **Reported by:** Kimi K3.1 Pro (found), Claude Opus 5.5 (judged)

## Summary

`dtc_audit_counter` seeds its post-loop CFG walk only with successors of blocks in the loop. The zero-trip guard is outside those blocks, so a distinct guard target is not audited. If the latch's descendants do not read the counter but the guard target does, the pass reports no live counter and inserts no fixup; the transformed guard then subtracts the step before the zero-trip read.

## Reproducer

`-O1`, `-O2`, `-Os` wrong; `-O0` and the hosts right. Judged `hit` against `dtc_audit_counter` (2026-12-04); the IR interpreter names `ssa:decrement_to_carry`.

```c
#include <stdio.h>

__attribute__((noinline)) unsigned f(unsigned n)
{
  unsigned r = 0;
  if (n < 4)
    goto zero;
body:
  r += 3;
  n -= 4;
  if (n >= 4)
    goto body;
  return r;
zero:
  return n + r;
}

int main(void)
{
  printf("%u\n", f(3));
  printf("%u\n", f(10));
  return 0;
}
```

Output from clang with ASan and UBSan, clang `-O2`, gcc `-O2`, and TCC `-O0`:

```
3
6
```

Wrong output at TCC `-O1`, `-O2`, and `-Os`:

```
4294967295
6
```

The judge verdict was `hit`. The IR after `ssa:decrement_to_carry` changes the guard from `CMP P0,#4; JUMPIF zero` to `CMP P0,#4; P0 <-- P0 SUB #4; JUMPIF zero`, with no corresponding `ADD #4` on the zero-trip edge.

## Root cause

`source/opt/flat/loop/decrement_carry.c:dtc_audit_counter`, lines 154-168: only edges from `member` blocks create `after`/`root` entries. The guard is a non-member, so its distinct target is absent. Lines 237-250 therefore find no live read, and `dtc_try_region` lines 437-440 skip the `single_exit` requirement and rewrites without a fixup.

Missing condition: the zero-trip guard's target must be included as a post-loop liveness root, even when it differs from the latch fallthrough.

## Regression lock

None.

## Likely fix

When the guard target names a valid block, seed that block as an exit root before computing `after` and `killed` (without duplicating a shared latch target). A conservative alternative is to reject a guard target different from the latch fallthrough before performing the rewrite.

**Fix complexity:** S
