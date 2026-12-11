# MUL by `*(int *)ADDR` multiplies by the address: the read is gone (-O1 up; -O0 too when the cast is in the expression)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of thumb_try_mul_by_const_mop) · **Reported by:** Sonnet 5.5 (Claude Code)

## Summary
A read of a constant address is a `MACH_OP_IMM` with `needs_deref`. `thumb_try_mul_by_const_mop` tests only the kind, so
when the address has one of the handled shapes (2^n, 2^n±1, (2^a±1)*2^b) it emits shifts and adds by the address.
A volatile read is lost too.

## Reproducer
`out/inlhit.c` (`out/inlvol.c` is the volatile form). Both judged `hit`.
```c
#include <stdio.h>
#ifdef __TINYC__
static inline int *adr(void) { return (int *)0x20000000; }
__attribute__((noinline)) int mul(int x) { return x * *adr(); }
__attribute__((noinline)) int rd(void) { return *(volatile int *)0x20000000; }
__attribute__((noinline)) int check(int x) { int a = mul(x); return a == (int)((unsigned)x * (unsigned)rd()); }
#else
__attribute__((noinline)) int check(int x) { return x != 0; }
#endif
int main(void) { printf("%d\n", check(7)); return 0; }
```
The hosts do not read the address; their branch only states the expected `1`.

| level | output |
|---|---|
| hosts, tcc -O0 | `1` |
| tcc -O1, -O2, -Os | `0` |

-O0 is right here only because `adr()` stays a call. With the cast written in the expression (`x * *(int *)0x20000000`,
`out/abs.c`) -O0 is wrong too: judged `o0` (hosts `1`, tcc -O0 `0`).

## Generated code
The judge's compiler and flags (`armv8m-tcc -ccompat -w -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -c`),
`arm-none-eabi-objdump -d`, function `mul`:

| program, level | code of `mul` |
|---|---|
| inlhit.c -O0 | `bl adr; ldr r2,[r0,#0]; mul.w r1,r4,r2` (correct: loads, then multiplies) |
| inlhit.c -O1 | `lsls r0,r0,#29; bx lr` |
| abs.c -O0 | `lsls r1,r0,#29; mov r0,r1; bx lr` |
| abs.c -O1 | `lsls r0,r0,#29; bx lr` |

0x20000000 = 2^29: the address itself is the multiplier, and no load is left. The front end's IR for `mul` is
`T0 <-- P0 MUL #536870912***DEREF***` (see the evidence): the operand is marked as a read of the address.

## Root cause
Pass: none. No TCC_DISABLE_PASS name fixes it, every gated pass off included (evidence): the fault is in Thumb code
generation, which those switches do not gate. Function, from reading the code (not shown by a disabling run):
source/backend/arch/arm/thumb/arm-thumb-alu.c, `thumb_try_mul_by_const_mop`, lines 2180-2191 pick the operand whose
`kind == MACH_OP_IMM` as the constant without testing `needs_deref`, and 2193 takes its value (the address) as the
multiplier; 2^29 is the power-of-2 shape, which matches the single `lsls #29` above.
Missing condition: the immediate operand must not be a read (`!imm_op->needs_deref`).

Same class as deref-indexed-takes-dereferenced-constant-for-offset.md, but a different function, and it also reaches -O0.
The MUL+ADD fusion (`case TCCIR_OP_MUL` in source/ir/codegen.c, ~5276-5316) should be checked for the same test; not tried.

## Regression lock
none

## Likely fix
Pick `imm_op` only if `kind == MACH_OP_IMM && !needs_deref`; otherwise fall back to `mach_regonly_binop_mop`,
whose `mach_ensure_in_reg` already loads through the address.

**Fix complexity:** S
