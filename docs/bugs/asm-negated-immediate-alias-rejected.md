# Inline asm refuses immediates GNU as encodes through the complementary instruction (`add r0, r1, #-4`, `mov r0, #-2`, `and r0, r1, #0xffffff00`)

**Status:** ready to verify · **Severity:** rejects valid program · **Found:** 2026-12-13 (Sonnet review of `thumb_generate_opcode_for_data_processing`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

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

## Fix (ready to verify)

- Problem: `thumb_generate_opcode_for_data_processing` and `thumb_process_generic_data_op` handed an
  immediate only to the encoder of the written mnemonic, so an immediate that only the complementary
  instruction can hold ended the compile with "instruction cannot be encoded" — `add r0, r1, #-4`,
  `add sp, #-8`, `mov r0, #-2`, `and r0, r1, #0xffffff00`, `cmp r0, #-5`, `adc r0, r1, #-2` and the
  rest of the list above.
- Change: `th_generic_op_data` gained the pair (`generate_imm_alias_opcode` +
  `generate_imm_alias_complement`) and `thumb_data_proc_imm()` now tries the primary encoder and, only
  when it answers size 0, the paired encoder with the transformed immediate: negation for `add`/`sub`
  (both spellings and the SP forms) and `cmp`/`cmn`, bitwise complement for `adc`/`sbc`, `mov`/`mvn`,
  `and`/`bic` and `orr`/`orn` (`SBC Rd,Rn,#imm` is `Rn - imm + C - 1 = Rn + ~imm + C`; MVN/BIC/ORN
  complement their immediate operand in the encoding itself). `movw` is excluded (its 16-bit field is
  not a complemented one — gas refuses `movw r0, #-2` too), and `rsb`, `eor`, `tst` have no pair, as
  gas refuses them too. The flags behaviour is the one the written mnemonic asked for, so `adds` still
  sets flags and `add` still does not. Emitted encodings were compared with `arm-none-eabi-as
  -mcpu=cortex-m33`: `sub.w/add.w #4`, `sub.w #200`, `sub.w r3,sp,#8`, `mvn.w #1`, `mvn.w #0xff`,
  `bic.w/and.w #0xff`, `orn/orr.w #0xff`, `sbc.w/adc.w #1`, `cmn.w/cmp.w #5` match byte for byte;
  tcc keeps its shorter forms where it has them (`sub sp,#8` vs `sub.w sp,sp,#8`, `cmp #5` vs
  `cmp.w`, `subs/adds` T16 vs `.W`, `movs #0xff` vs `movs.w`) and leaves the flags alone for `mvn`
  where gas sets them with `movs.w`.
- Test: `tests/ir_tests/1010_asm_negated_immediate_alias.c` (fails on the unfixed compiler at -O0,
  -O1, -O2 and -Os: `1010_asm_negated_immediate_alias.c:41: error: instruction cannot be encoded:
  immediate out of range or invalid operand combination`, the report's reproducer; passes on the fixed
  compiler at all four). It also checks the flags identity (`adds r,a,#-4` == `subs r,a,#4` in value
  and carry, `cmp #V` keeps C = (a >= V), `cmn #V` keeps C = carry of a+V) and keeps the already
  correct shapes (`add #4`, `add #-1`, `and #0xff`, `orn #0xff`, `cmp #-1`, `rsb #5`, `eor #0xff`)
  encoded as written. Because the base rejects the program instead of producing a wrong value,
  `bench/basecheck.py` prints `base: ERROR` rather than `base: FAIL`, and finish.py's summary says
  "NOT FAILING ON THE BASE" for it — the compile error is the failure.
- Code size: finish.py — `-O1 7293692 -> 7293692 (+0)`, `-O2 6218454 -> 6218454 (+0)`,
  `-Os 6057684 -> 6057684 (+0)`, smaller 0, bigger 0, "no function grew". The fix only adds a second
  encoder call where the first one answered size 0, so no program that compiled before is encoded
  differently. IR suite 19834 passed / 2 xfailed (both pre-existing), golden IR ok, ASan+LSan suite
  19759 passed.
- Not covered: `addw`/`subw` (the `.w`-only spellings, reached through `th_addw()`/`th_subw()` in the
  same switch case) still refuse a negative immediate while gas assembles `addw r0, r1, #-8` as
  `subw #8` — reported as `docs/bugs/asm-addw-negative-immediate-rejected.md`. Nothing else known.
