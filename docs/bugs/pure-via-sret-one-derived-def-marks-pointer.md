# pure_via_sret treats a pointer as the result buffer if any one of its definitions is

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_analyze_pure_via_sret`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)


## Summary

A pointer that holds the result buffer's address on one path and another address on a different path counts as
sret-derived. Stores through it are then not side effects, the function is marked `pure_via_sret`, and a call with an
unused result is deleted.

## Reproducer

```c
#include <stdio.h>
struct R { int a[16]; };
int g[8];
__attribute__((noinline)) struct R mk(int x) {
  struct R r;
  for (int i = 0; i < 16; i++) r.a[i] = x + i;
  return r;
}
__attribute__((noinline)) struct R f(int *q, int n) {
  struct R r = mk(1);
  int *p = &r.a[0];
  for (int i = 0; i < n; i++) { *p = 5; p = q + i; }
  return r;
}
int main(void) { struct R r = f(g, 4); printf("%d %d\n", g[0], g[2]); return 0; }
```

`out/philoop.c`. Hosts and tcc -O0: `5 5`. tcc -O1, -O2, -Os: `0 0`; -O1 with `TCC_DISABLE_PASS=gen:dead_sret_call`: `5 5`.

## Root cause

`source/opt/flat/ipa/pure_via_sret.c:tcc_ir_analyze_pure_via_sret`, lines 86-132: the fixpoint is a "may" analysis
(line 100 stops at the first derived definition; no other definition can unmark), but line 155 needs "must".
f's IR has `T6 <-- T9 [ASSIGN]` (T9 = P0) before the loop and `T6 <-- T11 [ASSIGN]` (q + i) inside it.

A second shape, `int *p = q; if (k) p = &r.a[3]; *p = 5;` called with k = 0 (`out/phi2.c`: hosts and -O0 `5`, -O1/-O2/-Os `0`, -O1 with `gen:dead_sret_call` off `5`), shows that counting
the definitions in the final IR is not enough: `ra:fwd_diamond` has removed `T5 <-- T7`
(seen in `-dump-ir-passes=ra:fwd_diamond`; the analysis runs after it, from `run_post_alloc_passes`, `backend/generators/regalloc.c:1216`) (the q path) before this
analysis runs, leaving `T5 <-- T8` (P0 + 12) as the only visible definition of T5.

Missing condition: every value that can reach the stored-through pointer is an address inside the result buffer.

## Regression lock

None.

## Likely fix

Require all definitions to be derived (start optimistic and unmark on any other definition), and run the analysis
on IR where every definition is still present (before register-allocation copy removal), or refuse a vreg whose
register is shared with a removed copy.

**Fix complexity:** M
