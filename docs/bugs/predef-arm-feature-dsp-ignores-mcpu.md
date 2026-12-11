# __ARM_FEATURE_DSP / __ARM_FEATURE_SIMD32 are predefined for -mcpu cores without DSP (cortex-m0/m1/m3/m23)

**Status:** open · **Severity:** correctness (wrong predefined macro, every level) · **Found:** 2026-12-10 (Sonnet review of `predef_march_has_dsp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`tcc_predefs_base` asks `predef_march_has_dsp(s1->march_str)` whether to define `__ARM_FEATURE_DSP` and
`__ARM_FEATURE_SIMD32`. It reads only `-march`: with `-mcpu=cortex-m3` and no `-march`, `march_str` is NULL and the
function returns 1, so both macros are defined. The backend takes the architecture from `-mcpu` when `-march` is
absent (arm.c `arm_target_init` -> `thumb_march_for_mcpu`: cortex-m3 -> armv7-m, no DSP), so the predefines and the
target disagree. Code that selects a DSP path on the macro (arm_acle.h intrinsics, CMSIS) is built for a core that
lacks those instructions. Same for cortex-m0/m0plus/m1 (armv6-m) and cortex-m23 (armv8-m.base).

## Reproducer
```
echo | armv8m-tcc -mcpu=cortex-m3 -dM -E - | grep ARM_FEATURE_
echo | arm-none-eabi-gcc -mcpu=cortex-m3 -mthumb -dM -E - | grep -E 'ARM_FEATURE_(DSP|SIMD32)'
```

| | `__ARM_FEATURE_DSP` / `__ARM_FEATURE_SIMD32` |
|---|---|
| arm-none-eabi-gcc -mcpu=cortex-m3 / -m0 / -m23 | not defined |
| arm-none-eabi-gcc -mcpu=cortex-m33 / -m4 | defined |
| armv8m-tcc -mcpu=cortex-m3 / -m0 / -m23 | defined (wrong) |
| armv8m-tcc -march=armv7-m, or -mcpu=cortex-m3 -march=armv7-m | not defined (correct) |

The predefines are made before code generation, so every -O level gets them. The pack's out/mcpu_dsp.c (prints 1 per
defined macro; `-mcpu=cortex-m3` through `#pragma comment(option)`) got the judge verdict `o0` (tcc `1 1`, hosts
`0 0`); the hosts are x86 and never define the ARM macros, so that verdict only agrees with the table above, the
-dM comparison against arm-none-eabi-gcc is the evidence.

## Root cause
Pass: none (preprocessor predefines).
source/frontend/tccpp.c:9277 (`predef_march_has_dsp`: `if (!march) return 1;`), called at tccpp.c:9308 with
`s1->march_str` only; `s1->mcpu_str` is never consulted.
Missing condition: when `-march` is absent, the `-mcpu` core's architecture is the `-march` default (as in
`arm_target_init`) and must decide the DSP predefines.

## Regression lock
none

## Likely fix
In `tcc_predefs_base`, when `march_str` is NULL and `mcpu_str` is set, pass `thumb_march_for_mcpu(mcpu_str, buf, n)`
(it keeps a `+ext` tail) to `predef_march_has_dsp`. Note that the same block also defines `__ARM_ARCH_8M_MAIN__` /
`__ARM_ARCH 8` for every -mcpu/-march (seen above for armv7-m); a fix may want to derive those from the resolved
architecture as well.

**Fix complexity:** S
