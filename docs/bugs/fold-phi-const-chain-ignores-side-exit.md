# ra_fold_phi_const_chain: a loop that leaves early returns the value of the next trip

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (attack on ssa:dead_loop, by accident) · **Reported by:** claude-opus-5-5

## Summary

`do { r = f; f = 1; } while (--n > 0); return r;` returns 1 for n = 1. Plain C, small functions, -O1, -O2 and -Os. The constant for the next trip is written
straight into the loop variable, before the exit test, and the exit path still reads the old value.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int l(int n) { int a = 3, i = 0, t = 0; do { a = t; t = 8; i++; } while (i < n); return a; }
__attribute__((noinline)) int b(int n) { int f = 0, r; do { r = f; f = 1; } while (--n > 0); return r; }
__attribute__((noinline)) unsigned c(const char *s) { unsigned sep = 0, last; do { last = sep; sep = ','; } while (*s++); return last; }
int main(void) { printf("%d %d %d %d %u %u\n", l(1), l(3), b(1), b(4), c(""), c("ab")); return 0; }
```

`0 8 0 1 0 44` at -O0 and in clang; **`8 8 1 1 44 44`** at -O1, -O2 and -Os (run as two programs, `l` alone and `b`, `c` together).

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. clang with `-fsanitize=undefined,address` is silent. `TCC_IR_EXEC=200` says `after
ra:struct_arg_split`, the first dump behind the fold. The fold has no knob of its own; with a gdb breakpoint that makes it return 0 at once, `l` is compiled right.

## Root cause

`source/opt/ra/phi_const_chain.c`, `ra_fold_phi_const_chain`. `l` before and after:

```
0006: T8 <-- #8 [ASSIGN]            0006: T3 <-- #8 [ASSIGN]
0008: T9 <-- T2 ADD #1              0008: T9 <-- T2 ADD #1
0009: CMP T9,P0                     0009: CMP T9,P0
0010: JMP to 14  if ">=S"           0010: JMP to 14  if ">=S"
0011: T3 <-- T8 [ASSIGN]            0011: NOP
0015: RETURNVALUE T3                0015: RETURNVALUE T3
```

"The same block" is tested (174-178) by jump targets only: a way **in** between the definition and the copy. A JUMPIF, the way **out**, is stepped over. The scan for
reads of the phi (181-195) covers the instructions between the two, not what the branch reaches.

Missing condition: **no branch between the definition and the copy leads to a read of the phi**.

By reading only, not reproduced: the same scan (186-193) does not see the phi as the address of a STORE (`dest` with `is_lval`) nor as the accumulator of an MLA. In the
programs tried the constant stood behind the MLA, or was a LOAD and not an ASSIGN.

## Regression lock

None.

## Likely fix

Stop at any JUMP, JUMPIF, SWITCH_TABLE or IJUMP in `(j, i)`, i.e. demand one basic block, as the comment at 173 means. The switch case bodies the fold was made for have no branch
between. Look at 183-193 at the same time (operands by `tcc_ir_quad_operand_words`).

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: ra_fold_phi_const_chain (opt/ra/phi_const_chain.c) must stop at any JUMP/JUMPIF/SWITCH_TABLE/IJMP between the definition and the copy.)
