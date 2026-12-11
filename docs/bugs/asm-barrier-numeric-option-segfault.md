# Inline asm `isb 15` / `dsb 15` / `dmb` with a numeric option crashes the compiler (NULL deref in get_tok_str)

**Status:** open · **Severity:** crash (valid asm) · **Found:** 2026-12-09 (Sonnet review of `thumb_synchronization_barrier_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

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
