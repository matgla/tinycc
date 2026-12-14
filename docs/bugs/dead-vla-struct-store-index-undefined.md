# dead_vla_struct deletes the computation of a STORE_INDEXED index derived from the VLA address and keeps the store

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review of `analyze_dead_vla`) · **Reported by:** Sonnet 5.5 (Claude Code)

## Summary
`g[(uintptr_t)a & 3] = 5` stores into a global at an index computed from the VLA address. The index instructions are deleted, the store stays and reads an undefined temp (a write to an arbitrary address).

## Reproducer
Program: `out/u1.c`
```c
#include <stdio.h>
#include <stdint.h>
signed char g[4];
__attribute__((noinline)) void f(int n) {
  int a[n];
  g[(uintptr_t)a & 3] = 5;
}
int main(void){ f(4); printf("%d\n", g[0]); return 0; }
```
-O0, clang, gcc: `5`. -O1, -O2, -Os: `0`.

Program: `out/u2.c`
```c
#include <stdio.h>
int g[4];
__attribute__((noinline)) void f(int n) {
  signed char a[n];
  *(g + ((a + 2) - a)) = 5;
}
int main(void){ f(4); printf("%d\n", g[2]); return 0; }
```
Index `(a + 2) - a`. -O0, clang, gcc: `5`. -O1, -O2, -Os: `0`.

Pass `dead_vla_struct`; with `TCC_DISABLE_PASS=dead_vla_struct` the difference is gone.

## Root cause
`source/opt/flat/dce/dead_vla.c`, `analyze_dead_vla`, lines 194-215: the store branch tests the value (src1) and the base (dest), never src2, and `continue`s before the escape check at line 221. `reads_tainted` set at line 165 is dropped.
IR of u1 after the pass: `GlobalSym <-- #5 STORE_INDEXED T1` with the definition of T1 gone.

Missing condition: a store whose index operand is tainted or reads the slot must keep the VLA.

## Regression lock
none

## Likely fix
In the store branch, return 0 if src2 reads the slot or is a tainted TEMP.

**Fix complexity:** S
