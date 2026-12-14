# `(x = n) + f()` reads `x` after `f` has changed it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `vstore_value_1`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

**Fix complexity:** S

## Summary

The value of an assignment to a local is left on the vstack as the local's own vreg. If a call later in the same
expression writes the local through a pointer, the "assigned value" is read after that write. gcc and clang use the stored value.

Note on the standard: the store and the call are indeterminately sequenced (C11 6.5.2.2p10), so the program has no
undefined behaviour. C11 6.5.16p3 gives the assignment "the value of the left operand after the assignment", and its
footnote lets an implementation read the object to get it. A read delayed past the call might be defended with that
footnote; gcc and clang (and tcc for a global scalar, `(g = n) + f()`) give the stored value.

See also assign-value-rereads-bitfield-or-struct.md (the destination lvalue as the result, other lines).
Related to the open `defer-return-assignment-value-reads-variable-after-defers.md` (same vstore lines, `return` with a
defer). This path has no defer, so a fix in `defer_settle_return_value` alone does not cover it.

Missing condition: the value of an assignment to a local must be a value of its own, not the destination's vreg, when
the local can be written before the value is used.

## Reproducer

`out/asg_local.c`:

```c
#include <stdio.h>
static int *gp;
static long long *gq;
__attribute__((noinline)) static int bp(void) { *gp = 7; return 100; }
__attribute__((noinline)) static int bq(void) { *gq = 7; return 100; }
__attribute__((noinline)) static void show(int a, int b) { printf("%d %d\n", a, b); }
__attribute__((noinline)) static int t3(int n) { int x = 0; gp = &x; return (x = n) + bp(); }
__attribute__((noinline)) static void t4(int n) { int x = 0; gp = &x; show((x = n), bp()); }
__attribute__((noinline)) static long long t6(int n) { long long x = 0; gq = &x; long long r = (x = n) + (long long)bq(); return r; }
int main(void)
{
  printf("%d\n", t3(1));
  t4(1);
  printf("%lld\n", t6(1));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang | `101` / `1 100` / `101` |
| tcc -O0, -O1, -O2, -Os | `107` / `7 100` / `107` |

Judge verdict `o0`; every level run on QEMU through `tcc_run`. The same store inside an inlined function
(`static inline int sl(int *p, int n) { return *p = n; }`, `out/v_inl.c`) gives the right `101` at every level.

## Root cause

Pass: none (front end). `source/frontend/gen/store/vstore.c`, `vstore_value_1`, lines 1735-1736 (64-bit) and 1820-1821
(single word): after `TCCIR_OP_ASSIGN`, `vtop->vr = vtop[-1].vr; vtop->r = 0;`.

## Regression lock

None.

## Likely fix

Keep the source value as the result (copy it to a temporary if it is itself a variable's vreg, applying a pending
char/short cast), or copy the destination to a temporary when its address is taken.
