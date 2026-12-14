# Inline asm `movw r0, #:lower16:X` / `movt r0, #:upper16:X` is refused: "bad expression syntax [:]"

**Status:** open · **Severity:** rejects valid program · **Found:** 2026-12-13 (Sonnet review of `thumb_generate_opcode_for_data_processing`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The ARM operand parser hands `:lower16:` to the generic expression parser. The operator GNU as uses to build a
32-bit constant or address with `movw`/`movt` is not implemented.

## Reproducer
```c
#include <stdio.h>
// expect: 9030
__attribute__((noinline)) static int f(int a)
{
  int r;
  __asm__ volatile("movw %0, #:lower16:0x12345\n\t" "add %0, %0, %1" : "=&r"(r) : "r"(a) : "r2", "r3", "cc");
  return r;
}
int main(void) { printf("%d\n", f(1)); return 0; }
```
Judge verdict `error` at -O0 (`out/lower.c`): `bad expression syntax [:]`. The assembler does not
depend on the -O level. `out/v_halves.c` (a `movw`/`movt` pair over a constant and over `%c1` of a static variable) is
refused the same way. Assembled alone:

| source | armv8m-tcc | arm-none-eabi-as |
|---|---|---|
| `movw r0, #:lower16:0x12345` | error: bad expression syntax [:] | `f242 3045` |
| `movt r0, #:upper16:0x12345` | same error | `f2c0 0001` |
| `movw r0, #:lower16:ext` | same error | `f240 0000` + `R_ARM_THM_MOVW_ABS_NC ext` |
| `movt r0, #:upper16:ext` | same error | `f2c0 0000` + `R_ARM_THM_MOVT_ABS ext` |

## Root cause
Pass: none (inline assembler).
`source/backend/arch/arm/thumb/arm-thumb-asm.c:parse_operand` (1332): after `#` (1473-1477) it calls `asm_expr` directly (1478);
no `:lower16:` / `:upper16:` prefix is recognised (no match for either name in that file or `tccasm.c`).

Missing condition: the `:lower16:` and `:upper16:` operand prefixes must be accepted.

## Regression lock
none

## Likely fix
Parse the prefix in `parse_operand` (movw goes through `thumb_generate_opcode_for_data_processing`, movt through
`thumb_movt_opcode`); for a constant take the half, for a symbol emit `R_ARM_THM_MOVW_ABS_NC` /
`R_ARM_THM_MOVT_ABS`.

**Fix complexity:** M
