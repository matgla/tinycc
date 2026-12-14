# sl_forward replaces `TEST_ZERO StackLoc[X]` by the vreg stored to a signed char slot, without cutting it to the slot's width

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review of `tcc_ir_opt_sl_forward__timed`) · **Reported by:** claude-sonnet-5-5

## Summary
The TEST_ZERO branch of the store-load forwarding copies the stored value into the operand of the test. A narrow store keeps only the low bits of
its value; the test of the slot sees those bits, the test of the forwarded vreg sees all of them. The LOAD branch cuts the value
(`sl_fwd_value_within_bits`, FORWARD-SAME-WIDTH-MASK); TEST_ZERO does not. Wrong code at -O1, -O2 and -Os.

## Reproducer
Program: `out/r_t1.c`
```c
#include <stdio.h>
struct S { signed char a; int e; };
__attribute__((noinline)) void sink(struct S *p) { p->e += 1; }
__attribute__((noinline)) int t1(int x)
{
  struct S s;
  s.a = x;
  s.e = 0;
  int r = 0;
  if (s.a) r = 5;
  sink(&s);
  return r + s.e;
}
int main(void) { printf("%d %d %d\n", t1(0), t1(256), t1(1)); return 0; }
```
-O0, clang, gcc: `1 1 6`. -O1, -O2, -Os: `1 6 6` (t1(256): the byte is 0, the test sees 256).
Pass: `sl_forward` (the judge names it); `TCC_DISABLE_PASS=sl_forward` gives `1 1 6`.
IR before: `TEST_ZERO StackLoc[-12]` after `StackLoc[-12] <-- T1 [STORE]` (T1 = the parameter, 32 bits); after: `TEST_ZERO T1`.

## Root cause
`source/opt/flat/memory/sl_forward.c`, `tcc_ir_opt_sl_forward__timed`, branch `q->op == TCCIR_OP_TEST_ZERO`, lines 2994-3015: the test
`e->store_btype != src1.btype` only compares the widths of the two accesses; line 3013 writes `e->stored_value` into the operand.
Missing condition: for a store narrower than 32 bits the forwarded value is within the width of the access (or constant already cut).

## Likely fix
In the TEST_ZERO branch, for `src1.btype` INT8/INT16 forward only when `irop_is_immediate(stored)` is already within the width, or
`sl_fwd_value_within_bits(ir, stored, bits - !unsigned)` holds; otherwise skip (or rewrite to `AND`/`SBFX` like the LOAD branch).

**Fix complexity:** S
