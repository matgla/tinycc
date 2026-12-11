# Inline asm `teq Rn, Rm` (register form) is rejected: the TEQ case always uses the immediate encoder

**Status:** open · **Severity:** correctness (valid asm rejected) · **Found:** 2026-12-09 (Sonnet review of `thumb_data_processing_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`teq r0, r1` is a valid Thumb-2 instruction (T1, `ea90 0f01` from arm-none-eabi-as with `.syntax unified`); tcc fails
with "instruction cannot be encoded: immediate out of range or invalid operand combination". `teq r0, #5` works.
The register operand is read as `ops[2].e.v`, which shares a union with `reg` (arm-thumb-asm.c:143-152): its low byte
is the register number and the upper bytes are uninitialised, so the error depends on stack contents; with zero upper
bytes `teq r0, r1` would silently assemble as `teq r0, #1`.

## Reproducer
`out/t1.c` (stated output, judge verdict `error` at -O0):
```c
#include <stdio.h>
__attribute__((noinline)) int same(int a, int b)
{
  int r;
  __asm__ volatile("teq %1, %2\n\tite eq\n\tmoveq %0, #1\n\tmovne %0, #0" : "=r"(r) : "r"(a), "r"(b) : "cc");
  return r;
}
int main(void) { printf("%d\n", same(5, 5)); printf("%d\n", same(5, 6)); return 0; }
// expect: 1
// expect: 0
```

| | output |
|---|---|
| expected (stated) | `1` / `0` |
| tcc -O0 (judge) | `t1.c:6: error: instruction cannot be encoded: immediate out of range or invalid operand combination` |
| `__asm__("teq r0, r1")` at -O0 | same error |

## Root cause
Pass: none (inline assembler).
source/backend/arch/arm/thumb/arm-thumb-asm.c:2340-2341 in thumb_generate_opcode_for_data_processing (called from
thumb_data_processing_opcode, 3752): `case TOK_ASM_teq: return th_teq_imm(ops[1].reg, ops[2].e.v, ...)` never tests
the kind of ops[2]; the register encoder `th_teq_reg` (thop_cmp.c:112) exists and is unused.
Missing condition: a register third operand must select th_teq_reg, as `tst` does at 2342-2344.

## Regression lock
none

## Likely fix
Mirror the `tst` case: `if (thumb_operand_is_register(ops[2].type)) return th_teq_reg(ops[1].reg, ops[2].reg,
FLAGS_BEHAVIOUR_SET, shift, encoding);`.

**Fix complexity:** S
