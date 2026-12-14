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

Missing condition: the aliases `neg`, `negs` and `cpy` must be recognised as mnemonics (with conditions and `.w`/`.n`),
and each must be checked against the operand list it can be spelled with — an alias with a fixed arity is not a
three-operand mnemonic (see the Refix below).

## Regression lock
tests/ir_tests/991_asm_neg_negs_cpy.c (every level);
tests/ir_tests/bug_asm_neg_negs_cpy_third_operand_errors.c (tagged: the aliases with a third operand)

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
- Refix - the same missing condition in a second place. Recognising an alias is only half of it: the case must
  also refuse an operand *list* the alias cannot spell, and neither new case did. `thumb_data_processing_opcode`
  reads up to three operands and, for two, duplicates them so that `adds Rd, #imm`-style implicit destinations
  reach the encoder; a third operand is forwarded unchanged. For a fixed two-operand alias that silently assembles
  *another instruction*, measured on the tree before this refix: `neg r0, r1, r2` -> `f1c2 0000 rsb r0, r2, #0`
  (the third operand's value - `neg %0, %1, %2` with `a=5, b=9` printed `-9` where `-5` was meant) and
  `cpy r0, r1, r2` -> `4611 mov r1, r2` (the output operand never written - the same program printed `9` where
  `5` was meant). GAS refuses all three ("garbage following instruction"). The arity check now sits in
  `thumb_data_processing_opcode` next to the one it already had for *too few* operands, for exactly `neg`, `negs`
  and `cpy`: `tcc_error("'%s' takes two operands", ...)`. The real three-operand mnemonics still assemble
  (`rsb r0, r1, r2` -> `ebc1 0002`, `add`/`sub` unchanged), and `mov`'s pre-existing third-operand hole stays in
  its own report (docs/bugs/thumb-asm-three-operand-mov-not-rejected.md).
- Encodings vs `arm-none-eabi-as` (`.syntax unified`, cortex-m33): `neg r0, r1` -> `f1c1 0000`,
  `neg.w r0, r1` -> `f1c1 0000`, `cpy r0, r1` -> `4608`, `cpy.w r0, r1` -> `ea4f 0001`, `cpy.n r0, r1` -> `4608`,
  `cpy pc, lr` -> `46f7`, `it ne` + `negsne r0, r1` -> `f1d1 0000`, `it ne` + `cpyne r0, r1` -> `4608` - all
  byte-identical to GAS, before and after the refix. `negs r0, r1` emits the 32-bit `f1d1 0000` (RSBS.W), the
  same encoding this tree's `rsbs r0, r1, #0` already emits; GAS picks the 16-bit `4248` there (also for its own
  `rsbs r0, r1, #0`) and `f1d1 0000` for `negs.w`. Runtime-identical either way: the test's `f(5)` prints `-5`
  under QEMU at -O0/-O1/-O2/-Os. Invalid forms are refused like GAS's: `neg r0, r1, lsl #2`, `cpy r0, #5`, and
  now `neg r0, r1, r2`, `negs r0, r1, r2`, `cpy r0, r1, r2`, `neg r0, r1, #2`.
- Tests:
  - tests/ir_tests/991_asm_neg_negs_cpy.c (unchanged) - the report's reproducer, plus the `neg`/`cpy` neighbours
    and the real `rsb`/`mov` so a too-broad fix shows. basecheck: base FAIL at -O0/-O1/-O2/-Os ("known
    instruction expected"), this tree PASS at all four; `pytest -k 991_asm_neg_negs_cpy`: 4 passed.
  - tests/ir_tests/bug_asm_neg_negs_cpy_third_operand_errors.c (tagged, new) - the three aliases with a third
    operand, each with the sentinel error on a later line; without any tag the file is inert. On the first fix the
    compile *succeeded* (the wrong instruction above), so no expected line existed; on the unfixed base:

    ```
    $ B=$(cat bench/base_tree)
    $ $B/armv8m-tcc -c -DNEG_THIRD_REG tests/ir_tests/bug_asm_neg_negs_cpy_third_operand_errors.c -o /tmp/x.o
    asm_opcode: unknown token neg
    .../bug_asm_neg_negs_cpy_third_operand_errors.c:27: error: known instruction expected
    .../bug_asm_neg_negs_cpy_third_operand_errors.c:55: error: expression expected before ';'   (rc=1)
    ```

    - the expected `'neg' takes two operands` line is absent, so the tagged test fails. This tree, same command:

    ```
    .../bug_asm_neg_negs_cpy_third_operand_errors.c:26: error: 'neg' takes two operands
    .../bug_asm_neg_negs_cpy_third_operand_errors.c:55: error: expression expected before ';'   (rc=1)
    ```

    `pytest -k bug_asm_neg_negs_cpy_third_operand_errors`: 12 passed (3 tags x -O0/-O1/-O2/-Os).

    (bench/basecheck.py compares raw stdout with the .expect file, so it reports the base as ERROR for a runtime
    test whose base failure is a compile error, and it cannot express a tagged .expect at all: it prints the same
    "expected '[NEG_THIRD_REG]'" FAIL for base and this tree. The base divergence of both tests is the hand-run
    output above.)
- Code size: finish.py -O1/-O2/-Os totals +0 (7292488 / 6217250 / 6056480 bytes), no function grew; the 5
  "new" functions are the regression test's own (the file did not exist for the base measurement).
- Not covered:
  - a condition-suffixed alias outside an IT block (`negsne r0, r1`) assembles as the unconditional instruction
    instead of being refused the way GAS refuses it - the tree's pre-existing policy for every data-processing
    mnemonic (`rsbne`, `movne` behave the same), already reported in
    docs/bugs/asm-conditional-bl-bx-blx-condition-dropped.md ("Wider:" paragraph); not fixed here.
  - `neg`/`negs` with PC as an operand: GAS's alias path accepts `neg pc, lr` (`f1ce 0f00`) and `neg r0, pc`
    (`f1cf 0000`) while its own `rsb` path refuses the identical operands ("r15 not allowed here"). tcc refuses
    them for the aliases exactly as it does for `rsb`, because `THOP_SHAPE_T32_MOD_IMM` declares `REG_NOT_PC` for
    both fields - the GAS-consistent rule for the real mnemonics - and widening it for one alias would say yes to
    `rsb r0, pc, #0`, which GAS says no to. Left as it is.
