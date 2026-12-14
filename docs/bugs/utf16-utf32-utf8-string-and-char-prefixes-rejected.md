# `u"..."`, `U"..."`, `u8"..."` strings and `u'x'`, `U'x'`, `u8'x'` character constants are rejected

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-07 (Sonnet review of `next_nomacro_raw`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
C11 6.4.4.4 / 6.4.5 add the encoding prefixes `u`, `U` (char16_t / char32_t) and `u8` (strings; C23 also
character constants). tcc's lexer knows only the `L` prefix. `u"ab"` lexes as the identifier `u` followed by a
string, so the parser reports `'u' undeclared`.

## Reproducer
```c
int a = sizeof(u"ab");   /* 6 */
int b = sizeof(U"ab");   /* 12 */
int c = sizeof(u8"ab");  /* 3 */
int d = u'a';
int e = U'a';
int f = u8'a';           /* C23 */
```
| | result |
|---|---|
| gcc -std=gnu2x | accepted |
| clang (C17 default) | accepted except `u8'a'` (C23) |
| tcc -O0, -O1 | `error: 'u' undeclared` / `'U' undeclared` / `'u8' undeclared` on each line |

`L"ab"` compiles. Original program: `tccpp__next_nomacro_raw/out/lit.c` (it also defines `#define u8 zz` to check
that a prefix is not macro-expanded, and has a stringized backtick, reported separately in
`backtick-pp-token-rejected.md`).

## Root cause
Pass: none (preprocessor lexer).
- source/frontend/tccpp.c:6769-6791 (`next_nomacro_raw`, `case 'L'`): the only prefix that goes to `str_const`
  with `is_long = 1`. `u`, `U` (and `u8`) take the identifier path (`parse_ident_fast`).
- tccpp.c:5773-5806: the string / character constant code has two element sizes only, 1 (`TOK_CCHAR`/`TOK_STR`) and
  `sizeof(nwchar_t)` (`TOK_LCHAR`/`TOK_LSTR`), so there is no token for a 16-bit element.
Missing case: the `u`, `U`, `u8` prefixes and a char16_t element width.

## Regression lock
none

## Likely fix
Recognize `u`, `U`, `u8` before `'` / `"` in the identifier case as `L` is; `u8` maps to the narrow tokens (type
`char`, or `char8_t`/`unsigned char` per C23), `U` to 32-bit elements (`TOK_LSTR` already is on Arm), `u` needs new
16-bit tokens (`TOK_USTR`/`TOK_UCHAR`) through string concatenation, initializers and `sizeof`, encoding UTF-8 source
as UTF-16 with surrogates. Concatenating strings with different prefixes must follow 6.4.5p5.

**Fix complexity:** M
