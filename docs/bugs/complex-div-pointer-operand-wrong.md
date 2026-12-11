# Complex division of an operand read through a pointer divides the wrong values

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of tcc_gen_machine_fp_mop) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`a / *p` and `*p / h` on `_Complex double` divide the wrong values at every level (at -O1 and up `a / *p` faults). `_Complex float` `*p / h` stops the compiler.

## Reproducer

```c
#include <stdio.h>
typedef __complex__ double cd;
__attribute__((noinline)) cd dv(cd a, cd *p){return a / *p;}
int main(void){cd x=1+2i,y=1-1i; cd r=dv(x,&y); printf("%g ", __real__ r); printf("%g\n", __imag__ r); return 0;}
```

| | `out/clob.c` (above) | `out/cddiv.c` (`*p / h2`, h2 global) |
|---|---|---|
| gcc, clang (ASan, UBSan) | `-0.5 1.5` | `-0.5 1.5` |
| tcc -O0 | `2 -1` | `-6.44499e-232 6.44499e-232` |
| tcc -O1, -O2, -Os | HardFault (BFAR 0x3FF00000), exit 1 | `-6.44489e-232 6.44489e-232` |

The judge's verdict is `o0` for both (and for `out/imag2.c`, `*q / h2` with q returned by a call: -O0 garbage,
-O1/-O2/-Os `0 1`); the other levels were run on QEMU with `tcc_run`. The `_np` copies (printf declared by hand) give the
same. `out/cfdiv.c` (`_Complex float`, `*p / h2`): compile error at -O0 `mach_make_hi_half: 64-bit REG operand has
invalid r1=31 (r0=1)`. `out/cdst.c` (`*r = *p / h2 - *r`) also meets complex-div-result-used-as-address.md.

## Root cause

Pass: none (backend). `source/backend/arch/arm/thumb/arm-thumb-fp.c`, reached from tcc_gen_machine_fp_mop:1374. The IR is
`T3 <-- StackLoc[-24] FDIV T2***DEREF***` (-dump-ir of `out/clob.c`, -O0 and -O1): the divisor is an address in a register. Code of `dv` at -O1:

```
ldr r1, [r7, #88]      @ p
ldr r2, [r1]           @ "b_im": offset 0, not 8
ldr r3, [r1, #4]
mov r0, r2
mov r1, r3             @ p is gone
str r0, [sp, #16] ; str r1, [sp, #20]
ldr r2, [r1]           @ "b_re" through the double's high word
```

1. `mach_make_complex_imag` (line 296, `case MACH_OP_REG`) adds no 8 for a deref'd register.
2. `thumb_process_complex_div_double_mop` (1204-1214) loads through R0:R1 while the operand's address may live there.
3. Float: `mach_make_hi_half` (`thumb_process_complex_div_mop`, lines 1106/1108) is applied to a deref'd register as if it were a
   register pair (inference from the error text; 1 and 2 are shown by the code above).

Missing condition: **a complex operand of FDIV is not an address held in a register, or its imaginary half is addressed at +element size and that register survives the argument setup**.

## Regression lock

None.

## Likely fix

Take the address of a deref'd operand into a register outside r0-r3 (or copy the whole value to the frame first), then address both halves by offset.
The mul, add and hard-float div helpers split operands the same way; they were not shown to receive a deref'd register.

**Fix complexity:** M
