# Inline asm refuses immediates GNU as encodes through the complementary instruction (`add r0, r1, #-4`, `mov r0, #-2`, `and r0, r1, #0xffffff00`)

**Status:** open · **Severity:** rejects valid program · **Found:** 2026-12-13 (Sonnet review of `thumb_generate_opcode_for_data_processing`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When an immediate does not fit but its negation or complement does, GNU as emits the paired instruction. tcc passes
the value to the one encoder of the written mnemonic and stops with "instruction cannot be encoded".

## Reproducer
```c
#include <stdio.h>
// expect: 6
__attribute__((noinline)) static int f(int a)
{
  int r;
  __asm__ volatile("add %0, %1, #-4" : "=&r"(r) : "r"(a) : "r2", "r3", "cc");
  return r;
}
int main(void) { printf("%d\n", f(10)); return 0; }
```
Judge verdict `error` at -O0 (`out/addneg.c`): `error: instruction cannot be encoded`. Also `out/movneg.c`
(`mov %0, #-2`) and `out/andinv.c` (`and %0, %1, #0xffffff00`). The assembler does not depend on the -O level.

Refused by armv8m-tcc, accepted by arm-none-eabi-as: `add`/`adds`/`sub` `#-4` (-> `sub`/`add`), `add sp, #-8`,
`add r0, #-200`, `mov r0, #-2` (-> `mvn`), `and #0xffffff00` (-> `bic`), `bic #0xffffff00` (-> `and`),
`orr #0xffffff00` (-> `orn`), `orn #0xffffff00` (-> `orr`), `adc #-2` (-> `sbc`), `sbc #-2` (-> `adc`),
`mov r0, #0xffffff00` (-> `mvn`), `mvn r0, #0xffffff00` (-> `mov`), `cmp r0, #-5` (-> `cmn`), `cmn r0, #-5` (-> `cmp`).
GNU as itself refuses `rsb #-5`, `eor #0xffffff00` and `tst #0xffffff00`: they have no pair. `cmp r0, #-1` works because -1 is itself a
modified immediate.

## Root cause
Pass: none (inline assembler).
`source/backend/arch/arm/thumb/arm-thumb-asm.c:thumb_generate_opcode_for_data_processing` (2108-2413) and
`thumb_process_generic_data_op` (1947-1948): an immediate goes only to the written mnemonic's encoder; no caller tries
the negated (add/sub, cmp/cmn, adc/sbc) or inverted (mov/mvn, and/bic, orr/orn) pair.

Missing condition: an immediate that only the complementary instruction can hold must be encoded with that instruction.

## Regression lock
none

## Likely fix
In the assembler only: if the encoder returns size 0 for an immediate, retry with the paired encoder and `-imm` or
`~imm` (keeping the flag behaviour).

**Fix complexity:** M
