# `__attribute__((mode(1)))` crashes the compiler: `get_tok_str(tok, NULL)` on a non-identifier token

**Status:** open · **Severity:** crash (invalid code: compiler SIGSEGV instead of reporting an error, every level) · **Found:** 2026-12-14 (review of `parse_attribute`) · **Reported by:** Gemini 3.1 Pro (Antigravity)

## Summary
When `__attribute__((mode(...)))` receives a non-identifier argument such as `1`, the `default:` arm of `parse_attribute` calls `tcc_warning("__mode__(%s) not supported\n", get_tok_str(tok, NULL));` without checking `tok >= TOK_IDENT`. Calling `get_tok_str` with `NULL` `CValue *` on a numeric token dereferences `NULL`, crashing the compiler with `SIGSEGV` (`rc=139`).

## Reproducer
`/tmp/tinycc-review/attr_mode1.c`:
```c
int x __attribute__((mode(1)));
```
- `gcc -c`: `warning: 'mode' attribute ignored [-Wattributes]` (`rc=0`).
- `clang -c`: `error: 'mode' attribute requires an identifier` (`rc=1`).
- `armv8m-tcc -ccompat -O0 -c` and `-O2 -c`: `Segmentation fault (core dumped)` (`rc=139`).

## Root cause
Pass: none (front end attribute parser). `source/frontend/gen/decl/attribute.c`, `parse_attribute`, lines 830-858 (`case TOK_MODE1` / `case TOK_MODE2`), specifically line 854:
```c
default:
  tcc_warning("__mode__(%s) not supported\n", get_tok_str(tok, NULL));
  break;
```
No `if (tok < TOK_IDENT)` check precedes `switch (tok)` or `get_tok_str(tok, NULL)`.

Missing condition: `tok` inside `mode(...)` must be verified as an identifier (`tok >= TOK_IDENT`) before calling `get_tok_str(tok, NULL)` (or passing it `&tokc` / emitting `expect("identifier")`).

## Regression lock
none.

## Likely fix
In `attribute.c:833` (`TOK_MODE1`/`2`), check `if (tok < TOK_IDENT) expect("identifier");` before `switch (tok)` (or pass `&tokc` in line 854 after validating an identifier).

**Fix complexity:** S
