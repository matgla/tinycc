# lib/fp/arm/vfpv5-dp/conv.c

## `__aeabi_d2iz`

- hash: efa7b7b2e9
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Converts a soft-ABI `double` argument `a` to signed 32-bit `int` via VFP `vcvt.s32.f64`.

**Needs.**
1. Target has VFPv5 double-precision (`vcvt.s32.f64` enabled); `d0`/`s0` are scratch.
2. `a_lo` and `a_hi` hold the low and high 32-bit words of `double a` (little-endian).

**Checked by.**
1. Built only under `FPU=vfpv5-dp` (`lib/fp/Makefile`); verified with `armv8m-tcc -mfpu=fpv5-d16 -mfloat-abi=soft -O1 -c` (`vmov d0, r0, r1; vcvt.s32.f64 s0, d0; vmov r0, s0`).
2. L12–13 (`*(uint32_t *)&a`, `*((uint32_t *)&a + 1)`).

**Tried.**  Compiled `conv.c` with `armv8m-tcc -mfpu=fpv5-d16 -mfloat-abi=soft -O1 -c` and inspected `arm-none-eabi-objdump -d` output.

**Open.**  Not executed on a VFPv5-DP target/QEMU (QEMU `mps2-an505` is Cortex-M33 without double-precision VFP).

## `__aeabi_d2uiz`

- hash: c785833e38
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Converts a soft-ABI `double` argument `a` to unsigned 32-bit `unsigned int` via VFP `vcvt.u32.f64`.

**Needs.**
1. Target has VFPv5-DP; `a_lo` and `a_hi` hold the low and high 32-bit words of `double a`.

**Checked by.**
1. L26–30 (`*(uint32_t *)&a`, `*((uint32_t *)&a + 1)`, `vmov d0, r0, r1; vcvt.u32.f64 s0, d0; vmov r0, s0`).

**Tried.**  Compiled and inspected disassembly (`armv8m-tcc -mfpu=fpv5-d16 -mfloat-abi=soft -O1 -c`).

**Open.**  Not executed on a VFPv5-DP target.

## `__aeabi_i2d`

- hash: 473be11e2e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Converts signed 32-bit `int a` to soft-ABI `double` via VFP `vcvt.f64.s32`.

**Needs.**
1. Target has VFPv5-DP; `vmov %0, %1, d0` writes low word to `r0` and high word to `r1`, reassembled into `double` return value.

**Checked by.**
1. L40–52; verified disassembly (`vmov s0, r0; vcvt.f64.s32 d0, s0; vmov r0, r1, d0` -> `str`/`ldrd r0, r1`).

**Tried.**  Compiled and inspected disassembly (`armv8m-tcc -mfpu=fpv5-d16 -mfloat-abi=soft -O1 -c`).

**Open.**  Not executed on a VFPv5-DP target.

## `__aeabi_ui2d`

- hash: 8a0aa9db29
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Converts unsigned 32-bit `unsigned int a` to soft-ABI `double` via VFP `vcvt.f64.u32`.

**Needs.**
1. Target has VFPv5-DP; `vmov %0, %1, d0` writes low word to `r0` and high word to `r1`, reassembled into `double`.

**Checked by.**
1. L61–72; verified disassembly (`vmov s0, r0; vcvt.f64.u32 d0, s0; vmov r0, r1, d0`).

**Tried.**  Compiled and inspected disassembly (`armv8m-tcc -mfpu=fpv5-d16 -mfloat-abi=soft -O1 -c`).

**Open.**  Not executed on a VFPv5-DP target.

## `__aeabi_f2d`

- hash: e1750a047e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Converts soft-ABI `float a` to soft-ABI `double` via VFP `vcvt.f64.f32`.

**Needs.**
1. Target has VFPv5-DP; `a` fits in one 32-bit `"r"` register (`s0`), and `(r0, r1)` reconstructs the returned `double`.

**Checked by.**
1. L81–92; verified disassembly (`vmov s0, r0; vcvt.f64.f32 d0, s0; vmov r0, r1, d0`).

**Tried.**  Compiled and inspected disassembly (`armv8m-tcc -mfpu=fpv5-d16 -mfloat-abi=soft -O1 -c`).

