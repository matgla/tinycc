# Inline asm refuses a negative immediate on the wide-only spellings `addw`/`subw` (`addw r0, r1, #-8`), which arm-none-eabi-as encodes as `subw #8`

**Status:** open · **Severity:** rejects valid program · **Found:** 2026-12-14 (while fixing `docs/bugs/asm-negated-immediate-alias-rejected.md`; the pair was deliberately not extended to `addw`/`subw`, and the shape was then checked against arm-none-eabi-as) · **Reported by:** Qwen3.8-Flash-Next IQ3_XXS

## Summary

`docs/bugs/asm-negated-immediate-alias-rejected.md` is fixed for `add`/`adds`/`sub`/`subs`
(including the SP forms), `cmp`/`cmn`, `adc`/`sbc`, `mov`/`mvn`, `and`/`bic` and `orr`/`orn`.
The same switch case still routes the `.w`-only spellings straight to `th_addw()` / `th_subw()`
before the complementary-encoder retry, so the negated immediate is never tried for them:

```
$ arm-none-eabi-as -mcpu=cortex-m33 -mthumb   # addw r0, r1, #-8
   0:  f2a1 0008   subw    r0, r1, #8          accepted
$ ./armv8m-tcc -ccompat -mcpu=cortex-m33 -mthumb -O0 -c addw.c -o /dev/null
addw.c:1: error: instruction cannot be encoded: immediate out of range or invalid operand combination
```

`subw r0, r1, #-8` is refused too, where gas emits `addw r0, r1, #8` (`f201 0008`).  Same for the
SP form `addw r0, sp, #-8` (gas: `subw r0, sp, #8`).  The assembler does not depend on the -O level.

## Reproducer

```c
// out/addw_neg.c, -O0 (and every other level)
__attribute__((noinline)) void f(int a)
{
  (void)a;
  __asm__ volatile("addw r0, r1, #-8" : : : "cc");
}
```

Refused; `addw r0, r1, #8` and `subw r0, r1, #8` assemble fine, so only the negative form is
missing.

## Root cause

Pass: none (inline assembler).
`source/backend/arch/arm/thumb/arm-thumb-asm.c:thumb_generate_opcode_for_data_processing` — the
`TOK_ASM_adds/add/addw` and `TOK_ASM_subs/sub/subw` cases call `thumb_data_proc_imm()` for the
`add`/`sub` immediates but return `th_addw()`/`th_subw()` directly for `token == TOK_ASM_addw` /
`TOK_ASM_subw`, so no complementary encoder is tried there.  `th_addw`'s table
(`source/backend/arch/arm/thumb/thop_alu_imm.c:TH_TABLE(TH_ADDW …)`, `THOP_ALU_WIDE_FN`) holds only
`THOP_SHAPE_T32_IMM12`, a plain 12-bit field that cannot hold a negative value.

Missing condition: the same complementary-instruction retry the plain spellings now do.

## Regression lock

none

## Likely fix

Route the two `addw`/`subw` immediate branches through `thumb_data_proc_imm()` as well;
`th_addw`/`th_subw` take `(rd, rn, imm)` only, so they need the same kind of small wrapper
`th_mov_imm_pair` is for `th_mov_imm`.  `gas` confirms the pair: `addw #-8` -> `subw #8`,
`subw #-8` -> `addw #8` (negation, no flag change).

**Fix complexity:** S
