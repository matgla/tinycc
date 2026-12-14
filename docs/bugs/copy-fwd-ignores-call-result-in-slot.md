# ssa:copy_fwd forwards a read to a slot that a call's result has overwritten

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (verifying the card of `cfw_clobbers`) · **Reported by:** claude-opus-5-5

## Summary

A call can have a frame slot as its destination (`CALL f --> StackLoc`). `cfw_clobbers` looks at a call's arguments and its
struct-return buffer, never at its destination, so a copy whose source is that slot stays "available" across the call and a later
read of the copy is taken from the overwritten slot. Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
struct T { _Complex double c[6]; };
__attribute__((noinline)) void f(long long a, long long b, double *o)
{
  struct T t;
  t.c[0] = (_Complex long long)a;
  t.c[1] = (_Complex long long)b;
  o[0] = __real__ t.c[0];
  o[1] = __real__ t.c[1];
}
int main(void) { double o[2]; f(1, 2, o); printf("%d %d\n", (int)o[0], (int)o[1]); return 0; }
```

`1 2` at -O0 and with clang -O0 (`-fsanitize=undefined,address` silent); `2 2` at -O1, -O2 and -Os. Right at -O2 with
`TCC_DISABLE_PASS=ssa:copy_fwd`. `TCC_IR_EXEC=200`: `after ssa:copy_fwd: input 0: memory differs at event 0`. The same with
`_Complex float c[12]` and `float *o`.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`.

## Root cause

`TCC_CFW_DBG=1`: `copy at 10 len 16 dst -104 src frame -152: 1 reads, kept=0`. Before the pass (-O2, NOPs left out); `?131070` is
the dump's name for the anonymous slot at -152 that both conversions share:

```
0003: CALL GlobalSym(717) --> ?131070        real part of a
0005: CALL GlobalSym(717) --> ?131070        imaginary part
0006: T2 <-- &?131070
0007: PARAM0[call_2] T0                      &t.c[0]
0008: PARAM1[call_2] T2
0009: PARAM2[call_2] #16
0010: CALL GlobalSym(703) CALL #131075       the copy
0015: CALL GlobalSym(717) --> ?131070        real part of b: overwrites the source
0017: CALL GlobalSym(717) --> ?131070
0024: T8 <-- StackLoc[-104] [LOAD]           t.c[0]: becomes StackLoc[-152]
```

`source/opt/ssa/memory/copy_fwd.c`, `cfw_clobbers`, the `FUNCCALLVAL` case (656-685): every path returns before the destination check
at 711-736. The source slot has not escaped, so line 685 (`return ptr_like`) answers 0.

Such a call comes from `tcc_ir_put` (`source/ir/gen/put.c`, the coalescing after "Try to coalesce"): an ASSIGN of the previous
instruction's TEMP to a slot with a negative vreg is dropped and the instruction, here a call, gets the slot as its destination.

Missing condition: **the call's result is not written into D or S**.

## Regression lock

None.

## Likely fix

Let the call case check the destination too, before it returns 0: the same test as at 711-736 (S's vreg, then the frame bytes
against D and S, then an escaped object for a pointer S). It has to cover the early return of the copy helpers (667) as well. Tests:
the program above, and the `_Complex float` one.

## Not verified

A call that writes part of **D** directly goes through the same hole; no program for it was found. Other passes with a case of their
own for calls were not checked for the same assumption.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: The FUNCCALLVAL case of cfw_clobbers (opt/ssa/memory/copy_fwd.c) must run the existing destination-overlap test before returning 0.)
