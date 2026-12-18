# Inline asm `vcvta`/`vcvtn`/`vcvtp`/`vcvtm` clears the `D` bit, writing to `s(N-1)` for any odd destination S-register

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-16 (group review of `thumb_vcvt_opcode`) · **Reported by:** Antigravity, 2026-12-16

## Summary

In `thumb_vcvt_opcode`, the ARMv8 directed-rounding `vcvt{a,n,p,m}.{s32,u32}.{f32,f64}` path rebuilds the 32-bit opcode with `(result.opcode & ~0xffff0000u & ~(1u << 7)) | 0xfebc0000u | ...`. Clearing the entire upper halfword (`~0xffff0000u`) discards bit 22 (`D`, the LSB of the destination S-register number `Vd:D`). Every odd destination S-register (`s1`, `s3`, ..., `s31`) silently writes its result to the preceding even register (`s0`, `s2`, ..., `s30`) instead.

## Reproducer

`out/vcvt_odd_sreg.c` (judge verdict `o0`, `// float-abi: hard`):

```c
// float-abi: hard
// expect: 100 3
// expect: 100 -4
// expect: 200 2
// expect: 300 -4
#include <stdio.h>
#include <string.h>

__attribute__((noinline)) static void check_vcvta_s1(float x) {
  int s0_bits = 0, s1_val = 0, x_bits = 0;
  memcpy(&x_bits, &x, 4);
  __asm__ volatile(
      "vmov s0, %2\n\t"
      "vmov s1, %3\n\t"
      "vcvta.s32.f32 s1, s0\n\t"
      "vmov %0, s0\n\t"
      "vmov %1, s1"
      : "=&r"(s0_bits), "=&r"(s1_val)
      : "r"(x), "r"(100)
      : "s0", "s1");
  printf("%d %d\n", s0_bits == x_bits ? 100 : -1, s1_val);
}

__attribute__((noinline)) static void check_vcvtn_s1(float x) {
  int s0_bits = 0, s1_val = 0, x_bits = 0;
  memcpy(&x_bits, &x, 4);
  __asm__ volatile(
      "vmov s0, %2\n\t"
      "vmov s1, %3\n\t"
      "vcvtn.s32.f32 s1, s0\n\t"
      "vmov %0, s0\n\t"
      "vmov %1, s1"
      : "=&r"(s0_bits), "=&r"(s1_val)
      : "r"(x), "r"(100)
      : "s0", "s1");
  printf("%d %d\n", s0_bits == x_bits ? 100 : -1, s1_val);
}

__attribute__((noinline)) static void check_vcvtp_s3(float x) {
  int s2_val = 0, s3_val = 0;
  __asm__ volatile(
      "vmov s0, %2\n\t"
      "vmov s2, %3\n\t"
      "vcvtp.s32.f32 s3, s0\n\t"
      "vmov %0, s2\n\t"
      "vmov %1, s3"
      : "=&r"(s2_val), "=&r"(s3_val)
      : "r"(x), "r"(200)
      : "s0", "s2", "s3");
  printf("%d %d\n", s2_val, s3_val);
}

__attribute__((noinline)) static void check_vcvtm_s5(float x) {
  int s4_val = 0, s5_val = 0;
  __asm__ volatile(
      "vmov s0, %2\n\t"
      "vmov s4, %3\n\t"
      "vcvtm.s32.f32 s5, s0\n\t"
      "vmov %0, s4\n\t"
      "vmov %1, s5"
      : "=&r"(s4_val), "=&r"(s5_val)
      : "r"(x), "r"(300)
      : "s0", "s4", "s5");
  printf("%d %d\n", s4_val, s5_val);
}

int main(void) {
  check_vcvta_s1(2.6f);
  check_vcvtn_s1(-3.6f);
  check_vcvtp_s3(1.9f);
  check_vcvtm_s5(-3.1f);
  return 0;
}
```

| build | output |
|---|---|
| expected (ARMv8-M QEMU / stated) | `100 3` / `100 -4` / `200 2` / `300 -4` |
| tcc -O0, -O1, -O2, -Os | `-1 100` / `-1 100` / `2 0` / `-4 0` |

Disassembly (`armv8m-tcc -ccompat -c -O2 -mfloat-abi=hard -mfpu=fpv5-sp-d16`):
- `vcvta.s32.f32 s1, s0` emits `febc 0ac0` (`vcvta.s32.f32 s0, s0`; GNU `as` emits `fefc 0ac0`)
- `vcvtn.s32.f32 s1, s0` emits `febd 0ac0` (`vcvtn.s32.f32 s0, s0`; GNU `as` emits `fefd 0ac0`)
- `vcvtp.s32.f32 s3, s0` emits `febe 1ac0` (`vcvtp.s32.f32 s2, s0`; GNU `as` emits `fefe 1ac0`)
- `vcvtm.s32.f32 s5, s0` emits `febf 2ac0` (`vcvtm.s32.f32 s4, s0`; GNU `as` emits `feff 2ac0`)

## Root cause

Pass: none (inline assembler). `source/backend/arch/arm/thumb/arm-thumb-asm.c:thumb_vcvt_opcode`, line 3765:

```c
result.opcode = (result.opcode & ~0xffff0000u & ~(1u << 7)) | 0xfebc0000u | (rm << 16) |
                (is_signed ? (1u << 7) : 0u);
```

`th_vcvt_convert` encodes `D = vd & 1` at bit 22 (`0x00400000u`). Masking with `~0xffff0000u` clears bit 22 along with the fixed upper opcode bits.

Missing condition: the directed-rounding rewrite must preserve the destination register's `D` bit (bit 22, `0x00400000u`) from `result.opcode`.

## Regression lock

None.

## Likely fix

Preserve bit 22 when building the directed-rounding opcode in `source/backend/arch/arm/thumb/arm-thumb-asm.c:3765`:

```c
result.opcode = (result.opcode & 0x0040ff7fu) | 0xfebc0000u | (rm << 16) |
                (is_signed ? (1u << 7) : 0u);
```

**Fix complexity:** S
