# ir_gen_mla_fusion hoists the sum out of a loop: a join between the MUL and the ADD is not looked at

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `ir_gen_mla_fusion`, judge verdict "hit") · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

`mla_fusion` (-O2, -Os) requires only that no JUMP/JUMPIF lies between the MUL and the ADD. A jump *target* between them
(the head of a do-while or `goto` loop) is not looked at, so the ADD may run many times per MUL. The fused MLA is
executed once, at the MUL, before the loop; the ADD, which wrote its destination on each trip, is deleted. If anything else changes the destination in the loop, the next trip
sees that value and not `t + n`. Not in docs/bugs/README.md.

## Reproducer

`/home/mateusz/.cache/tinycc-review/son55/gens_fusion__ir_gen_mla_fusion/`b3_loop_join.c`

```c
#include <stdio.h>
__attribute__((noinline)) int f(int a, int b, int n, int k) {
  int t = a * b;
  int r, i = 0, s = 0;
  do {
    r = t + n;
    s += r ^ i;
    r = i * 5;
    i++;
  } while (i < k);
  return r + s;
}
int main(void) {
  printf("%d\n", f(3, 4, 5, 4));
  printf("%d\n", f(-9, 11, 3, 2));
  return 0;
}
```

| level | output |
|---|---|
| clang -fsanitize=address,undefined, clang -O2, gcc -O2, tcc -O0, tcc -O1 | `85` `-186` |
| tcc -O2, tcc -Os | `49` `-90` |

IR after the generator (`compact_nops_pre_slfwd`):

```
0000: V1 <-- P0 MLA P1 + P2        ; was V1 <-- P0 MUL P1 ... V1 <-- V1(t) ADD P2 inside the loop
0001: V2 <-- #0 [ASSIGN]
0002: V3 <-- #0 [ASSIGN]
0003: T0 <-- V1 XOR V2             ; loop head, jump target
...
0005: V1 <-- V2 MUL #5             ; r = i*5, clobbers V1
0009: JMP to 3  if "<S"
```

## Root cause

`source/opt/flat/fusion/gens_fusion.c: ir_gen_mla_fusion`, line 286 `ir_xform_same_block(ir, mul_idx, i)`. In
`opt/util/xform.c: ir_xform_same_block` the hazards `IR_HZ_JOIN | IR_HZ_JOIN_END` are removed from the mask on purpose
(`IR_LEGACY_GAP_HZ`): a jump target strictly between the instructions, or the ADD itself being a jump target, is accepted.
The `q->is_jump_target` test at line 308 only guards an lvalue accumulator, which was refused earlier.

Missing condition: no jump target in `(mul_idx, i]`, so that the ADD runs exactly once after each run of the MUL.

## Regression lock

none

## Likely fix

In `ir_gen_mla_fusion` call `ir_range_safe(ir, mul_idx, i, IR_HZ_JOIN | IR_HZ_JOIN_END | <the branch bits>)` or check `is_jump_target` for k in `(mul_idx, i]` before line 345.

**Fix complexity:** S
