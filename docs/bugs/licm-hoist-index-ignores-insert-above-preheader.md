# ssa:licm hoists the wrong instruction when the preheader lies between two blocks of the loop

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of licm_run, program out/sh6.c, out/sh7.c) · **Reported by:** claude-sonnet-5-5

## Summary
`licm_run` reads the instruction to hoist at `ii + body_shift`, where `body_shift` only counts
earlier hoists whose insert point was at or before the instruction. When the preheader sits in
the middle of the code, between loop blocks (a loop written with `goto`, or laid out so by an
earlier pass), a hoist from a block ABOVE the preheader shifts every later loop instruction by one
but leaves `body_shift` at 0. The next hoist, from a block BELOW the preheader, then picks the
instruction one place before the invariant one (`is_invariant[ii]` was tested for the real
`ii`). That instruction is cloned into the preheader and NOP'd without ever being proved invariant.
Here it is a read of a stack slot that the loop writes.

## Reproducer
`-O1`, `-O2`, `-Os` (not `-O0`), `-fno-pic -mno-sb-relative-got`:

```c
#include <stdio.h>
__attribute__((noinline)) void touch(int *p) { p[1] += 0; }
__attribute__((noinline)) int f(int n, int k)
{
  int a[2] = {0, 0};
  int s = 0, i;
  touch(a);
  goto pre;
head:
  if (i >= n) goto done;
  { int t = k * 3; s += t; s += t; }
  goto body;
pre:
  i = 0;
  goto head;
body:
  {
    int q = a[0] + 1;
    int u = k * 5;
    s += u; s += u;
    s += q; s += q;
    a[0] = i;
  }
  i++;
  goto head;
done:
  return s + a[0];
}
int main(void)
{
  printf("%d\n", f(10, 3));
  printf("%d\n", f(0, 3));
  printf("%d\n", f(3, -3));
  return 0;
}
```

Expected `581 / 0 / -134`, got `509 / 0 / -136` at -O1, -O2, -Os; `-O0` agrees with the hosts.
A second program with a struct member instead of an array element: `out/sh7.c` (354 vs 294).

IR before `ssa:licm` (loop = 6..12 and 15..25, preheader = 13..14, insert_pos 14):
```
0009: V2 <-- P1 MUL #3          invariant, in a block above the preheader: hoisted first
0015: V3 <-- StackLoc[-12] ADD #1   reads the slot the loop stores to (0022)
0016: V4 <-- P1 MUL #5          invariant (marked), the instruction licm means to take
```
After: `V2` and `V3 <-- StackLoc[-12] ADD #1` are both in the preheader (14, 15), 17 is a NOP; `V4 <-- P1 MUL #5`
stays in the loop. The slot read now happens once.

## Root cause
source/opt/flat/loop/licm.c, `licm_run`, the hoist loop (lines 2954-3076): `adj_ii = ii + body_shift`
(2957) and the update `if (adj_insert <= adj_ii) body_shift++` (3059-3061). An insertion at
`adj_insert > adj_ii` also moves every later instruction, but is not counted. The cloned `q` is
read from the stale position (2962); the only test on `ii` itself is `is_invariant[ii]` (2960).
The gates after it test `q` (speculatable, dest def count, in-loop sources hoisted) but not that `q` is
itself marked invariant. A source with no vreg (`StackLoc[..]`) passes `src_unhoisted` (3016).

Missing condition: the position a hoist reads from is the position of the instruction `is_invariant[ii]` was computed for,
after all earlier insertions, whether they were above or below it.

## Regression lock
none.

## Likely fix
Every insertion lands at `insert_pos + k`, so an instruction with original index `ii >= insert_pos` has moved by
`total_hoisted_here` (plus the MLA-split insertions), one with `ii < insert_pos` by nothing. Use
`adj_ii = ii + (ii >= insert_pos ? total_hoisted_here : 0)` in both hoist loops instead of `body_shift`, and skip when
the instruction at `adj_ii` is not the one `is_invariant[ii]` was computed for (compare `orig_index`).

**Fix complexity:** S
