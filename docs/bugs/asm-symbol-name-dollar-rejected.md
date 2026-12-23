# Inline asm symbol names cannot contain a leading `$` or `.$`: `.global $g` is rejected

**Status:** closed (fixed 2026-12-24: `asm_parse_directive` folds leading `$`/`.` and following identifier parts for `.global`/`.globl`/`.weak`/`.hidden`; `.global $g`, `.global .$g`, `.global .$g.c` accepted) · **Severity:** low (rejects valid gas input with a diagnostic, no crash) · **Found:** 2026-12-23 (while closing asm-global-non-identifier-segfault) · **Reported by:** Claude Sonnet 5.5

## Summary
`.global $g`, `.global .$g` and `.global .$g.c` (the newlib `cris/libcdtor.c` case) crashed the compiler; that is fixed: `asm_parse_directive` now says `identifier expected`. gas accepts all three, because `$` is an identifier character there. tcc's asm lexer does not start an identifier at `$`, so these inputs are still refused.

## Reproducer
```c
__asm__(".global $g");
```
`armv8m-tcc -c a.c`: `error: identifier expected` (gas: accepted).

## Root cause
`source/frontend/tccasm.c` lexing in asm mode: `$` is not an identifier start. `.global a$b` works.

## Likely fix
Treat `$` (and a leading `.`) as identifier characters in asm symbol names.

**Fix complexity:** S
