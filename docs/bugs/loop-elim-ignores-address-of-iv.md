# ssa:loop_unroll eliminates a loop although a call or nested function reads or writes the counter's variable

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (verification of the card of `try_eliminate_loop`) · **Reported by:** claude-opus-5-5

## Summary

`try_eliminate_loop` and `try_eliminate_loop_symbolic` take a local whose address is known elsewhere for an induction variable. A
call between its init and the loop may have changed it, and a call after the loop may read it without naming it. Wrong code at
-O2 and -Os, plain C. The loop itself holds no store and no call, so this is not the program of
[loop-unroll-ignores-address-of-counter](loop-unroll-ignores-address-of-counter.md), but the missing test is the same.

## Reproducers

```c
#include <stdio.h>
#define NI __attribute__((noinline))
int *gp;
NI void reg(int *p) { gp = p; }
NI int get(void) { return *gp; }
NI void set(int *p) { *p = 3; }
NI int a(void) { int s = 0, i; reg(&s); s = 0; for (i = 0; i < 100; i++) s += 3; return get(); }
NI int b(void) { int s = 0, i = 0; set(&i); for (; i < 100; i++) s += 3; return s; }
NI int c(int n) { int s = 0, i = 0; set(&i); for (; i < n; i++) s += 3; return s; }
NI int d(int n) { int s = 0, i = 0; set(&s); for (; i < n; i++) s += 3; return s; }
int main(void) { printf("%d %d %d %d\n", a(), b(), c(10), d(10)); return 0; }
```

The static chain (GNU C, host compiler gcc):

```c
#include <stdio.h>
#define NI __attribute__((noinline))
NI int f(void) { int i = 0; NI void set(void) { i = 90; } set(); for (; i < 700; i += 7); return i; }
NI int g(void) { int s = 0, i = 0; NI int get(void) { return s; } for (; i < 100; i++) s += 3; return get(); }
int main(void) { printf("%d %d\n", f(), g()); return 0; }
```

| program | host, -O0, -O1 | -O2, -Os |
|---|---|---|
| 1 | `300 291 21 33` | **`0 300 30 30`** |
| 2 | `706 300` | **`700 700`** (the second value is what was in the register) |

clang with `-fsanitize=undefined,address` is silent on program 1. Both are right with `TCC_DISABLE_PASS=ssa:loop_unroll`.

`a` before and after the pass:

```
0004: V0 <-- #0 [ASSIGN]              NOP
0008: V0 <-- V0 ADD #3                NOP      no "V0 <-- #300"
0011: CMP V1,#100                     NOP
0015: CALL get --> T2                 CALL get --> T2
```

## Root cause

`source/opt/flat/loop/iv_analysis.c`, `find_induction_vars_ex`: the search for the init (104-120) stops at an instruction that names
the variable as its destination, not at a call or a store through a pointer. Nobody asks for `addrtaken` or the static chain.
`source/opt/flat/loop/loop_eliminate.c`, 105-114 and 370-385: "used after" is a src1 or src2 that names the variable.

The search goes back five instructions, so a callee with two arguments hides the bug here.

Missing condition: **the address of an IV is not taken, and no nested function shares it**.

## Regression lock

None.

## Likely fix

The test proposed in [loop-unroll-ignores-address-of-counter](loop-unroll-ignores-address-of-counter.md), in `find_induction_vars_ex`,
closes both. A weaker test that only looks for stores and calls **inside** the loop does not close this one.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: find_induction_vars_ex (opt/flat/loop/iv_analysis.c) must refuse an addrtaken vreg or a function with a static chain as an induction variable, next to the volatile test.)
