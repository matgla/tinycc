# Inline asm `umlal.w` / `smlal.w` is rejected: "known instruction expected"

**Status:** open · **Severity:** correctness (valid program rejected) · **Found:** 2026-12-11 (Sonnet review of `get_base_instruction_name`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A mnemonic that ends in the letters of a condition name (`umlal`, `smlal` end in `al`) and carries a width suffix
(`.w`) is split as base + condition: `umlal.w` becomes base `uml`, condition AL. `uml` is no instruction, so tcc refuses
the asm. GNU as (`arm-none-eabi-as -mcpu=cortex-m33`, unified syntax) assembles `umlal.w` / `smlal.w` as
`umlal` / `smlal`; plain `umlal` (no `.w`) is accepted by tcc.

## Reproducer
```c
#include <stdio.h>
// expect: 7
__attribute__((noinline)) unsigned f(unsigned x, unsigned y)
{
  unsigned lo = 1, hi = 0;
  __asm__ volatile("umlal.w %0, %1, %2, %3" : "+r"(lo), "+r"(hi) : "r"(x), "r"(y));
  return lo;
}
int main(void)
{
  printf("%u\n", f(2, 3));
  return 0;
}
```
(out/a4.c; out/a5.c is the same with `smlal.w`.)

| | output |
|---|---|
| GNU as -mcpu=cortex-m33 (`umlal.w r0,r1,r2,r3`, `smlal.w ...`) | assembles: `fbe2 0103 umlal`, `fbc2 0103 smlal` |
| tcc -O0, -O1, -O2, -Os | `asm_opcode: unknown token uml` / `a4.c:8: error: known instruction expected` (a5.c: `unknown token sml`) |

Judge verdict `error` for a4.c and a5.c. (out/a3.c uses `smlal.n`, which GNU as also rejects, "cannot honor width
suffix": it is not evidence.)

## Root cause
Pass: none (inline assembler).
source/backend/arch/arm/thumb/arm-thumb-asm.c, `get_base_instruction_name`, lines 1665-1698: for `umlal.w`,
`width_pos` = 5, the two letters before `.` are `al`, `candidate_len` = 3, and line 1690 takes any candidate of 3+
characters as a valid base, so the base becomes `uml`. The caller `thumb_parse_token_suffix` skips stripping only for a
token that is itself a predefined mnemonic (line 1751); `umlal.w` is a fresh identifier, so that guard does not apply.
`lsls.w` / `adcs.w` are split the same way (condition `ls` / `cs`) but happen to assemble right (out/a1.c, a2.c: `same`).
Missing condition: a base that is a known mnemonic before the width suffix keeps its trailing letters; they are not a condition code.

## Regression lock
none

## Likely fix
In `get_base_instruction_name` (or before calling it), look up `token_str[0..width_pos)` as a token; if it is a
predefined thumb mnemonic (TOK_ASM_nop..TOK_BUILTIN_END), return it unstripped.

**Fix complexity:** S
