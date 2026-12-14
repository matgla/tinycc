# dead_vla_struct treats an integer computed from the VLA address as a VLA pointer and deletes a store to a global

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review of `analyze_dead_vla`) · **Reported by:** Sonnet 5.5 (Claude Code)

## Summary
`AND`, `SUB`, `OR`, `XOR` propagate taint. The result of `(uintptr_t)a & 3` is an integer; adding it to `&g` gives an address of `g`, which is still tainted, so the store to `g` is deleted.

## Reproducer
Program: `out/w1.c`
```c
#include <stdio.h>
#include <stdint.h>
struct S { int p, q; };
struct S g[4];
__attribute__((noinline)) void f(int n) {
  signed char a[n];
  signed char *b = (signed char *)g;
  *(int *)(b + ((uintptr_t)a & 3) + 4) = 5;
}
int main(void){ f(4); printf("%d\n", g[0].q); return 0; }
```
-O0, clang, gcc: `5`. -O1, -O2, -Os: `0`.

Pass `dead_vla_struct`; with `TCC_DISABLE_PASS=dead_vla_struct` the difference is gone.

## Root cause
`source/opt/flat/dce/dead_vla.c`, `analyze_dead_vla`, lines 221-232 with `op_is_address_propagator` (lines 19-34): the operation is tested, not whether the result still points into the VLA.
IR: `T1 <-- StackLoc[-8] AND #3` / `T2 <-- GlobalSym ADD T1` / `T2 <-- #5 STORE_INDEXED #4`; all deleted.

Missing condition: a tainted value may only be used as a store base if it is the VLA address plus an offset, not an integer derived from it added to another address.

## Regression lock
none

## Likely fix
Propagate only through ASSIGN/LEA, `ptr + untainted` and `ptr - untainted`, and require the other ADD operand to be a constant or a value that is not an address; return 0 for AND/OR/XOR and for a tainted subtrahend. Telling an index from a base in `x + ptr` needs care, hence M.

**Fix complexity:** M