**Open.**  Not executed on a VFPv5-DP target.

## `__aeabi_d2f`

- hash: a90160c139
- status: draft
- report: vfpv5-dp-aeabi-d2f-drops-high-word.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Attempts to convert soft-ABI `double a` to soft-ABI `float` via VFP `vcvt.f32.f64`.

**Needs.**
1. `%1` must receive the low 32 bits of `a` and `%2` must receive the high 32 bits of `a` (not `a` passed twice as a single-register `"r"` operand).

**Checked by.**
1. NOTHING: L109 passes `: "r"(a), "r"(a)` instead of splitting `a_lo`/`a_hi` (`*(uint32_t *)&a`, `*((uint32_t *)&a + 1)`).

**Tried.**  Compiled with `armv8m-tcc -mfpu=fpv5-d16 -mfloat-abi=soft -O1 -c` and disassembled: emits `mov r2, r0; mov r3, r1; mov r1, r2; vmov d0, r0, r1` — discarding `r1` (the high 32 bits of `a`) and duplicating the low 32 bits into both halves of `d0`. Filed as `vfpv5-dp-aeabi-d2f-drops-high-word.md`.

**Open.**  Bug filed (`vfpv5-dp-aeabi-d2f-drops-high-word.md`).

## `__aeabi_f2iz`

- hash: 5ead9bdbd5
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Converts soft-ABI `float a` to signed 32-bit `int` via VFP `vcvt.s32.f32`.

**Needs.**
1. Target has VFP; `"r"(a)` passes 32-bit `float` bits in one GPR and `vcvt.s32.f32` converts `s0` to `int32_t`.

**Checked by.**
1. L112–116; verified disassembly (`vmov s0, r0; vcvt.s32.f32 s0, s0; vmov r0, s0`).

**Tried.**  Compiled and inspected disassembly (`armv8m-tcc -mfpu=fpv5-d16 -mfloat-abi=soft -O1 -c`).

**Open.**  Not executed on a VFPv5-DP target.

## `__aeabi_f2uiz`

- hash: 9df8fb9b57
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Converts soft-ABI `float a` to unsigned 32-bit `unsigned int` via VFP `vcvt.u32.f32`.

**Needs.**
1. Target has VFP; `"r"(a)` passes 32-bit `float` bits in one GPR and `vcvt.u32.f32` converts `s0` to `uint32_t`.

**Checked by.**
1. L124–128; verified disassembly (`vmov s0, r0; vcvt.u32.f32 s0, s0; vmov r0, s0`).

**Tried.**  Compiled and inspected disassembly (`armv8m-tcc -mfpu=fpv5-d16 -mfloat-abi=soft -O1 -c`).

**Open.**  Not executed on a VFPv5-DP target.

## `__aeabi_i2f`

- hash: d30ec57586
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Converts signed 32-bit `int a` to soft-ABI `float` via VFP `vcvt.f32.s32`.

**Needs.**
1. Target has VFP; `vcvt.f32.s32` converts `s0` to `float` and returns its bits via `vmov r0, s0`.

**Checked by.**
1. L136–140; verified disassembly (`vmov s0, r0; vcvt.f32.s32 s0, s0; vmov r0, s0`).

**Tried.**  Compiled and inspected disassembly (`armv8m-tcc -mfpu=fpv5-d16 -mfloat-abi=soft -O1 -c`).

**Open.**  Not executed on a VFPv5-DP target.

## `__aeabi_ui2f`

- hash: 5d0413d8a4
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Converts unsigned 32-bit `unsigned int a` to soft-ABI `float` via VFP `vcvt.f32.u32`.

**Needs.**
1. Target has VFP; `vcvt.f32.u32` converts `s0` to `float` and returns its bits via `vmov r0, s0`.

**Checked by.**
1. L148–152; verified disassembly (`vmov s0, r0; vcvt.f32.u32 s0, s0; vmov r0, s0`).

**Tried.**  Compiled and inspected disassembly (`armv8m-tcc -mfpu=fpv5-d16 -mfloat-abi=soft -O1 -c`).

**Open.**  Not executed on a VFPv5-DP target.
