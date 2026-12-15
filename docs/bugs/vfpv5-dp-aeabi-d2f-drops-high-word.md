# `lib/fp/arm/vfpv5-dp/conv.c`: `__aeabi_d2f` passes `(a, a)` as `"r"` inputs, discarding the high 32 bits of `double a`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-15 (function review of `grp_conv____aeabi_d2iz_10`) · **Reported by:** Antigravity

## Summary

In `lib/fp/arm/vfpv5-dp/conv.c` (`FPU=vfpv5-dp` in `lib/Makefile`), `__aeabi_d2f(double a)` passes `: "r"(a), "r"(a)` to `vmov d0, %1, %2` instead of splitting `a` into `a_lo` and `a_hi` as `__aeabi_d2iz` and `__aeabi_d2uiz` do. When compiled with `armv8m-tcc -mfpu=fpv5-d16 -mfloat-abi=soft -O1 -c`, `__aeabi_d2f` copies `r0` (low word) into `r1`, overwriting the high word, and executes `vmov d0, r0, r1` with `(a_lo, a_lo)`.

## Reproducer

Command:
```bash
./libs/tinycc/armv8m-tcc -ccompat -mfpu=fpv5-d16 -mfloat-abi=soft -Ilibs/tinycc/include -Ilibs/tinycc/lib/fp/include -O1 -c libs/tinycc/lib/fp/arm/vfpv5-dp/conv.c -o /tmp/vfp5_conv.o
arm-none-eabi-objdump -d /tmp/vfp5_conv.o
```

Disassembly of `__aeabi_d2f`:
```asm
000000a2 <__aeabi_d2f>:
  a2: 4602       mov r2, r0
  a4: 460b       mov r3, r1
  a6: 4611       mov r1, r2
  a8: ec41 0b10  vmov d0, r0, r1
  ac: eeb7 0bc0  vcvt.f32.f64 s0, d0
  b0: ee10 0a10  vmov r0, s0
  b4: 4770       bx lr
```

## Root cause

`lib/fp/arm/vfpv5-dp/conv.c:105-109`: `"vmov d0, %1, %2 ... : \"=r\"(result) : \"r\"(a), \"r\"(a)"`. A 64-bit `double` passed with `"r"` gives a single-register operand holding the low 32 bits of `a`, so both `%1` and `%2` resolve to `a_lo` and the high 32 bits (`r1`) are never moved into `d0`.

## Regression lock

None.

## Likely fix

Split `a` into `a_lo = *(uint32_t *)&a` and `a_hi = *((uint32_t *)&a + 1)` and pass `: "r"(a_lo), "r"(a_hi)`, matching `__aeabi_d2iz` and `__aeabi_d2uiz` in the same file.

**Fix complexity:** S
