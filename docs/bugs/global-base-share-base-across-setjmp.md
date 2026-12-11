# global_base_share keeps its base register across `__builtin_setjmp`, so stores after the second return go through a clobbered register

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_opt_global_base_share`) · **Reported by:** claude-sonnet-5-5

## Summary

`global_base_share` ends a cluster of global stores at a jump, a call, an inline asm, a return. It does not end it at a SETJMP, which comes back a
second time at the instruction after it (flag `IROP_A_RETURNS_TWICE`). The new base temp `T` (the `LEA`) is then live across the resume point, and
the register allocator, which does not expect a TEMP to live across one, gives it a caller-saved register (`r0`). After `longjmp` returns, `r0` holds
what the callee left in it, and the later stores of the cluster write through it. Wrong code at -O1, -O2 and -Os.

The result of `__builtin_setjmp` must be unused (`(void)__builtin_setjmp(buf);`): with `if (__builtin_setjmp(buf) == 0)` the compare and the JUMPIF
follow at once and end the cluster.

## Reproducer

`out/setjmp_base.c` (in the review directory):

```c
#include <stdio.h>
void *buf[5];
int a, b, c;
volatile int cnt;
__attribute__((noinline)) void jmp(void) { __builtin_longjmp(buf, 1); }
__attribute__((noinline)) void f(void)
{
  a = 1;
  (void)__builtin_setjmp(buf);
  b = 2;
  c = cnt;
  if (cnt < 2) {
    cnt = cnt + 1;
    jmp();
  }
}
int main(void)
{
  f();
  printf("%d %d %d %d\n", a, b, c, cnt);
  return 0;
}
```

| level | output |
|---|---|
| clang -O0 (ASan, UBSan), clang -O2, gcc -O2, tcc -O0 | `1 2 2 2` |
| tcc -O1, -O2, -Os | **`1 2 0 2`** |

With `TCC_DISABLE_PASS=global_base_share` the judge sees no difference. A second program, `out/p14.c` (`c = vx + cnt` with a `volatile int vx`), gives
`10 11 10 13 2` instead of `10 11 12 13 2`.

IR after the pass (`f`):

```
0000: T3 <-- GlobalSym(a)
0001: T3 <-- #1 STORE_INDEXED #0
0002: T0 <-- GlobalSym(buf) SETJMP Addr[StackLoc[-32]]     resumed here by longjmp
0003: T3 <-- #2 STORE_INDEXED #4
0004: T1 <-- GlobalSym(cnt)***DEREF*** [LOAD]
0005: T3 <-- T1 STORE_INDEXED #8
```

Code at -O2: `ldr r0, =a` … `movs r1,#2 ; str r1, [r0, #4]` after the resume label; `jmp()` is a call and may change `r0`, `longjmp` restores
only r4-r11, sp and the resume address.

## Root cause

`source/opt/flat/memory/global_base_share.c`, `tcc_ir_opt_global_base_share`, lines 148-155 (the list of ops that end a cluster) and 108 (the
function-level bail): TCCIR_OP_SETJMP and TCCIR_OP_NL_SETJMP are in neither. Line 157 says "RA manages base-reg liveness", which does not hold across
an op that returns twice. A cluster that spans one is one where the base is defined once but the code after the op runs more than once.

Missing condition: **no instruction of the cluster, between the LEA and its last store, has `IROP_A_RETURNS_TWICE` (SETJMP, NL_SETJMP).**

The README's known bugs do not list it; the family of `ir_opt_fn_features` flags IR_FN_SETJMP / IR_FN_NL_SETJMP is read by `byte_store_merge`,
`dead_lea_store` and `dead_vla` but not here. `NL_SETJMP` (nested function with a non-local `goto`) has the same shape; clang cannot compile nested
functions, so the judge cannot test it.

## Regression lock

None.

## Likely fix

In the `j` loop, `break` also on `ir_op_has(qj->op, IROP_A_RETURNS_TWICE)` (or on `qj->op == TCCIR_OP_SETJMP || qj->op == TCCIR_OP_NL_SETJMP`); or
return 0 early when `ir_opt_fn_features(ir) & (IR_FN_SETJMP | IR_FN_NL_SETJMP)`.

**Fix complexity:** S
