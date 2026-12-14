# `__attribute__((noinline()))`, `nonnull()`, `returns_nonnull()`, `warn_unused_result()`, `malloc()` and other argument-less attributes with empty parentheses are rejected

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-07 (Sonnet review of `parse_checked_attribute`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC and clang accept an empty argument list after any attribute name (`noinline()` is `noinline`, `nonnull()` is
`nonnull`). tcc's handlers for the attributes it knows read the name and stop: the `(` is left, and the attribute
list parser then wants `,` or `)`. `nonnull` takes `(` as the start of an index list and calls `expr_const()` on
`)`; `malloc(` wants a deallocator name. Only attributes tcc ignores (its "skip parameters" path) take the empty
parentheses, so `const()` and `cold()` happen to pass.

## Reproducer
```c
__attribute__((nonnull())) int f(int *p);
__attribute__((returns_nonnull(), warn_unused_result())) int *g(int *p);
__attribute__((noinline())) void h(void);
__attribute__((malloc())) void *m(int);
```
| | result |
|---|---|
| gcc -std=gnu2x, clang | accepted |
| tcc -O0, -O1 | line 1 `error: expression expected before ')'`; line 2 `error: ')' expected (got "(")`; line 3 the same; line 4 `error: deallocator expected` |

Also rejected: `noreturn()`, `pure()`, `unused()`, `used()`. Original program:
`attribute__parse_checked_attribute/out/b.c`.

## Root cause
Pass: none (frontend attribute parser).
- source/frontend/gen/decl/attribute.c:649 (`parse_attribute`, `switch (t)`): the argument-less cases
  (`TOK_NOINLINE1`, `TOK_CONSTRUCTOR1`, `TOK_ALWAYS_INLINE1`, `TOK_USED1`, ...) set a flag and `break` without
  looking at `tok == '('`.
- attribute.c:323-327 (`parse_checked_attribute`): `returns_nonnull` returns 1 with the `(` unread; the
  `warn_unused_result` handler (line 464) likewise.
- attribute.c:244-262: `nonnull(` always parses at least one `expr_const()` (line 251), so `()` fails.
- attribute.c:222-242: `malloc(` requires a deallocator identifier.
Missing case: an empty `()` after an attribute that takes no (or optional) arguments.

## Regression lock
none

## Likely fix
After the attribute name in `parse_attribute` (before the switch), if the next two tokens are `(` `)`, consume them
and treat the attribute as written without arguments; `nonnull()` then means all pointer parameters, as in GCC.
An attribute that requires arguments (section, alias, cleanup, ...) still reports its own error.

**Fix complexity:** S
