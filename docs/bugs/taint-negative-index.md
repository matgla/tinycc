# -Wtainted-format misses taint stored through a pointer moved back by a variable index

**Status:** open · **Severity:** correctness (false negative of -Wtainted-format) · **Found:** 2026-12-09 (Sonnet review of `tl_add`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`tl_add` records "a variable index added" as `lb = 1`, meaning "somewhere from l.off on". A variable index may be
negative, so the pointer can reach bytes below l.off inside the same object. A tainted store through it is kept as a
fill from l.off on, and a later read of the earlier bytes does not see it: the warning is lost at every level.

## Reproducer
out/neg1.c (out/neg2.c adds a second store `q[1] = 0`; out/ctl3.c writes `p + (i - 8)` with i = 0: both missed too):

```c
// diag: -Wtainted-format
#include <stdio.h>
__attribute__((tainted_result)) __attribute__((noinline)) const char *user_name(void) { return "x%s"; }
__attribute__((noinline)) void f(int i)
{
  char buf[16] = "okay";
  char *p = buf + 8;
  char *q = p + i;
  q[0] = user_name()[0];
  printf(buf); // expect-warning: untrusted
}
int main(void) { f(-8); return 0; }
```

The program is valid: q = buf + 0, so buf[0] holds a tainted byte when printf reads buf.

| compiler | line 10 diagnostic |
|---|---|
| expected (stated) | warning: the format of 'printf' comes from untrusted input |
| tcc -O0 / -O1 / -O2 / -Os | none |

Controls: out/ctl1.c (`p = buf`, i = 0) warns at every level. out/ctl2.c is neg1.c with `q = p - i` and f(8) (same
address): it warns at every level, because tl_add's sub path (line 1197) makes the offset unknown.

## Root cause
Pass: none (the -Wtainted-format IR analysis, source/ir/taint.c, runs the same at every level).

source/ir/taint.c:1199, `tl_add`: for a non-constant index added (not subtracted) it sets `l.lb = 1` and keeps
`l.off` (8). `mem_write` (line 1365) then records the store as an LK_FILL at offset 8, and `mem_read` of buf at
offset 0 (lines 1339-1340) only takes fills with `x->l.off <= l.off`, so the tainted byte is not seen. The ctl2.c
contrast (sub path, line 1197, `l.off = TF_OFF_ANY`: warns) against neg1.c (add path, line 1199: no warning) shows
the add path is the difference; the fill/read details are read from the source.

Missing condition: a variable index added to a location must make the offset unknown (TF_OFF_ANY) unless the index
is known to be non-negative; `lb` is only right for an unsigned index.

## Regression lock
none

## Likely fix
In tl_add, set `l.off = TF_OFF_ANY` for a variable index (keep `lb = 1` only when the index operand is unsigned /
known non-negative), as the sub path already does.

**Fix complexity:** S
