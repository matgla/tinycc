# The value of a bit-field, struct or `_Complex` assignment is re-read from the destination

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `vstore_value_1`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

**Fix complexity:** M

## Summary

For a bit-field (not volatile), a struct and a `_Complex`, the destination lvalue stands in for the value of the assignment. A
call later in the same expression that writes the destination changes that value.

Note on the standard: the store and the call are indeterminately sequenced (C11 6.5.2.2p10), so the program has no
undefined behaviour. C11 6.5.16p3 gives the assignment "the value of the left operand after the assignment", and its
footnote lets an implementation read the object to get it. A read delayed past the call might be defended with that
footnote; gcc and clang (and tcc for a global scalar, `(g = n) + f()`) give the stored value.

Missing condition: nothing may write the destination between the store and the use of the assignment's value;
otherwise the value must be the stored one, not the destination lvalue.

## Reproducer

`out/asg_lval.c`:

```c
#include <stdio.h>
struct B { int f : 5; int g : 7; };
struct S { int x, y; };
static struct B gb; static struct S gs, gt;
__attribute__((noinline)) static int bb(void) { gb.f = 7; return 100; }
__attribute__((noinline)) static int bs(void) { gs.x = 7; return 100; }
__attribute__((noinline)) static int t1(int n) { return (gb.f = n) + bb(); }
__attribute__((noinline)) static int t2(int n) { gt.x = n; return (gs = gt).x + bs(); }
int main(void)
{
  printf("%d\n", t1(1));
  printf("%d\n", t2(1));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang | `101` / `101` |
| tcc -O0, -O1, -O2, -Os | `107` / `107` |

Judge verdict `o0`; every level run on QEMU through `tcc_run`.

`out/v_casg.c`, the `_Complex` forms: `__real__ (gz = c) + bz()` with `bz` writing `__real__ gz = 7` and returning 100, for
a global `_Complex int`, a global `_Complex float`, a local `_Complex int` written through a pointer, and a constant
source (`gz = 1 + 2i`). Hosts `101` four times, tcc `107` four times at every level (judge `o0`).

## Root cause

Pass: none (front end). `source/frontend/gen/store/vstore.c`, `vstore_value_1`: bit-field, line 1507
(`vdup(), vtop[-1] = vtop[-2];`, only the volatile case at 1499-1503 keeps the source); struct, the copy paths leave the
destination lvalue as the result (`vtop--` with "vtop = dst (kept as result lvalue)", and after the memmove call). The complex paths do the same (line 784, and 419 for
a constant stored into a local).

## Regression lock

None.

## Likely fix

When the assignment's value is used (not a discarded statement), keep the converted source for a bit-field, as the
volatile path does, and copy a struct or complex result to a temporary, or do so only when a call follows in the expression.
