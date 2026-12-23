# `#pragma comment(option, "-mfloat-abi=soft")` in a hard-float build: float ops become `bl __aeabi_f*` the allocator does not model (wrong values at every level)

**Status:** closed (fixed 2026-12-24: `tcc_set_options_midfile` calls `arm_fpu_option_changed` when `float_abi` changes, and `arm_fpu_option_changed` refreshes `float_abi` and `architecture_config.fpu`; verified `pab2.c` prints `5` at `-O0`/`-O1`/`-O2`/`-Os`) · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (rework of the Sonnet review of `get_softfp_func_name`) · **Reported by:** Sonnet 5.5 (Claude Code) (review), claude-opus-5-5 (program and verification)

## Summary
The FPU table `architecture_config.fpu` is chosen once, in `arm_init`, from the command line. Under
`-mfloat-abi=hard -mfpu=fpv5-sp-d16` it has `has_fadd/fsub/fmul/fdiv = 1`. `#pragma comment(option,
"-mfloat-abi=soft")` later sets only `s->float_abi = ARM_SOFT_FLOAT`. The IR generator then keeps single-precision
FADD/FSUB/FMUL/FDIV as inline ops (the table says so), the register allocator treats them as instructions that clobber
nothing, but the backend refuses VFP code under the soft ABI and emits the `__aeabi_f*` call sequence instead: the
operands are moved into r0/r1 and BL clobbers r0-r3, over values the allocator keeps there. The source of
`arm_determine_fpu_config` (arm-thumb-gen.c:3365-3380) describes exactly this mismatch as "wrong code, not a missed
optimisation", and resolves it only for a command-line `-mfloat-abi=soft`. Same family as
`pragma-option-g-crashes-in-tcc-debug-end.md` / `pragma-option-b-crashes-on-static-data.md` (an option whose state is
set up at startup only), a different option and different code.

## Reproducer
`out/pab2.c` (judge: `o0`):
```c
// float-abi: hard
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-mfloat-abi=soft")
#endif
__attribute__((noinline)) int h(float a, float b, float c)
{
  float x = a * b;
  float y = c / a;
  return (int)(x + y);
}
int main(void)
{
  printf("%d\n", h(1.5f, 2.0f, 3.0f));
  return 0;
}
```

| build | output |
|---|---|
| hosts (clang ASan+UBSan, clang -O2, gcc -O2) | `5` |
| tcc -O0, -O1, -O2, -Os (`-mfloat-abi=hard -mfpu=fpv5-sp-d16`, the pragma) | `4` |

tcc -O0 code of `h` (the whole function is soft ABI after the pragma, caller included):
```
mov r4, r0        @ a
mov r5, r2        @ c
mov r0, r1        @ b ...
mov r0, r4        @ ... overwritten by a
mov r1, r0        @ r1 = a, not b      -> a*a = 2.25
bl  __aeabi_fmul
mov r6, r0
mov r0, r5
mov r1, r4
bl  __aeabi_fdiv  @ y = 2 in r0
mov r0, r6        @ x over y
mov r1, r0        @ r1 = x, not y      -> x+x = 4.5
bl  __aeabi_fadd
```
The IR at the first pass is `V0 <-- P0 FMUL P1`, `V1 <-- P2 FDIV P0`, `T2 <-- V0 FADD V1` (no CALL). A coverage
build shows `get_softfp_func_name` (arm-thumb-fp.c:42-53) and `fp_mop_do_bl` (205-218) running for the three ops,
reached from line 1545 after the VFP branch at line 1419 was skipped (`float_abi != ARM_SOFT_FLOAT` false).
`out/pab1.c` (the pragma between two functions) also differs: -O0 prints nothing, -O1 HardFault.

## Root cause
Pass: none (backend / driver).
`source/backend/arch/arm/thumb/arm-thumb-gen.c:3498` (`arm_init`) sets `architecture_config.fpu =
arm_determine_fpu_config(s)` once; `source/frontend/tccpp.c:5046` -> `source/driver/libtcc.c:5058-5061` changes
`s->float_abi` mid-file without re-resolving it. `source/ir/gen/softfloat.c:66-95` (`ir_put_soft_call_fpu_if_needed`)
keeps the op inline from the stale `has_f*` bits; `ir_op_is_implicit_call_ra` (`source/ir/regalloc.c:55`) models no
call from the same bits; `source/backend/arch/arm/thumb/arm-thumb-fp.c:1419` checks the live `float_abi` and falls
through to the soft-call path (1545 `get_softfp_func_name`, 1551 `fp_mop_do_bl`).
Missing condition: the FPU table and the float ABI the emitters check must be the same state for the whole unit.

## Regression lock
none

## Likely fix
Refuse `-mfloat-abi=` (and `-mfpu=`, `-mfp-inline=`) in `#pragma comment(option)` with an error, or re-run
`arm_determine_fpu_config` (and the hard-float register setup of `arm_init`) when the pragma changes them, before the
next function is generated.

**Fix complexity:** S
