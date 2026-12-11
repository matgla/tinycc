# A `_Complex` read counts only its real half: frame_colour shares the live imaginary part with another local

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review of frame_precise_lifetimes) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

The frame liveness records a read of a `_Complex float` as 4 bytes, not 8. `frame_precise_lifetimes` then lets a store
of `__real__ z` alone kill `z`, so `__imag__ z`, carried around the loop, is dead to the colouring and another local
gets its bytes.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) void sink(float _Complex z) { printf("%d %d\n", (int)__real__ z, (int)__imag__ z); }
__attribute__((noinline)) void f(int n, int a, int b)
{
  float _Complex z;
  __imag__ z = (float)b;
  for (int i = 0; i < n; i++)
  {
    __real__ z = (float)(a + i);
    sink(z);
    {
      int t[2];
      t[0] = i * 100 + a;
      t[1] = i * 1000 + b;
      printf("%d\n", t[i & 1]);
    }
  }
}
int main(void) { f(4, 3, 7); return 0; }
```

| level | output |
|---|---|
| gcc, clang, tcc -O0 | `3 7 / 3 / 4 7 / 1007 / 5 7 / 203 / 6 7 / 3007` |
| tcc -O1, -O2, -Os | `3 7 / 3 / 4 0 / 1007 / 5 0 / 203 / 6 0 / 3007` |

With `TCC_DISABLE_PASS=frame_colour` -O1 and -O2 print the host output. Program: `out/c1.c` (judge `hit`).

## Root cause

Pass `frame_colour` (frame relayout). `source/ir/frame.c: frame_btype_width` (line 1375) returns the width of the base
type and ignores `is_complex`. `frame_ev_operand` records that as the width of the USE, and
`frame_precise_lifetimes` builds `rmask` from it (lines 1527-1533). (The chain from the width to the kill is by
reading; the disabling run shows the colouring is the culprit.) The store to `__real__ z` then covers
`rmask` (lines 1572-1575) and kills the object.

Missing condition: the width of a USE is at least the number of bytes the instruction reads, which is twice the base
width for a complex operand.

## Regression lock

None.

## Likely fix

In `frame_btype_width`, double the width when `op.is_complex`. The same function gives the width of WRITE events, where
the real width is also the right one if a complex store writes both halves through that one operand; if that is not
certain, double only for USE events. Check the other users of the width (word copies, `frame_obj_live`).

**Fix complexity:** S
