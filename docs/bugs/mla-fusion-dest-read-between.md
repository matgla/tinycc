# ir_gen_mla_fusion writes the ADD's destination at the MUL: a read of the old value in between sees the new one

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `ir_gen_mla_fusion`, judge verdict "hit") · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

`mla_fusion` (-O2, -Os) puts the MLA at the MUL's position with `final_dest = add_dest`. If `add_dest` (a VAR vreg, or
for the 64-bit form the accumulator slot itself) is read by an instruction between the MUL and the ADD, that read now
gets the sum instead of the old value. Nothing checks reads or writes of the destination in the range. Not in
docs/bugs/README.md.

## Reproducer

`/home/mateusz/.cache/tinycc-review/son55/gens_fusion__ir_gen_mla_fusion/`b2_dest_read_between.c`

```c
#include <stdio.h>
__attribute__((noinline)) int g(int a, int b, int k, int seed) {
  int r = seed * 3 + 1;
  int x;
  r = a * b + (x = r, k);
  x = x + 1;
  return r * 100 + x;
}
int main(void) {
  printf("%d\n", g(-9, 11, 100, -3));
  printf("%d\n", g(5, 6, 7, 8));
  return 0;
}
```

| level | output |
|---|---|
| clang -fsanitize=address,undefined, clang -O2, gcc -O2, tcc -O0, tcc -O1 | `93` `3726` |
| tcc -O2, tcc -Os | `102` `3738` |

IR before (`compact_nops_pre_jthread`, `g`): 

```
0002: T1 <-- P0 MUL P1
0003: V1 <-- V0 [LOAD]        ; x = r  (old r)
0004: V0 <-- T1 ADD P2        ; r = a*b + k
0005: V1 <-- V1 ADD #1
```
after: `0002: V0 <-- P0 MLA P1 + P2` then `0003: V1 <-- V0 [LOAD]`: x copies the new r.

64-bit form, `b2b_long_dest_read_between.c`: `acc = (long long)e1(a) * e2(b) + (x = acc, acc);` becomes
`P0 <-- T0 MLA T4 + P0` (SMLAL, accumulates in place) above `V0 <-- P0 [LOAD]` (x = acc): want `448174610596 -308306`, tcc -O2/-Os `464232814128 -411068`.

## Root cause

`source/opt/flat/fusion/gens_fusion.c: ir_gen_mla_fusion`, lines 311-357: `final_dest` is written into the MUL's operand block
(`tcc_ir_pool_add(ir, final_dest)`, line 352) and `mul_q->op = TCCIR_OP_MLA` (line 345), so the destination is
defined at `mul_idx`. Lines 286 (`ir_xform_same_block`) and 297-309 look at control flow, the accumulator and its memory, never at
`add_dest`, nor, for the long form, at the accumulator slot that `store_idx` stores to.

Missing condition: no instruction in `(mul_idx, i)` may read or write the vreg of `add_dest` (for `long_mla`: of `final_dest`/the accumulator pair), because the MLA defines it early.

## Regression lock

none

## Likely fix

Before line 345, scan `k` in `(mul_idx, i)` (and up to `store_idx` for the long form): skip NOPs; return 0 if any operand (src1, src2, dest, the MLA accum slot, asm operands) names `irop_get_vreg(final_dest)`.

**Fix complexity:** S
