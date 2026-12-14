# Inline asm `neg`, `negs` and `cpy` are refused: "known instruction expected"

**Status:** open · **Severity:** rejects valid program · **Found:** 2026-12-14 (Sonnet review of `thumb_generate_opcode_for_data_processing`) · **Reported by:** claude-opus-5-5 (Claude Code) (program and verification)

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
none

## Likely fix
Add the tokens, list them in `asm_opcode`'s data-processing group, and encode `neg{s}` with `th_rsb_imm(rd, rm, 0, ...)`
and `cpy` as `mov` (register form).

**Fix complexity:** S
