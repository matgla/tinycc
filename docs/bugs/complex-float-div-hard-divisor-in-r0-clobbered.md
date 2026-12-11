# Hard-float `_Complex float` division by a divisor held in r0:r1 loses the divisor's real part

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-11 (Sonnet review of `thumb_process_complex_div_hard_mop`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Same missing condition as `complex-float-div-divisor-in-r0-clobbered.md`, on the `-mfloat-abi=hard` path the report does not cover.
The four operand words are staged one at a time through R0 (`fp_mop_load_arg(R0, &parts[i])` then `vmov s<i>, r0`).
When the divisor is a register pair starting in R0 (the result of an earlier complex division, which is returned in R0:R1),
loading the dividend's words into R0 destroys the divisor's real part before it is moved to s2.

## Reproducer
`out/k1.c` (`// float-abi: hard`):
```c
__attribute__((noinline)) float _Complex f(float _Complex a, float _Complex c, float _Complex d){ return a/(c/d); }
// main: f(3+4*I,2+1*I,1+1*I) printed with %g
```
| | output |
|---|---|
| hosts (clang, gcc) | `1 3` |
| tcc -O0, -O1, -O2, -Os | `0.615385 1.07692` |

(`out/k2.c`, the double version, is judged `same` and prints `1 3` at every level.) Judge verdict of k1.c: `o0`; the
other levels were run on QEMU with `tcc_run`.

Code of `f` at -O1 (`-mfloat-abi=hard -mfpu=fpv5-sp-d16`), the second `__divsc3` call, c/d in r0:r1:
```
ldr  r0, [r7, #24]   @ a real -> clobbers (c/d) real
vmov s0, r0
ldr  r0, [r7, #28]   @ a imag
vmov s1, r0
vmov s2, r0          @ "divisor real" = a imag
mov  r0, r1
vmov s3, r0
bl   __divsc3
```

## Root cause
Pass: backend lowering. `source/backend/arch/arm/thumb/arm-thumb-fp.c`, `thumb_process_complex_div_hard_mop`, loop at lines 1280-1292 (`fp_mop_load_arg(R0, &parts[i])` / `th_vmov_gp_sp(R0, i)`).
Missing condition: a source operand that lives in R0/R1 is read before any earlier part is loaded into R0.

## Regression lock
none

## Likely fix
Load the parts in an order that reads R0/R1-resident words first, or move a register source out of R0:R1 (to R2/R3 or a
scratch) before the loop; or load the divisor first.

**Fix complexity:** S
