# memmove_to_indexed_stores drops a memcpy call whose result is the base of a store

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review) · **Reported by:** claude-sonnet-5-5

## Summary
`tcc_ir_opt_memmove_to_indexed_stores` folds `memcpy(&d, &t, 8)` into stores to `d` when
nothing reads the call's return value. The reader scan looks only at the src1/src2 operands.
A store through the returned pointer has the pointer in its DEST operand, so it is not seen;
the call is deleted and the store then uses an undefined register.

## Reproducer
Program: out/e1.c (and out/g1.c with `((int *)memcpy(...))[1] = 77;`), -O1 up.
```c
#include <stdio.h>
#include <string.h>
struct S { int a, b; };
__attribute__((noinline)) int f(int x, int y) {
  struct S t, d;
  t.a = x; t.b = y;
  *(int *)memcpy(&d, &t, 8) = 77;
  return d.a * 100 + d.b;
}
int main(void) { printf("%d\n", f(5, 9)); return 0; }
```
Output: -O0 and hosts `7709`; tcc -O1, -O2, -Os `509`. g1.c: want `577`, got `509`.
Pass `memmove_to_indexed_stores` (TCC_DISABLE_PASS=memmove_to_indexed_stores fixes it).

## Root cause
source/opt/flat/memory/memmove_to_indexed_stores.c: tcc_ir_opt_memmove_to_indexed_stores,
lines 233-251 (the `has_reader` scan of a FUNCCALLVAL result). Missing condition: no instruction
may use the call's destination vreg in its DEST operand as an address (STORE / STORE_INDEXED
with `***DEREF***` dest, or any dest operand with that vreg that is not a definition).

## Regression lock
none

## Likely fix
In the scan also test `has_dest` operands: `irop_has_vreg(dest) && irop_get_vreg(dest) == ret_vr
&& !irop_dest_defines_vreg(dest)` counts as a reader (cf. line 301).

**Fix complexity:** S
