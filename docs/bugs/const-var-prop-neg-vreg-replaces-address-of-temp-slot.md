# const_var_prop phase 4 replaces `&temp_slot` by the constant stored into the slot

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review of tcc_ir_opt_const_var_prop__timed, program judged "hit") · **Reported by:** claude-sonnet-5-5

## Summary
Phase 4 of `tcc_ir_opt_const_var_prop` propagates the single constant stored into a frontend temporary slot (negative vreg
-2..-16) into every use of that vreg. A use that takes the slot's ADDRESS (a LEA, local operand without lval) is rewritten too:
the pointer becomes the constant. Phase 2 (positive VARs) has the test `!(local && !lval)`; phase 4 has none.
The GNU cast to a union (`(union V)expr`, frontend/gen/expr/unary.c) stores the value into such a slot, so
`((union V)0x04030201).c` (an array member of the rvalue, decaying to a pointer) hits it. -O1, -O2, -Os.

## Reproducer
Program `out/n3.c` in the review directory (also `out/n1.c`, which crashes: the constant is dereferenced as an address):
```c
#include <stdio.h>
union X { int i; unsigned short h[2]; };
__attribute__((noinline)) int sum(const unsigned short *p){ return p[0] + p[1]; }
__attribute__((noinline)) int g(int a){ return sum(((union X)0x00020003).h) + a; }
int main(void){ int v = g(1); printf("%d\n", v); return 0; }
```
-O0, clang, gcc: `6`. tcc -O1, -O2, -Os: `1` (n3.c; second function there) and for n1.c (`rd(((union V)0x04030201).c)`) no output (crash).
IR after yf_promote and after const_var_prop for the n1 shape:
```
0000: ?131070 <-- #67305985 [ASSIGN]        0000: ?131070 <-- #67305985 [ASSIGN]
0001: T0 <-- &?131070                       0001: T0 <-- #67305985      <- the address is gone
0002: T1 <-- T0 ADD #2                      0002: T1 <-- T0 ADD #2
0003: T2 <-- T1***DEREF*** [LOAD]           0003: T2 <-- T1***DEREF*** [LOAD]
```
`TCC_DISABLE_PASS=const_var_prop` mends it.

## Root cause
source/opt/flat/scalar/const_var_prop.c: `tcc_ir_opt_const_var_prop__timed`, phase 4, lines 698-723 (src1) and 724-747 (src2). Neither
checks whether the operand is an address-of (`irop_is_local(op) && !op.is_lval`) the way lines 502 and 544 do. Missing condition: a
use of a negative vreg that is not a value read of the slot must not be replaced. Related: phase 4 also has no test that the slot's
address is never taken for a write (a slot with a LEA written through the pointer after the one store would fold stale); not tried.
Possibly the same as the unexplained alarm `pr100292.c` (const_var_prop, "writes address 0x7f") in queue_gcc_dg.md.

## Regression lock
none.

## Likely fix
In phase 4 skip a use whose operand is `irop_is_local && !is_lval` (as phase 2 does), and treat any LEA of a negative-vreg slot as
making it non-constant.

**Fix complexity:** S
