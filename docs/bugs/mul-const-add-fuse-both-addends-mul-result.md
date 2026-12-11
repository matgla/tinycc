# Thumb MUL-by-constant + ADD fusion: `t = x*C; t + t` uses the partial product as the base and returns 15x instead of 24x

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of tcc_gen_machine_mul_const_add_fused_mop, judge) · **Reported by:** Claude Sonnet 5.5 (medium, found), Claude Opus 5.5 (judged)

## Summary
`t = x*C; return t + t;` with C of the form (2^a±1)*2^b (12, 28, 24...) returns the wrong value at -O1, -O2, -Os.
The fused MUL+ADD helper is offered an ADD whose two operands are both the MUL result.
The "sole consumer" scan does not see that, so the helper uses the MUL result as `base`, which holds only the partial product.

## Reproducer
`-O1`, `-O2`, `-Os` wrong; `-O0` and the hosts right. Judged `hit` against `tcc_gen_machine_mul_const_add_fused_mop` (2026-12-04).
```c
#include <stdio.h>
__attribute__((noinline)) int g(int x){ int t=x*12; return t+t; }
int main(void){ printf("%d\n",g(5)); return 0;}
```
Hosts (clang ASan/UBSan, clang -O2, gcc -O2) and tcc -O0: `120`. tcc -O1, -O2, -Os: `75` (= 15*x: partial 3x, then 3x + (3x<<2)).
Also `t+t+y` with C = 12 and 28 (judged `hit` too). No pass needs to be switched off: V0 is used twice, so the MLA pass leaves the MUL and ADD alone.

## Root cause
source/ir/codegen.c: `case TCCIR_OP_MUL` peephole (~lines 5276-5316), with `ir_codegen_vreg_used_elsewhere`
(line ~3328) and source/backend/arch/arm/thumb/arm-thumb-alu.c: `tcc_gen_machine_mul_const_add_fused_mop` (2416-2553).
Missing condition: the ADD at next_j must not read the MUL result in both operands; `ir_codegen_vreg_used_elsewhere` subtracts
every reference inside the ADD, so `add_base` (the other operand) can itself be mul_dest_vreg, and the helper then adds `tmp` (the partial product 3x) as base.

## Regression lock
none

## Likely fix
In codegen.c, set `add_base = NULL` when `add_base->vreg == mul_dest_vreg` (i.e. both ADD operands have the MUL's vreg).

**Fix complexity:** S
