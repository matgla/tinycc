# Inline asm `ite 5` / `vmrs r0, 5` / `vmsr 5, r0` crash the compiler: get_tok_str(tok, NULL) on a numeric operand token

**Status:** open · **Severity:** crash (invalid asm) · **Found:** 2026-12-13 (sibling scan while fixing asm-barrier-numeric-option-segfault.md) · **Reported by:** Qwen4 35B-A3B UD-IQ4_XS (MTP)

## Summary
`ite 5`, `vmrs r0, 5` and `vmsr 5, r0` are invalid input (GNU as rejects them with a bad-operand error), but
armv8m-tcc segfaults (SIGSEGV, rc 139) while assembling them instead of reporting an error. Same defect shape
as asm-barrier-numeric-option-segfault.md (fixed there for dmb/dsb/isb and cpsid/cpsie): `get_tok_str(tok, NULL)`
is called on an operand token that is a numeric constant (TOK_CINT); for such tokens get_tok_str
(source/frontend/tccpp.c:1459) reads the value through the `CValue *` argument, which is NULL.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f(void)
{
  __asm__ volatile("ite 5" ::: "memory");   /* also: "vmrs r0, 5" and "vmsr 5, r0" */
  return 0;
}
int main(void) { f(); printf("ok\n"); return 0; }
```
At -O0 (and every level — the crash is in the inline assembler, not an optimisation pass): compiler SIGSEGV,
rc 139; GNU as reports an error. Verified on the unchanged base tree (rc 139 for `ite 5`) and on the tree with
the barrier fix applied (rc 139 for all three).

## Root cause
Pass: none (inline assembler).
source/backend/arch/arm/thumb/arm-thumb-asm.c, three call sites, each turning the operand token into a string
before checking what it is:
- `thumb_conditional_opcode` (line 1880): `get_tok_str(tok, NULL)` on the IT condition operand;
- `thumb_vmrs_opcode` (line 3167): `get_tok_str(tok, NULL)` on the second operand (must be `fpscr`);
- `thumb_vmsr_opcode` (line 3183): `get_tok_str(tok, NULL)` on the first operand (must be `fpscr`).
Missing condition: the operand token must be tested as a value token (`TOK_HAS_VALUE(tok)`) and rejected with a
diagnostic before it is turned into a string — the check asm-barrier-numeric-option-segfault.md added to
`thumb_cps_opcode` and `thumb_barrier_option`.

## Regression lock
none.

## Likely fix
Test `TOK_HAS_VALUE(tok)` before each of the three `get_tok_str(tok, NULL)` calls and `tcc_error` with the
operand's expected form (an IT condition name for `ite`, `fpscr` for `vmrs`/`vmsr`); GNU as rejects these
inputs, so an error is the whole fix.

**Fix complexity:** S