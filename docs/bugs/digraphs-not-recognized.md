# Digraphs `<: :> <% %> %: %:%:` are not recognized

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-07 (Sonnet review of `next_nomacro_raw`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
C 6.4.6p3 (since C95) defines six digraphs that behave as `[ ] { } # ##` in every respect except spelling. tcc's
lexer has no digraph: `<:` lexes as `<` `:`, `%>` as `%` `>`, `%:` as `%` `:`. Any program written with digraphs
fails to parse, and `%:define` is not a directive.

## Reproducer
```c
int a<:2:>;
int f(void) <% return a<:0:>; %>
%:define X 1
#define C(a, b) a %:%: b
int C(x, y);
```
| | result |
|---|---|
| gcc -std=gnu2x, clang | accepted |
| tcc -O0, -O1 | `error: ';' expected (got "<")`, `declaration expected` ... (each line on its own fails the same way) |

Original program: `tccpp__next_nomacro_raw/out/std.c`, which also stringizes them: `STR(<: :> <% %> %: %:%:)` must
give `"<: :> <% %> %: %:%:"` (the spelling is kept by `#`).

## Root cause
Pass: none (preprocessor lexer).
- source/frontend/tccpp.c:6877-6900 (`next_nomacro_raw`, `case '<'`): handles `<=`, `<<`, `<<=` only; no `<:` or
  `<%`.
- tccpp.c:7008 `PARSE2('%', '%', '=', TOK_A_MOD)`: `%=` only; no `%>`, `%:`, `%:%:`.
- `:` (`:>`) is lexed as a single character.
- The directive test (tccpp.c:6610 `case '#'` at the start of a line) and the `#` / `##` operators in macro bodies
  know only the `#` spelling.
Missing case: the six digraph tokens.

## Regression lock
none

## Likely fix
In `next_nomacro_raw` lex `<:` `:>` `<%` `%>` as `[` `]` `{` `}` and `%:` / `%:%:` as `#` / `TOK_TWOSHARPS`
(`%:%` followed by other than `:` is `%:` then `%`), with a flag (or distinct token values mapped back) so that
stringizing keeps the digraph spelling, and treat a leading `%:` as a directive introducer. Not in asm files.

**Fix complexity:** M
