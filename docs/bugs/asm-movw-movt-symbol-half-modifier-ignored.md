# Inline asm ignores `:upper16:` / `:lower16:` of a symbol: `movw` loads the low half, `movt` the high half

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (Sonnet review of `thumb_generate_opcode_for_data_processing`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

## Summary
`movw r0, #:upper16:sym` and `mov r0, #:upper16:sym` are accepted and emitted with `R_ARM_THM_MOVW_ABS_NC`, so the
register gets the low 16 bits of the address. LLVM (`clang --target=arm-none-eabi -mcpu=cortex-m33`) assembles
`movw r0, #:upper16:v` with `R_ARM_THM_MOVT_ABS` (the high half). GNU as refuses it (":upper16: not allowed in this
instruction"). Either is acceptable; silently giving the other half is not.

## Reproducer
`out/upper16.c`, run through `judge` (verdict `o0`):

```c
// expect: movw 1
// expect: mov 1
#include <stdio.h>
int var_u16 = 3;
__attribute__((noinline)) unsigned up_movw(void)
{
  unsigned r;
  __asm__ volatile("movw %0, #:upper16:var_u16" : "=r"(r));
  return r;
}
__attribute__((noinline)) unsigned up_mov(void)
{
  unsigned r;
  __asm__ volatile("mov %0, #:upper16:var_u16" : "=r"(r));
  return r;
}
int main(void)
{
  unsigned a = (unsigned)(__UINTPTR_TYPE__)&var_u16;
  printf("movw %d\n", up_movw() == (a >> 16));
  printf("mov %d\n", up_mov() == (a >> 16));
  return 0;
}
```

Stated output `movw 1 / mov 1`; tcc prints `movw 0 / mov 0` at -O0, -O1, -O2 and -Os. (GNU as and clang both refuse
the `mov` spelling; clang accepts the `movw` one.) `armv8m-tcc -c` of the one-line `movw r0, #:upper16:v` shows
`R_ARM_THM_MOVW_ABS_NC v`; clang shows `R_ARM_THM_MOVT_ABS v`.

## Root cause
`source/backend/arch/arm/thumb/arm-thumb-asm.c`: the operand parser returns `OP_IM32SYM` for both `:lower16:` and
`:upper16:` and does not keep `half`. `thumb_generate_opcode_for_data_processing` (mov/movw case, line 2624-2627)
always emits `R_ARM_THM_MOVW_ABS_NC`;
`thumb_movt_opcode` (line 3945) always emits `R_ARM_THM_MOVT_ABS`.

Missing condition: the half named by the operand modifier must select the relocation (or `:upper16:` on movw/mov must be refused).

The mirror case is confirmed by object code: `movt r0, #:lower16:v` gives `R_ARM_THM_MOVT_ABS v` (the high half).
clang emits `R_ARM_THM_MOVW_ABS_NC` there; GNU as refuses it (":lower16: not allowed in this instruction").

## Regression lock
none

## Likely fix
Keep `half` in the operand; in the mov/movw case either `tcc_error` for `half == 1` (GNU as) or emit
`R_ARM_THM_MOVT_ABS` (LLVM). Do the matching check in `thumb_movt_opcode`.

**Fix complexity:** S
