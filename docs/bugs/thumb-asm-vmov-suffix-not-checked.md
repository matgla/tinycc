# ARM inline asm `vmov` ignores its suffix: `vmov.f64 s0, s1` and `vmov.xyz s0, s1` assemble

**Status:** open · **Severity:** accepts invalid program (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `thumb_vmov_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (reading), claude-opus-5-5 (program and verification)

## Summary
`thumb_vmov_opcode` skips a `.suffix` without looking at it, so any suffix, matching the registers or not,
is accepted and the encoding is chosen from the operands alone. GNU as refuses all of these.

## Reproducer
```c
void f(void){ __asm__ volatile("vmov.f64 s0, s1"); }
```
`armv8m-tcc -ccompat -w -O0 -mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16 -c t.c` (any -O level):

| asm | GNU as (`-mcpu=cortex-m33 -mfpu=fpv5-sp-d16`) | tcc |
|-----|-------------------------------------|-----|
| `vmov.f64 s0, s1` | `Error: invalid instruction shape` | no diagnostic, emits `eeb0 0a60` vmov.f32 s0, s1 |
| `vmov.f16 s0, s1` | `Error: invalid instruction shape` | no diagnostic, vmov.f32 s0, s1 |
| `vmov.f64 r0, s1` | `Error: invalid instruction shape` | no diagnostic, `ee10 0a90` vmov r0, s1 |
| `vmov.xyz s0, s1` | `Error: bad instruction` | no diagnostic, vmov.f32 s0, s1 |

## Root cause
Pass: none (inline assembler).
`source/backend/arch/arm/thumb/arm-thumb-asm.c:3042-3046`: `if (tok == '.') { next(); next(); }` drops the
dot and the suffix token unread.

Missing condition: **the suffix is one vmov takes (.f32 with S registers, .f64 with D registers, .32 for the
core-register forms, or none) and matches the operand class**.

## Regression lock
None.

## Likely fix
Keep the suffix token; after the operands are parsed, refuse `.f64` unless both operands are D registers,
`.f32` unless both are S registers, `.f16`/unknown suffixes always (or once `.f16` is supported, map it), with
"invalid instruction shape" as GNU as says.

**Fix complexity:** S
