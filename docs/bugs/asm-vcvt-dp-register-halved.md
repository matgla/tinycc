# `th_vcvt_convert` halves double-precision register numbers in `vcvt.f64.f32` and `vcvt.f32.f64`

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-16 (group review of `th_vcvt_convert`) · **Reported by:** Antigravity, 2026-12-16

## Summary

In `source/backend/arch/arm/thumb/thop_vfp.c:th_vcvt_convert`, the `f64 <- f32` and `f32 <- f64` branches pass `vd / 2` to `th_vcvt_float_to_double` (line 476) and `vm / 2` to `th_vcvt_double_to_float` (line 480). Its caller `thumb_vcvt_opcode` (`arm-thumb-asm.c:3702-3706`) gets `vd` and `vm` from `asm_parse_vfp_regvar(tok, 1)` (`arm-thumb-asm.c:1448-1449`), which already returns the `0..15` double-precision register index (`d0..d15`), and `vcvt_fd_emit` / `vcvt_df_emit` (`thop_vfp.c:170-188`) also expect `0..15` (`D = (reg >> 4) & 1`, `V = reg & 0xf`). Consequently, any `vcvt.f64.f32 dN, sM` or `vcvt.f32.f64 sM, dN` with `N >= 1` silently encodes `d(N / 2)` instead of `dN` (`d1` becomes `d0`, `d2`/`d3` become `d1`, ..., `d14`/`d15` become `d7`).

## Reproducer

`out/vcvt_dp_reg.c` (`// float-abi: hard`):

```c
// float-abi: hard
// expect: 0x3ff00000 0x40200000
#include <stdio.h>
#include <stdint.h>

__attribute__((noinline)) static uint32_t dp_conv(float x) {
  uint32_t hi = 0;
  __asm__ volatile(".fpu fpv5-d16\n\t"
                   "vmov s0, %1\n\t"
                   "vcvt.f64.f32 d2, s0\n\t"
                   "vmov %0, s5"
                   : "=r"(hi)
                   : "r"(x)
                   : "s0", "d2");
  return hi;
}

__attribute__((noinline)) static uint32_t dp_to_sp(double d) {
  uint32_t r = 0;
  uint32_t bits[2];
  __builtin_memcpy(bits, &d, 8);
  __asm__ volatile(".fpu fpv5-d16\n\t"
                   "vmov d2, %1, %2\n\t"
                   "vcvt.f32.f64 s0, d2\n\t"
                   "vmov %0, s0"
                   : "=r"(r)
                   : "r"(bits[0]), "r"(bits[1])
                   : "d2", "s0");
  return r;
}

__attribute__((noinline)) static void dp_int_check(void) {
  __asm__ volatile(".fpu fpv5-d16\n\t"
                   "vcvt.s32.f64 s1, d9\n\t"
                   "vcvt.u32.f64 s1, d9\n\t"
                   "vcvt.f64.s32 d9, s1\n\t"
                   "vcvt.f64.u32 d9, s1"
                   :
                   :
                   : "s1", "d9");
}

int main(void) {
  dp_int_check();
  printf("0x%08x 0x%08x\n", dp_conv(1.0f), dp_to_sp(2.5));
  return 0;
}
```

Note on execution: QEMU `mps2-an505` (Cortex-M33, single-precision FPv5-SP only) traps on any double-precision VFP instruction (including `d0`), so `DIR/judge` reports `o0` (`tcc -O0 (1, '')` vs `host (0, '0x3ff00000 0x40200000\n')`). The misencoded instructions are directly observed by compiling with `armv8m-tcc -c` and disassembling against `arm-none-eabi-gcc`:

```bash
./armv8m-tcc -ccompat -fno-pic -mno-sb-relative-got -mfloat-abi=hard -mfpu=fpv5-sp-d16 -I tests/ir_tests/qemu/mps2-an505/libs/newlib/newlib/libc/include -O0 -c out/vcvt_dp_reg.c -o /tmp/vdp.o
arm-none-eabi-objdump -d /tmp/vdp.o
```

| instruction in source | `arm-none-eabi-gcc` (`-mcpu=cortex-m7 -mfpu=fpv5-d16`) | `armv8m-tcc` (`-O0`..`-Os`) |
|---|---|---|
| `vcvt.f64.f32 d2, s0` | `eeb7 2ac0` (`vcvt.f64.f32 d2, s0`) | `eeb7 1ac0` (`vcvt.f64.f32 d1, s0`) |
| `vcvt.f32.f64 s0, d2` | `eeb7 0bc2` (`vcvt.f32.f64 s0, d2`) | `eeb7 0bc1` (`vcvt.f32.f64 s0, d1`) |
| `vcvt.s32.f64 s1, d9` | `eefd 0bc9` (`vcvt.s32.f64 s1, d9`) | `eefd 0bc9` (`vcvt.s32.f64 s1, d9`) |
| `vcvt.f64.s32 d9, s1` | `eeb8 9be0` (`vcvt.f64.s32 d9, s1`) | `eeb8 9be0` (`vcvt.f64.s32 d9, s1`) |

## Root cause

Pass: none (inline assembler). `source/backend/arch/arm/thumb/thop_vfp.c:th_vcvt_convert`, lines 476 and 480:

```c
  else if (strcmp(dest_type, "f64") == 0 && strcmp(src_type, "f32") == 0)
  {
    return th_vcvt_float_to_double(vd / 2, vm);
  }
  else if (strcmp(dest_type, "f32") == 0 && strcmp(src_type, "f64") == 0)
  {
    return th_vcvt_double_to_float(vd, vm / 2);
  }
```

Unlike the `f64 <-> {s32,u32}` branches above them (lines 462-473), which pass `vd` and `vm` unchanged to `th_vcvt_fp_int`, these two branches divide the double-precision register index by 2 even though `thumb_vcvt_opcode` already passes a `0..15` D-register number and `vcvt_fd_emit` / `vcvt_df_emit` expect `0..15`.

Missing condition: `th_vcvt_convert` must pass the `0..15` double-precision register index (`vd` for `f64.f32`, `vm` for `f32.f64`) without dividing by 2.

## Regression lock

None (`tests/thumb/armv8m/test_vfp.S` only tests `d0`, where `0 / 2 == 0`).

## Likely fix

Remove `/ 2` in `source/backend/arch/arm/thumb/thop_vfp.c` lines 476 and 480:

```c
  else if (strcmp(dest_type, "f64") == 0 && strcmp(src_type, "f32") == 0)
  {
    return th_vcvt_float_to_double(vd, vm);
  }
  else if (strcmp(dest_type, "f32") == 0 && strcmp(src_type, "f64") == 0)
  {
    return th_vcvt_double_to_float(vd, vm);
  }
```

**Fix complexity:** S
