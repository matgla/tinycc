# pure_via_sret takes a pointer loaded from the result buffer for the buffer itself

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_analyze_pure_via_sret`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)


## Summary

A function that reads a pointer member back from its aggregate result and stores through it is marked `pure_via_sret`.
A call whose result is unused is then deleted, and the store is lost.

## Reproducer

```c
#include <stdio.h>
struct R { int *p; int a[16]; };
int g;
__attribute__((noinline)) struct R mk(int *q) {
  struct R r;
  for (int i = 0; i < 16; i++) r.a[i] = i;
  r.p = q;
  return r;
}
__attribute__((noinline)) struct R f(int *q) {
  struct R r = mk(q);
  *r.p = 5;
  return r;
}
int main(void) { struct R r = f(&g); printf("%d\n", g); return 0; }
```

`out/hit2.c` (same as `out/ctl_off.c`). Hosts and tcc -O0: `5`. tcc -O1, -O2, -Os: `0`; -O1 with
`TCC_DISABLE_PASS=gen:dead_sret_call`: `5`. `out/cplx.c` (`r.p[0][1] = 9` through a pointer array member): want `9`,
-O1/-O2/-Os `0`, -O1 with `gen:dead_sret_call` off `9`.

## Root cause

`source/opt/flat/ipa/pure_via_sret.c:tcc_ir_analyze_pure_via_sret`, lines 113-114. For LOAD/ASSIGN the destination is
marked sret-derived when the source's vreg is, without asking whether the source is a dereference. In f the IR is
`T0 <-- P0***DEREF*** [ASSIGN]; T0***DEREF*** <-- #5 [STORE]`: T0 is the buffer's content, yet line 155 accepts the store.
The call is deleted by `dead_sret_call` (`opt/flat/scalar/call_result.c`); with `TCC_DISABLE_PASS=gen:dead_sret_call`
the IR of main keeps the call.

Missing condition: a value propagates "points into the result buffer" only when it copies the pointer, not when it loads through it.

## Regression lock

None.

## Likely fix

Skip the vreg propagation at line 114 when `src.is_lval` (line 106, the load of the sret slot, stays as is).

**Fix complexity:** S
