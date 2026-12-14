# Inline asm `neg`, `negs` and `cpy` are refused: "known instruction expected"

**Status:** ready to verify · **Severity:** rejects valid program · **Found:** 2026-12-14 (Sonnet review of `thumb_generate_opcode_for_data_processing`) · **Reported by:** claude-opus-5-5 (Claude Code) (program and verification)

## Summary
`neg{s} Rd, Rm` (alias of `rsb{s} Rd, Rm, #0`) and `cpy Rd, Rm` (alias of `mov Rd, Rm`) are accepted by GNU as in
unified syntax. tcc has no token for them, so the line stops the build.

## Reproducer
`out/v_neg.c` (stated output):
```c
#include <stdio.h>
// expect: -5
__attribute__((noinline)) static int f(int a)
{
  int r;
  __asm__ volatile("negs %0, %1" : "=r"(r) : "r"(a) : "cc");
  return r;
}
int main(void) { printf("%d\n", f(5)); return 0; }
```
Judge verdict `error` at -O0: `error: known instruction expected`. The assembler does not depend on the -O level.

| source | armv8m-tcc | arm-none-eabi-as (`.syntax unified`) |
|---|---|---|
| `negs r0, r1` | error: known instruction expected | `4248` negs r0, r1 |
| `neg r0, r1` | same error | `f1c1 0000` rsb r0, r1, #0 |
| `cpy r0, r1` | same error | `4608` mov r0, r1 |

## Root cause
Pass: none (inline assembler). `source/backend/arch/arm/thumb/thumb-tok.h` defines `rsb`/`rsbs` (245-246) and `mov`
but no `neg`, `negs` or `cpy`, so `asm_opcode` (arm-thumb-asm.c) never reaches
`thumb_generate_opcode_for_data_processing`.

Missing condition: the aliases `neg`, `negs` and `cpy` must be recognised as mnemonics (with conditions and `.w`/`.n`).

## Regression lock
tests/ir_tests/991_asm_neg_negs_cpy.c (every level)

## Likely fix
Add the tokens, list them in `asm_opcode`'s data-processing group, and encode `neg{s}` with `th_rsb_imm(rd, rm, 0, ...)`
and `cpy` as `mov` (register form).

**Fix complexity:** S

## Fix (ready to verify)

- Problem: `thumb-tok.h` defined no tokens for the GNU as unified-syntax aliases `neg`/`negs` (`rsb{s} Rd, Rm, #0`)
  and `cpy` (`mov Rd, Rm`), so `asm_opcode` stopped the line with "known instruction expected".
- Change: added `DEF_ASM_BASE(cpy)`, `DEF_ASM_BASE(neg)`, `DEF_ASM_BASE(negs)` after `msr` (the token block stays
  contiguous, so the known-instruction check and the `.w`/`.n`/condition suffix machinery pick them up like any
  other mnemonic), listed the three in `asm_opcode`'s data-processing group, and in
  `thumb_generate_opcode_for_data_processing`: `neg{s}` validates register operands, rejects a shift operand
  ("neg takes no shift operand", as GAS does) and encodes `th_rsb_imm(rd, rm, 0, setflags)` with the flags bit
  taken from the S suffix via `thumb_determine_flags_behaviour`; `cpy` joins the `mov` case, rejects immediate
  and shift operands ("cpy operands must be registers") and shares the `mov pc, Rm` 16-bit branch form.
- Encodings vs `arm-none-eabi-as` (`.syntax unified`, cortex-m33): `neg r0, r1` -> `f1c1 0000`,
  `neg.w r0, r1` -> `f1c1 0000`, `cpy r0, r1` -> `4608`, `cpy.w r0, r1` -> `ea4f 0001`, `cpy.n r0, r1` -> `4608`,
  `cpy pc, lr` -> `46f7` - all byte-identical to GAS. `negs r0, r1` emits the 32-bit `f1d1 0000` (RSBS.W), the
  same encoding this tree's `rsbs r0, r1, #0` already emits; GAS picks the 16-bit `4248` there (also for its own
  `rsbs r0, r1, #0`) and `f1d1 0000` for `negs.w`. Runtime-identical either way: the test's `f(5)` prints `-5`
  under QEMU at -O0/-O1/-O2/-Os. Invalid forms are refused like GAS's: `neg r0, r1, lsl #2`, `cpy r0, #5`.
- Test: tests/ir_tests/991_asm_neg_negs_cpy.c - the report's reproducer unchanged, plus the `neg`/`cpy`
  neighbours and the real `rsb`/`mov` so a too-broad fix shows. basecheck: base FAIL at -O0/-O1/-O2/-Os
  ("known instruction expected"), this tree PASS at all four; IR suite, golden IR and the ASan suite pass.
- Code size: finish.py -O1/-O2/-Os totals +0 (7292488 / 6217250 / 6056480 bytes), no function grew; the 5
  "new" functions are the regression test's own (the file did not exist for the base measurement).
- Not covered: a condition-suffixed alias outside an IT block (`negsne r0, r1`) assembles as the unconditional
  instruction instead of being refused the way GAS refuses it - the tree's pre-existing policy for every
  data-processing mnemonic (`rsbne`, `movne` behave the same), already reported in
  docs/bugs/asm-conditional-bl-bx-blx-condition-dropped.md ("Wider:" paragraph); not fixed here.
