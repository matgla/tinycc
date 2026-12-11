# A backtick in a macro argument is "unrecognized character" instead of a preprocessing token

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-07 (Sonnet review of `next_nomacro_raw`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
C 6.4p1: "each non-white-space character that cannot be one of the above" is a preprocessing token, and C23 puts
the backtick in the basic source character set. A stray character is only an error if it survives into a
token the parser sees. tcc's lexer errors at once on `` ` `` even when the token is stringized and never parsed.
`@` and `$` are accepted in the same place.

## Reproducer
```c
#define S(x) #x
const char *s = S(`);   /* "`" */
```
| | result |
|---|---|
| gcc -std=gnu2x, clang | accepted, `s` is `` "`" `` |
| tcc -O0, -O1 | `error: unrecognized character \x60` |

Original program: `tccpp__next_nomacro_raw/out/lit.c` (line 12).

## Root cause
Pass: none (preprocessor lexer).
- source/frontend/tccpp.c:7080-7093 (`next_nomacro_raw`, `default:`): outside asm files a character with no case
  calls `tcc_lex_error_deferred("unrecognized character \\x%02x", c)`; `@` has its own case and goes to
  `parse_simple` (tccpp.c:7071-7080).
Missing case: `` ` `` as a single-character token.

## Regression lock
none

## Likely fix
Lex `` ` `` like `@` (`parse_simple`, a one-character token), and let the parser report it if it reaches a
declaration or expression.

**Fix complexity:** S
