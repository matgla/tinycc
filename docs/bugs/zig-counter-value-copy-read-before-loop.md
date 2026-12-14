# canonicalize_zig_counter loses a value copy's final value when code before the loop reads it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-14 (Sonnet review of `canonicalize_zig_counter`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

The rewrite moves the value steps (`C = A`) behind the exit test, so on the exit path their last write no longer happens.
It refuses only if a step's destination is read *after* the loop in instruction order (`i > end`). Code that runs after
the loop but sits *before* it is not scanned: the top of an enclosing loop, or the target of a backward `goto`. `C` then
holds `n - 1` instead of `n`.

## Reproducer

`out/p5.c` (1000 trips, so nothing is unrolled and only the rewrite acts; `out/p2.c` is the same with 5 trips):

```c
#include <stdio.h>
__attribute__((noinline)) int f(int m)
{
  int B, A, C = 0;
  int s = 0, o;
  for (o = 0; o < m; o++)
  {
    s = s * 31 + C;
    B = 0;
  loop:
    A = B;
    C = A;
    if (!(C < 1000))
      goto out;
    s += A;
    A = A + 1;
    B = A;
    goto loop;
  out:;
  }
  return s;
}
int main(void) { printf("%d\n", f(3)); return 0; }
```

| level | p5.c | p2.c |
|---|---|---|
| clang -O0 with ASan and UBSan, clang -O2, gcc -O2, tcc -O0 | `496035500` | `10090` |
| tcc -O2 | **`496035468`** | **`10058`** |
| tcc -O1, -Os | as the hosts | as the hosts |

Pass: `ssa:loop_unroll` (with `TCC_DISABLE_PASS=ssa:loop_unroll` there is no difference). IR after it: `V4 <-- V1`
(`C = A`) is gone from in front of the test and `CMP V1,#1000` reads A.

## Root cause

`source/opt/ssa/loop/loop_unroll.c`, `canonicalize_zig_counter`, lines 238-242: the liveness test for `same[k]` is
`i > end && insn_mentions_vreg(...)`. Position in the instruction array is not execution order. Lines 297-302 then move
the steps behind the `JUMPIF`.

Missing condition: **no step destination is live on the loop's exit edge, reads placed before the loop included.**

## Regression lock

None.

## Likely fix

For `k >= 1`, refuse on any read of `same[k]` outside `[start..end]`, before the loop as well as after it (or ask CFG
liveness at the exit target). A plain definition before the loop (`C = 0`) need not refuse.

**Fix complexity:** S
