# `"a" L"b"` (narrow piece first) is rejected: "unhandled string literal merging"

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `parse_escape_string`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
C11 6.4.5p5: when adjacent string literals are concatenated and any of them has the `L` prefix, the result is a wide
string literal. tcc decides the literal's type from the first token only, so a narrow first piece followed by a wide
one is an error, both in an initializer and in an expression. (`L"a" "b"`, wide first, is accepted.)

## Reproducer
`out/nfirst.c`:

```c
#include <stdio.h>
#include <stddef.h>
int main(void)
{
  wchar_t w[] = "a" L"b";
  printf("%d %d %d\n", (int)(sizeof w / sizeof w[0]), (int)w[0], (int)w[1]);
  return 0;
}
```

`out/nfirstp.c` has the expression form: `f("a" L"b")` and `sizeof("a" L"b")`.

| | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `3 97 98` |
| tcc (every level) | `nfirst.c:5: error: unhandled string literal merging` |

Judge verdict `error`.

## Root cause
Pass: none (front end).
`source/frontend/gen/expr/primary.c:201-204` (`unary`, case TOK_STR) gives the literal the type `char[]` from the first
token; the array initializer `source/frontend/gen/init/alloc.c` then meets the TOK_LSTR piece with an element size of 1
and stops at line 129 ("A wide piece in a narrow (char) array is not representable"). In the initializer form the
`wchar_t` array does not take the string branch at alloc.c:91-97 (the first token is TOK_STR, the element is not a
byte), so it goes through the same expression path.

Missing condition: the element type of a concatenated literal is wide if any piece is wide, not only the first.

## Regression lock
none

## Likely fix
Before choosing the type in `unary` (and the string branch of `decl_initializer`), look ahead over the adjacent
TOK_STR/TOK_LSTR tokens; if any is TOK_LSTR, build a wide literal and decode the narrow pieces as in a wide literal
(see docs/bugs/wide-concat-narrow-piece-widened-bytewise.md for the decoding of narrow pieces). Doing the
concatenation in the preprocessor (translation phase 6) would fix both.

**Fix complexity:** M
