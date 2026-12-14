# `ssa:decrement_to_carry` misses a counter read in the MLA accumulator and shifts it one step low

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `dtc_window_op_ok` group) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`dtc_try_region` (source/opt/flat/loop/decrement_carry.c) refuses the rewrite when the counter V is read in the loop
body, but its operand scan looks only at dest, src1 and src2. An MLA `T <-- a MLA b + V` reads V through its fourth
(accumulator) operand, so the scan does not see the read. The rewrite moves the latch SUB to the guard and after the
latch CMP, so the MLA in the body now reads V already lowered by K.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) unsigned f(unsigned n, unsigned x, unsigned y)
{
  unsigned s = 0;
  if (n >= 4)
  {
    do
    {
      s += x * y + n;
      s ^= x;
      n -= 4;
    } while (n >= 4);
  }
  return s;
}
int main(void)
{
  printf("%u\n", f(20, 3, 5));
  printf("%u\n", f(3, 3, 5));
  printf("%u\n", f(13, 7, 9));
  return 0;
}
```

| build | output |
|---|---|
| hosts (judge), tcc -O0, tcc -O1 | 120 0 223 |
| tcc -O2, -Os | 100 0 211 |
| tcc -O2 / -Os, TCC_DISABLE_PASS=ssa:decrement_to_carry | 120 0 223 |

Judge verdict: `hit`, irexec `ssa:decrement_to_carry`. IR at -O2 after the pass:
```
0001: CMP P0,#4
0002: P0 <-- P0 SUB #4
0003: JMP to 11  if "<U"
0004: T1 <-- P1 MLA P2 + P0      <- reads P0 one step low
0005: V0 <-- V0 ADD T1
0006: V0 <-- V0 XOR P1
0008: CMP P0,#4
0009: P0 <-- P0 SUB #4
0010: JMP to 4  if ">=U"
```
At -O1 the multiply is hoisted out of the loop, no MLA forms, the body read is `T1 <-- T0 ADD P0` (src2) and the scan
refuses the rewrite: that is why -O1 is right.

## Root cause
Pass: `ssa:decrement_to_carry`. source/opt/flat/loop/decrement_carry.c, `dtc_try_region` lines 445-455: the
"counter feeds only its own test" scan tests `tcc_ir_op_src1_vreg`, `tcc_ir_op_src2_vreg` and `tcc_ir_op_dest_vreg`,
never `tcc_ir_op_accum_vreg` (tccir.h:2093). Shown by the disabling run and the IR above.
The same three-operand test is in `dtc_window_op_ok` lines 47-52 (latch window), `dtc_op_reads_counter` lines 95-96
(post-loop reads) and `dtc_op_redefines_counter` lines 108-111; that those are reachable with an accumulator read is an
inference, not shown by a program.

Missing condition: a read of the counter through the accumulator (4th) operand is a read of V.

## Regression lock
none

## Likely fix
In all four places also test `tcc_ir_op_accum_vreg(ir, q) == v` for ops that carry an accumulator (MLA and the other
4-operand ops), e.g. through one `dtc_op_mentions_counter` helper used by the scan, the window check and the audit.

**Fix complexity:** S
