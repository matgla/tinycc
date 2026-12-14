# `.ident 5` / `.size 5` crash the compiler: get_tok_str(tok, NULL) on a numeric token in asm_parse_directive

**Status:** open · **Severity:** crash (invalid asm: the compiler segfaults instead of reporting an error) · **Found:** 2026-12-14 (sibling scan while fixing asm-file-directive-breaks-later-strings.md) · **Reported by:** Qwen4 35B-A3B UD-IQ4_XS (MTP)

## Summary

`.ident 5` and `.size 5` are invalid input (GNU as wants a string for `.ident` and a label name for
`.size`), but armv8m-tcc segfaults (SIGSEGV, rc 139) while assembling them instead of reporting an
error. Same defect shape as asm-ite-vmrs-vmsr-numeric-operand-segfault.md: `get_tok_str(tok, NULL)`
is called on a token that is not a name; for TOK_PPNUM/TOK_PPSTR (and the value tokens) get_tok_str
(source/frontend/tccpp.c:1492) reads through the `CValue *` argument, which is NULL.

## Reproducer

```c
#include <stdio.h>
__asm__(".ident 5\n");   /* the same crash for __asm__(".size 5\n"); */
int main(void) { printf("ok\n"); return 0; }
```

At every -O level (the crash is in the integrated assembler, not an optimisation pass): compiler
SIGSEGV, rc 139. Verified on the unchanged base tree and on the tree with the `.file` flag fix
applied (rc 139 for both directives; neither depends on that fix). GNU as rejects both inputs with
an error, so an error is the whole fix.

## Root cause

Pass: none (integrated assembler). `source/frontend/tccasm.c`, `asm_parse_directive`:

- `case TOK_ASMDIR_ident` (line 1076): the `else` branch at line 1085 turns any non-TOK_STR token
  into a string with `get_tok_str(tok, NULL)`; a numeric token (TOK_PPNUM in asm text, which has no
  PARSE_FLAG_TOK_NUM) crashes there.
- `case TOK_ASMDIR_size` (line 1090): when `asm_label_find` finds no symbol, line 1098 formats the
  diagnostic with `get_tok_str(tok, NULL)` — the error path itself crashes on a numeric token.

Missing condition: the token must be checked as a name (or string) token before it is turned into a
string — the same check asm-barrier-numeric-option-segfault.md (fixed) added in the opcode handlers.

Note: `.type 5,@object` crashes too, but through `get_asm_sym` → `global_identifier_push` — that is
the missing check asm-global-non-identifier-segfault.md describes for symbol-name directives ("Other
directives that take a symbol name should be checked for the same gap"), not this one.

## Regression lock

none.

## Likely fix

In `TOK_ASMDIR_ident`: keep the TOK_STR branch; for the rest require `tok >= TOK_IDENT` and
`expect("identifier")` (or error with the expected form) before `get_tok_str`. In `TOK_ASMDIR_size`:
require an identifier token before `asm_label_find`, or make the not-found diagnostic print the token
without `get_tok_str` on a value/pp token. Regression test: the two one-line reproducers above in
tests/ir_tests (compile-error or runtime kind; a crash after a diagnostic still passes the tagged
runner, so use a runtime test where the compile must succeed for valid input and fail cleanly for
the invalid one — see tagged-compile-error-tests-ignore-compiler-crash.md).

**Fix complexity:** S