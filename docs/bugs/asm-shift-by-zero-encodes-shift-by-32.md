# Inline asm `lsr #0` / `asr #0` / `ror #0` on a register operand assembles as `lsr #32` / `asr #32` / `rrx`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `thop_emit_in`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GNU as and clang assemble `add r0, r1, r2, lsr #0` (also `asr #0`, `ror #0`) as the unshifted `add r0, r1, r2`.
tcc writes the zero into the immediate fields, where it means shift by 32 (LSR, ASR) or RRX (ROR).

## Reproducer
```c
#include <stdio.h>
#include <stdint.h>
#define SH(name, sh) __attribute__((noinline)) uint32_t name(uint32_t a, uint32_t b) { uint32_t r; \
  __asm__ volatile("add %0, %1, %2, " sh : "=r"(r) : "r"(a), "r"(b)); return r; }
SH(add_lsr0, "lsr #0")
SH(add_asr0, "asr #0")
SH(add_ror0, "ror #0")
int main(void) {
  uint32_t a = 0x89abcdf1u, b = 0xf6e5d4c3u;
  printf("%x\n", (unsigned)add_lsr0(a, b));
  printf("%x\n", (unsigned)add_asr0(a, b));
  printf("%x\n", (unsigned)add_ror0(a, b));
  return 0;
}
```
| build | output |
|---|---|
| gcc, clang (C equivalents, `out/asm_shift0.c`) | `8091a2b4` `8091a2b4` `8091a2b4` |
| tcc -O0 | `89abcdf1` `89abcdf0` `851eb852` |

Judge: o0. `out/asm_sh.c` shows the same for `eor` and `sub` with `lsr #0` / `ror #0` (its 6 differing lines
are exactly the `#0` right shifts and rotates; `lsr #32`, `asr #32`, `ror #7` agree). Only -O0 output was compared; the fault is in the assembler path,
not in a pass. `armv8m-tcc -c` + objdump shows `lsr #32`, `asr #32`, `rrx`; `cmp.w r1, r2, lsr #0` likewise
becomes `lsr #32`. `arm-none-eabi-as` emits `eb01 0002` for all three add forms.

The same missing range check silently accepts invalid assembly: `add.w r0,r1,r2,lsl #32` assembles as
`add.w r0,r1,r2`, and `ldr.w r0,[r1,r2,lsl #4]` as `ldr.w r0,[r1,r2]` (clang rejects both).

## Root cause
Pass: none (inline assembler). `source/backend/arch/arm/thumb/thumb.c: thop_emit_in`, lines 806-814, masks `a.shift.value` into the shift
fields; lines 722-735 check only the shift type. `th_shift_imm_normalize` (thumb.c:531) is applied by
`th_mov_reg` and the `th_*_imm` shift emitters, but not on the `th_add_reg` path from `arm-thumb-asm.c:2142` (`th_add_reg` in
`thop_alu_reg.c`).

Missing condition: an immediate shift is normalized (right shift or rotate by 0 means LSL #0) and its amount
fits the variant's shift fields before it is encoded.

## Regression lock
None.

## Likely fix
In `thop_emit_in`, for `shift.mode == THUMB_SHIFT_IMMEDIATE`, call `th_shift_imm_normalize` on `a.shift`
(skip the variant or fail when it returns false) and reject a value wider than the shape's imm2/imm3 fields.
Check first that no caller passes an already-encoded 0 meaning 32.

**Fix complexity:** S
