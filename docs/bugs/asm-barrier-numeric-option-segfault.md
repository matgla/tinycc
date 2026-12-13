# Inline asm `isb 15` / `dsb 15` / `dmb` with a numeric option crashes the compiler (NULL deref in get_tok_str)

**Status:** ready to verify · **Severity:** crash (valid asm) · **Found:** 2026-12-09 (Sonnet review of `thumb_synchronization_barrier_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`isb 15`, `dsb 15` (and `dmb 15`) are valid GNU as (option given as a number). armv8m-tcc segfaults while assembling them.
The barrier encoders call `get_tok_str(tok, NULL)` on the operand token; for a numeric constant token (TOK_CINT) that
function reads the value from the `CValue *` argument, which is NULL.

## Reproducer
`out/isb_num.c` (stated output `42`), judge verdict `error` at -O0 (compiler SIGSEGV, rc 139):
```c
#include <stdio.h>
__attribute__((noinline)) int f(int x)
{
  __asm__ volatile("isb 15" ::: "memory");
  return x + 1;
}
int main(void) { printf("%d\n", f(41)); return 0; }
// expect: 42
```
Same with a bare `.S` file: `isb 15`, `dsb 15`, `dmb 15` -> `Segmentation fault` (rc 139); arm-none-eabi-as assembles `isb 15` as
`isb sy` (f3bf 8f6f). `cpsid 1` (invalid input, gas rejects it) crashes the same way through thumb_cps_opcode
(arm-thumb-asm.c:1968), where it should be an error.

| | output |
|---|---|
| expected | `42` (`isb sy`, f3bf 8f6f) |
| tcc -O0 | compiler segfault |

## Root cause
Pass: none (inline assembler).
source/backend/arch/arm/thumb/arm-thumb-asm.c:1989 (thumb_synchronization_barrier_opcode), 2009 (thumb_dsb_opcode) and
1968 (thumb_cps_opcode): `get_tok_str(tok, NULL)` with `tok` being a number; get_tok_str (source/frontend/tccpp.c:1459)
reads `cv->i` for TOK_CINT. The option operand is never parsed as an expression.
Missing condition: the operand token must be tested as a name token (or parsed with asm_expr and range-checked 0..15)
before it is turned into a string.

## Regression lock
none.

## Likely fix
Parse the option: accept `sy`/`st`/`ish`/`ishst`/`nsh`/`nshst`/`osh`/`oshst` (case-insensitive) by name when
`tok >= TOK_IDENT`, otherwise `asm_expr`/`#imm` in 0..15; pass it to th_dmb/th_dsb/th_isb instead of the constant 0xf.

**Fix complexity:** S

## Fix (ready to verify)

- Problem: `thumb_synchronization_barrier_opcode`, `thumb_dsb_opcode` and `thumb_cps_opcode`
  (source/backend/arch/arm/thumb/arm-thumb-asm.c) called `get_tok_str(tok, NULL)` on the operand token; for a
  numeric constant token (TOK_CINT) get_tok_str reads the value through the NULL `CValue *` and the compiler
  segfaults (rc 139) on the valid `isb 15` / `dsb 15` / `dmb 15`, and on the invalid `cpsid 1`.
- Change: new `thumb_barrier_option(s1, token)` parses the dmb/dsb/isb option: a value token (`TOK_HAS_VALUE`)
  is parsed with `parse_operand`/`asm_expr`, range-checked 0..15 (tcc_error otherwise) and passed to
  th_dmb/th_dsb/th_isb instead of the hard-wired 0xf; the name path still accepts only `sy`/`SY` (the other
  names stay the sibling report's) and the no-option default stays 0xf. `thumb_cps_opcode` now rejects a value
  token with `tcc_error("cpsid/cpsie: operand must be 'i', 'f' or 'if'")` instead of crashing. `isb 15`
  assembles as `isb sy` (f3bf 8f6f), `dsb 15` as f3bf 8f4f, `dmb 15` as f3bf 8f5f — verified with objdump;
  `isb 16` and `cpsid 1` now error (rc 1) instead of SIGSEGV; `dmb ish` still gives the sibling report's
  "end of line expected", unchanged from the base.
- Test: tests/ir_tests/1007_asm_barrier_numeric_option.c (the report's reproducer unchanged as case 1, plus
  dsb/dmb numeric cases and the bare/sy patterns that must keep working). On the unchanged compiler it fails at
  every level (-O0/-O1/-O2/-Os): the compile segfaults, so basecheck shows `base: ERROR` at all four levels —
  note basecheck counts a compile crash as ERROR, not FAIL, and its closing "the base passes this test" line is
  its own verdict quirk for crashes; the base crash is confirmed by hand:
  `$(cat bench/base_tree)/armv8m-tcc -ccompat -mcpu=cortex-m33 -mthumb -O0 -c <reproducer> -o /tmp/x.o`
  -> rc 139 (SIGSEGV). On the fixed compiler the test passes at all four levels (pytest -k and basecheck).
- Code size: finish.py: -O1 7289802 -> 7289802 (+0), -O2 6214502 -> 6214502 (+0), -Os 6053738 -> 6053738 (+0),
  no function grew. The "new 6" functions per level are the new test file's own functions (f, dsb_num, dmb_num,
  bare, sy, main) entering the corpus — expected, a new test adds functions; the fix itself changes no emitted
  code for any existing function.
- Not covered: (1) the other barrier option names (`dmb ish`, `dmb st`, `dsb ishst`, ...) and the `#imm` form
  are still rejected — already reported in docs/bugs/asm-barrier-option-ish-rejected.md; left open on purpose,
  the fix keeps that behaviour identical to the base. (2) `ite 5` / `vmrs r0, 5` / `vmsr 5, r0` crash the same
  way in `thumb_conditional_opcode`, `thumb_vmrs_opcode` and `thumb_vmsr_opcode` (same `get_tok_str(tok, NULL)`
  on a numeric token, verified rc 139 on base and on this tree) — not reported before, filed as
  docs/bugs/asm-ite-vmrs-vmsr-numeric-operand-segfault.md; not fixed here.
