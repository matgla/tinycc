# ssa:ptr_store_dse drops a store that an indexed store with a memory index may cover

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (card of `tcc_ir_ssa_opt_ptr_store_dse`) · **Reported by:** zai-individual-coding-plan/GLM-5.4

## Summary

The list of pending stores is emptied by every instruction that reads memory, except a `STORE`/`STORE_INDEXED`.
An indexed store whose **index is read from memory** (`q[*r] = 99`, `P1 <-- #99 STORE_INDEXED T1***DEREF***`)
reads `*r` and writes `q[*r]`, and it does not empty the list: a pending store through another root stays, and
the next store through that root is taken to cover it. But `q[*r]` may be the very byte the pending store wrote.

Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) void f(int *p, int *q, int *r) {
  p[0] = 1;
  q[*r] = 99;
  p[0] = 2;
}
int main(void) {
  int a[4] = {0, 0, 0, 0};
  int b[4] = {10, 20, 30, 40};
  f(a, b, a);
  printf("%d %d %d\n", a[0], b[0], b[1]);
  return 0;
}
```

`*r` is `a[0]`, which the first store set to 1, so `q[1] = 99`: `2 10 99` at -O0, in clang -O0 with the sanitizers
and in gcc -O0. `2 99 20` at -O1, -O2 and -Os: the first store is gone, `*r` is 0, `b[0] = 99`.

```
=== AFTER ssa:bitop_const_fold ===
0000: T0 <-- P0 [ASSIGN]
0001: T0***DEREF*** <-- #1 [STORE]
0002: T1 <-- P2 [ASSIGN]
0003: P1 <-- #99 STORE_INDEXED T1***DEREF***
0004: T2 <-- P0 [ASSIGN]
0005: T2***DEREF*** <-- #2 [STORE]
=== AFTER ssa:ptr_store_dse ===
0001: NOP
```

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. Right with `TCC_DISABLE_PASS=ssa:ptr_store_dse`
at -O2. `TCC_IR_EXEC=200 ./armv8m-tcc -ccompat -w -O2 -c t.c` reports `after ssa:ptr_store_dse: input 39
[pointers may be equal]: writes address 0x4c644c4, which the program never does`; `TCC_IR_EXEC=1` is silent.

## Root cause

`source/opt/ssa/memory/ptr_store_dse.c`, `tcc_ir_ssa_opt_ptr_store_dse`: the branch at 190 takes every
`STORE`/`STORE_INDEXED` and ends with `continue` (223) without reaching the lvalue test at 233-234, which is the
one that sees a memory read in `src1`/`src2`. `psd_store_range` (108) refuses such a store as a *candidate*
(`tcc_ir_op_src2_is_lval`), and the refusal must also empty the list, because the store reads memory.

The same hole for a `STORE` whose **value** is read from memory is closed at 196 (`src.is_lval`).

Missing condition: **a store that reads memory (its index, or anything else) also empties the list**.

## Regression lock

None.

## Likely fix

In `psd_store_range`, or at its call site: when the store is a `STORE_INDEXED` whose `src2` is an lvalue, set
`np = 0` and `continue`. More generally, at 196 add `tcc_ir_op_src2_is_lval(ir, q)`. Test: the program above at
-O1, and its form with a `LOAD` of the index into a temp between the stores (which is right today, the LOAD
empties the list).

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: In tcc_ir_ssa_opt_ptr_store_dse (ptr_store_dse.c) a STORE_INDEXED whose src2 is an lvalue must empty the pending-store list, like the src.is_lval test at line 196.)
