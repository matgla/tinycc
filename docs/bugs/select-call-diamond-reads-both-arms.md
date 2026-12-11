# The select pass reads both arguments of a call diamond: a `volatile` or faulting read in the arm that is not taken

**Status:** open · **Severity:** correctness (miscompile: a read that C does not execute, may fault) · **Found:** 2026-12-03 (review of `tcc_ir_opt_select`) · **Reported by:** claude-sonnet-5-5

## Summary
`if (c) f(*(volatile int *)ADDR); else f(1);` becomes `T = SELECT(*ADDR, 1)`, then `f(T)`. The load of `*ADDR` runs on both paths. The ASSIGN
diamond refuses such an arm (`ir_ifconv_arm_value_safe`), the call diamond does not. The judge's verdict is "o0", not "hit": the
pass runs at -O0 too, so the wrong code is the same at -O0, -O1, -O2 and tcc -O0 does not agree with the hosts. With `TCC_DISABLE_PASS=select` tcc -O0 agrees with them.

## Reproducer
```c
#include <stdio.h>
#define REG (*(volatile int *)0xA0000000)
__attribute__((noinline)) void f(int v){ printf("f%d\n", v); }
__attribute__((noinline)) void t(int c){
  if (c > 5) f(REG);
  else f(1);
}
int main(void){ for (int i = 0; i < 4; i++) t(i); puts("done"); return 0; }
```
(`out/h4.c` and `out/h1.c` in this directory.) Host: `f1` four times, `done`. tcc at every level on QEMU mps2-an505: bus fault, exit code 1, no output.
A global `volatile int vg; if (c) f(vg); else f(1);` gets the same SELECT (IR: `T0 <-- GlobalSym(..)***DEREF*** SELECT #1`); the volatile read count is wrong there, not visible
in the output.

Code of `t` at -O0 and -O2:
```
cmp r0,#5 ; ldr r1,[pc,#12] ; ldr r2,[r1,#0] ; ite gt ; movgt r0,r2 ; movle r0,#1 ; bl f
```
The `ldr r2,[r1]` is not conditional.

## Root cause
`source/opt/flat/cfg/if_convert.c`, `tcc_ir_opt_select`, call diamond (lines 435-445): the arms are accepted when `irop_get_tag` is `IROP_TAG_SYMREF` or
`IROP_TAG_IMM32`. The tag does not say whether the operand is an lvalue: `*(int *)0xA0000000` is an IMM32 with the lvalue flag, a global variable is a SYMREF with it.
The comment says "compile-time constants", the code does not test `irop_op_is_lval`.

Missing condition: **an arm value of the call diamond is not an lvalue (no memory read is moved before the branch)**.

## Regression lock
None.

## Likely fix
Reject `irop_op_is_lval` for `then_val` and `else_val` (or call `ir_ifconv_arm_value_safe` on the PARAM instructions). The return diamond (747-768) has the same tag test,
but the frontend keeps the load as a separate LOAD there; no hit found.

**Fix complexity:** S
