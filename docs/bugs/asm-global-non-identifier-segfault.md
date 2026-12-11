# `.global $g` in inline asm crashes the compiler

**Status:** open · **Severity:** crash (rejects valid gas input with SIGSEGV) · **Found:** 2026-12-03 (`make test` in a fresh clone: `test_corpus` over newlib `cris/libcdtor.c`) · **Reported by:** Claude Opus 5.5

## Summary

The `.globl` / `.global` / `.weak` / `.hidden` directive passes the next token to `get_asm_sym` without checking
that it is an identifier. `$` does not start an identifier in tcc's asm lexer, so the token is a punctuation
token below `TOK_IDENT`. `global_identifier_push` then runs `tok_ensure` on it and dereferences garbage.
Both configurations crash (build_rootfs and plain `./configure --enable-cross`), at every -O level.

## Reproducer

```c
__asm__(".global $g");
```

`armv8m-tcc -c a.c` gives SIGSEGV. These crash: `.global $g`, `.global .$g`, `.global .$g.c` (the newlib case). These do not:
`.global a$b`, `$g:` and `.L$x:` (all three are rejected with an error, exit 1), and `.global .g.c` (accepted). gcc/gas accepts all of them.

```
#0 global_identifier_push   source/frontend/gen/sym/symtab.c:1543
#1 get_asm_sym              source/frontend/tccasm.c:167
#2 asm_parse_directive      source/frontend/tccasm.c:966 (TOK_ASMDIR_global and kin)
#3 tcc_assemble_internal / tcc_assemble_inline / asm_global_instr / decl
```

## Root cause

`source/frontend/tccasm.c`, `asm_parse_directive`, case `TOK_ASMDIR_globl`..`TOK_ASMDIR_hidden` (line 966):
`next(); get_asm_sym(tok, NULL)` with no `tok < TOK_IDENT` check. Other directives that take a symbol
name should be checked for the same gap.

## Likely fix

At least: `if (tok < TOK_IDENT) expect("identifier");` before `get_asm_sym` (no crash). Better, as gas does:
accept `$` (and `.`) inside asm symbol names, so `.$g.c` lexes as one identifier.
Regression test: the one-line reproducer above in tests/ir_tests (compile-only) or tests/runtime.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: One missing check that the token is an identifier (tok < TOK_IDENT) before get_asm_sym in asm_parse_directive (frontend/tccasm.c:966); accepting $ in asm names would be a lexer change on top.)
