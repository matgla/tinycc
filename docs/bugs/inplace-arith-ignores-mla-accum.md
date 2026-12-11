# inplace_arith's single-use scan does not see the MLA accumulator: the temporary an MLA still reads loses its definition

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `tcc_ir_opt_store_inplace_arith`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`T <- a OP b; P <- T [STORE]` is rewritten to `P <- a OP b` when T has no other use. The use scan reads only dest,
src1 and src2. The fourth operand of MLA (and of the other `tcc_ir_op_is_mac` ops) is not read, so a T that is also
an accumulator is left undefined.

**Missing condition:** T is not the accumulator of any multiply-accumulate instruction.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int h3(int p, int a, int x, int y)
{
  int r = (p = a << 3) + x * y;
  return r - p;
}
int main(void)
{
  int r = h3(1, 10, -1, 7);
  printf("%d\n", r);
  return 0;
}
```
| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `-7` |
| tcc -O0, -O1 | `-7` |
| tcc -O2, -Os | `-87` |
| tcc -O2, -Os with `TCC_DISABLE_PASS=inplace_arith` | `-7` |

`out/c.c` (nine small functions) fails only in its `h3`, the same function.

IR after the pass (the accumulator T no longer has a definition):
```
P0 <-- P1 SHL #3
V0 <-- P2 MLA P3 + T0
T2 <-- V0 SUB P0
```

## Root cause
Pass: `inplace_arith`.
`source/opt/flat/memory/store_inplace_arith.c: tcc_ir_opt_store_inplace_arith`, the use scan at lines 86-105 reads dest,
src1 and src2 only; `tcc_ir_op_is_mac` ops (source/ir/tccir.h:291) carry the accumulator as a fourth operand
(`tcc_ir_op_accum_vreg`, tccir.h:2093). The IR above is Sonnet's dump, not re-taken.
Missing condition: T is not the accumulator of any multiply-accumulate instruction.

## Regression lock
none

## Likely fix
In the scan, also reject when `tcc_ir_op_is_mac(kq->op) && tcc_ir_op_accum_vreg(ir, kq) == t_vr`.

**Fix complexity:** S
