# canonicalize_zig_counter allows a jump from outside to the loop header, which does not pass the counter init

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-14 (Sonnet review of `canonicalize_zig_counter`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

The rewrite deletes the header copy `A = B`, which is right only if `A == B` on every arrival. The jump scan refuses an
outside jump to anywhere in `(h..end]`, but not to `h` itself. A second entry that jumps to the header, after A was
written, used to reload A from B; now it runs with the value written.

## Reproducer

`out/p9.c` (1000 trips, nothing is unrolled; `out/p7.c` is the same with 5 trips):

```c
#include <stdio.h>
__attribute__((noinline)) int f(int n)
{
  int B, A;
  int s = 0, round = 0;
top:
  if (round)
  {
    A = n;
    s = (s % 10000) * 10 + A;
    goto loop;
  }
  s = s + 1;
  B = 0;
loop:
  A = B;
  if (!(A < 1000))
    goto out;
  s = (s % 10000) * 10 + A;
  A = A + 1;
  B = A;
  goto loop;
out:
  if (++round < 2)
    goto top;
  return s;
}
int main(void) { printf("%d\n", f(2)); return 0; }
```

| level | p9.c | p7.c (5 trips) |
|---|---|---|
| clang -O0 with ASan and UBSan, clang -O2, gcc -O2, tcc -O0 | `66792` | `1012342` |
| tcc -O2 | **`56679`** | **`1012342234`** |
| tcc -O1, -Os | as the hosts | as the hosts |

Pass: `ssa:loop_unroll` (no difference with it disabled). In the second round the original reads `A = B = 1000` and
leaves at once; the rewritten loop starts again from `n`.

## Root cause

`source/opt/ssa/loop/loop_unroll.c`, `canonicalize_zig_counter`, line 264: `(i < start || i > end) && t > h && t <= end`.
The test lets `t == h` through. The init search (lines 202-212) only proves that the init reaches the header by falling
through.

Missing condition: **every entry to the header from outside the loop passes through the counter init.**

## Regression lock

None.

## Likely fix

`t >= h` for jumps from outside `[start..end]` at line 264. The same scan sees only `JUMP`/`JUMPIF`; switch tables and
`asm goto` targets need the same refusal (not tested).

**Fix complexity:** S
