# A `_Complex double` division stored straight to a global stops with "store_mop: unhandled dest kind 5"

**Status:** open · **Severity:** internal compiler error · **Found:** 2026-12-07 (Sonnet review of `tcc_gen_machine_fp_mop`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`a / b` on `_Complex double` stays one IR `FDIV` with a 128-bit result (it becomes a `__divdc3` call in the backend).
Stored to a global, the IR is `GlobalSym***DEREF*** <-- T0 [STORE]`, a destination of kind `MACH_OP_SYMBOL` (5).
The complex-double branch of the store emitter handles only a register pointer and a spill slot and calls
`tcc_ice` for everything else. `+`, `-`, `*` are split into scalar parts in the frontend and never reach it;
`_Complex float` division fits a register pair and takes the 64-bit branch, which has a symbol case.

## Reproducer
```c
_Complex double g;
void f(_Complex double a, _Complex double b) { g = a / b; }
```
| | result |
|---|---|
| gcc -std=gnu2x, clang | accepted |
| tcc -O0, -O1 | `error: compiler_error: store_mop: unhandled dest kind 5 for complex double store` |

Frontend IR (-O0 `-dump-ir`):
```
0004: T0 <-- StackLoc[-16] FDIV P4
0005: GlobalSym(1234)***DEREF*** <-- T0 [STORE]
```
Original programs: `arm_thumb_fp__tcc_gen_machine_fp_mop/out/gstore.c` (`g = a / b;`) and `out/imag.c`
(`out_ = *q / h2;`, a global destination again).

## Root cause
Pass: none (Thumb codegen).
- source/backend/arch/arm/thumb/arm-thumb-mem.c:313-363 (`tcc_gen_machine_store_mop`, the
  `src.is_64bit && src.is_complex && btype == FLOAT64` branch): `MACH_OP_REG` with `needs_deref` and `MACH_OP_SPILL`
  only; line 360 is the `tcc_ice`.
- The 64-bit branch below has the cases this one lacks: `MACH_OP_SYMBOL` (arm-thumb-mem.c:491-510), `MACH_OP_IMM`,
  `MACH_OP_FRAME_ADDR`, `MACH_OP_CHAIN_REL`.
Missing case: `MACH_OP_SYMBOL` destination for a 16-byte complex double (and, by reading, `IMM`, `FRAME_ADDR`,
`CHAIN_REL`; not tried).

## Regression lock
none

## Likely fix
Give the complex-double branch the destination cases the 64-bit branch has: for `MACH_OP_SYMBOL` load the symbol
address into a scratch register (`mach_alloc_scratch_for_sym` + `tcc_machine_load_constant`) and store the four
words at addend+0/4/8/12; likewise for `FRAME_ADDR` / `IMM` / `CHAIN_REL`. Or make the frontend store a complex
division result through a temporary, as `*` does.

**Fix complexity:** S
