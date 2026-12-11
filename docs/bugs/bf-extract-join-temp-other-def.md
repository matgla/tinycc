# bf_insert_extract folds a bitfield extract through a join and drops the other arm's definition of the temporary

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_opt_bitfield_insert_extract`) · **Reported by:** MiniMax-M4

## Summary

`tcc_ir_opt_bitfield_insert_extract` finds the OR behind a SHR or an AND by asking `bf_real_def` for the nearest
definition of the temporary it reads, before that instruction. A temporary written in both arms of a `?:` has two
definitions; the nearest one in index order is the copy at the join label, and following that copy leads to the OR of one
arm only. The pass then replaces the extract by a copy of that arm's field value, so the value of the other arm is never
extracted. Wrong code at -O1, -O2 and -Os; -O0 is right (the pass does not run there).

## Reproducer

`out/m1_join_shr.c` (judge: **hit**, culprit `bf_insert_extract`):

```c
#include <stdio.h>
struct S { unsigned a, b; };
__attribute__((noinline)) unsigned f(struct S s, unsigned x, unsigned y, unsigned z, int c)
{
  struct S t = s;
  unsigned w = t.b;
  return ((c ? (((y & 0xfffu) << 4) | (x & 0xfu)) : (z & 0xffffu)) >> 4) + w;
}
int main(void)
{
  struct S s;
  s.a = 1u;
  s.b = 2u;
  printf("%u\n", f(s, 0xabu, 0x1234u, 0xbeefu, 0));
  printf("%u\n", f(s, 0xabu, 0x1234u, 0xbeefu, 1));
  printf("%u\n", f(s, 0x7u, 0xabcu, 0xffffu, 0));
  printf("%u\n", f(s, 0x7u, 0xabcu, 0xffffu, 1));
  return 0;
}
```

Output: clang -O0 with ASan and UBSan, clang -O2, gcc -O2 and tcc -O0 print `3056`, `566`, `4097`, `2750`.
tcc -O1, tcc -O2 and tcc -Os print `173`, `566`, `9`, `2750`.

Same fault, other shapes, all judged **hit** with the same culprit:

- `out/m2_join_and.c`: the AND shape. `(c ? ((y & 0xff) | (x & 0xf00)) : (z & 0xfff)) & 0xff`. Want `241 54 257 190`, got `173 54 9 190` at -O1, -O2, -Os.
- `out/m3_join_outer.c`: the same join behind the outer SHL, `((c ? ... : ...) << 2) >> 6`, so the second `bf_real_def` (line 210) takes the wrong definition. Want `3056 566 4097 2750`, got `173 566 9 2750`.
- `out/t6_outer_iv.c`: both arms are ORs of the same shape with different operands. Want `4831 4712 44186 43999`, got `4831 9320 87962 43999`.

## Root cause

`source/opt/flat/scalar/bitfield.c`, `tcc_ir_opt_bitfield_insert_extract`. IR of `m1_join_shr.c` around the pass
(`-dump-ir-passes=all`):

```
before                                    after
0009: T4 <-- P3 AND #4095                 0009: T4 <-- P3 AND #4095
0010: T5 <-- T4 SHL #4                    0010: T5 <-- T4 SHL #4
0011: T6 <-- P2 AND #15                   0011: T6 <-- P2 AND #15
0012: T7 <-- T5 OR T6                     0012: T7 <-- T5 OR T6
0013: JMP to 16                           0013: JMP to 16
0014: T8 <-- P4 AND #65535   <- arm c==0  0014: T8 <-- P4 AND #65535
0015: JMP to 17                           0015: JMP to 17
0016: T8 <-- T7 [ASSIGN]      <- join     0016: T8 <-- T7 [ASSIGN]
0017: T9 <-- T8 SHR #4                    0017: T9 <-- T4 [ASSIGN]
```

Lines 194, 210 and 263 call `bf_real_def` (150-167), which walks back to the nearest definition of a temporary before an
index and follows copies. Nothing asks whether that definition is the only one or whether it reaches the use: `T8` has
the definitions at 14 and 16, and the pass reasons from 16 alone. `bf_possible_bits` refuses a temporary with more than
one definition for exactly this reason (line 64, with a comment saying so); `bf_real_def` has no such test.

Missing condition: **the definition the chain ends in must be the one that reaches the rewritten instruction on every path
(a temporary with two definitions must be refused, as `bf_possible_bits` already refuses it)**.

## Regression lock

None.

## Likely fix

In `bf_real_def`, refuse a vreg without a single definition, as `bf_possible_bits` does: after line 154,
`if (!tcc_ir_vreg_has_single_def(ir, vr)) return -1;`. That covers all three call sites (194, 210, 263). A join
temporary then keeps its extract; the single-definition shapes still fold (`out/g1_control.c`, a struct copy with one
bitfield poked and read back, folds and is right today).

**Fix complexity:** S
