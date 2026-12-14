# stackoff_indexed_base_cse reuses a prologue TEMP that a STORE-form definition redefines

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (random pointer-to-local programs, while reviewing fp_build) · **Reported by:** claude-sonnet-5-5

## Summary
`tcc_ir_opt_stackoff_indexed_base_cse` (ssa:stackoff_indexed_base_cse, -O2/-Os only) replaces a raw `Addr[StackLoc[A]]` base of a LOAD_INDEXED/STORE_INDEXED by an existing prologue TEMP that holds the same address. It accepts the TEMP when it has exactly one definition, but `sib_find_prologue_addr_temp` does not count a `[STORE]` whose destination is the TEMP by name (`T4 <-- Addr[StackLoc[B]] [STORE]`, the form `V <-- x [STORE]` that ptr_local_fwd leaves for `*pp = B` with `pp = &p`), so a TEMP that is redefined to another address looks single-def and the indexed store goes through the wrong object.

## Reproducer
```c
#include <stdio.h>
void (*volatile wr)(int *, int);
static void wr0(int *p, int v) { *p = v; }
__attribute__((noinline)) int f(int a, int b)
{
  int A[4] = {0, 0, 0, 0}, B[4] = {0, 0, 0, 0};
  int *p = A;
  int **pp = &p;
  *pp = B;
  A[a & 3] = a + b;
  wr(p, 7);
  return A[0] + B[0];
}
int main(void)
{
  wr = wr0;
  for (int i = 0; i < 4; i++)
    printf("%d\n", f(i * 4, 5));
  return 0;
}
```
(file: ~/.cache/tinycc-review/batch2/fp_build/out/r1.c)
- clang/gcc -O2, tcc -O0, -O1: 12 16 20 24
- tcc -O2, -Os: 7 7 7 7 (A[a&3] = a+b is written through p's new value, or lost)

Switching off ptr_local_fwd or const_var_prop (they create the shape) or ssa:stackoff_indexed_base_cse makes it correct. IR before the pass: `T4 <-- Addr[StackLoc[-20]] [ASSIGN]; T4 <-- Addr[StackLoc[-40]] [STORE]; Addr[StackLoc[-20]] <-- T1 STORE_INDEXED T0`; after it: `T4 <-- T1 STORE_INDEXED T0`.

## Root cause
source/opt/flat/fusion/stackoff_addr_cse.c, sib_find_prologue_addr_temp, the def count (lines 213-224): `if (dq->op == TCCIR_OP_STORE || ...) continue;` skips every STORE, including a STORE whose dest is a non-lval vreg, which defines it. Missing condition: a STORE (or STORE_INDEXED/POSTINC?) only skips when its dest is an lvalue (a write through the pointer); the next line, `tcc_ir_op_dest_is_lval`, already does that, so the op test is the wrong one (irop_dest_defines_vreg is the right test, as in fp_defines).

## Regression lock
none.

## Likely fix
Drop the op-based `continue`; count the instruction when `irop_dest_defines_vreg(dest)` and the vreg matches.

**Fix complexity:** S
