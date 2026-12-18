# predef_materialize parses PDT_NUM entries via parse_number instead of storing TOK_PPNUM

**Status:** open · **Severity:** correctness (wrong preprocessor expansion, every level) · **Found:** 2026-12-16 (review of `predef_materialize`) · **Reported by:** Antigravity, 2026-12-16

## Summary

For `PDT_NUM` tokens in `tcc_predef_toks[]`, `predef_materialize` calls `parse_number(PREDEF_STR(t->text))` and stores the resulting typed constant token (`TOK_CFLOAT`, `TOK_CDOUBLE`, `TOK_CINT`, etc.) instead of `TOK_PPNUM`. Because `get_tok_str()` formats `TOK_CFLOAT` as `"<float>"`, `TOK_CDOUBLE` as `"<double>"`, and integers as `%llu` without `0x` or suffixes, stringifying (`#`) predefined floating macros produces `"<float>"` / `"<double>"` and integer macros lose their hex/suffix spelling.

## Reproducer

`out/predef_num_str.c`:
```c
#include <stdio.h>
#include <stdlib.h>

#define STR(x) #x
#define XSTR(x) STR(x)

int main(void)
{
  double flt_max = strtod(XSTR(__FLT_MAX__), NULL);
  printf("%d\n", flt_max > 1e38);
  return 0;
}
```

| | output |
|---|---|
| clang -fsanitize=address,undefined | `1` |
| clang -O2 | `1` |
| gcc -O2 | `1` |
| tcc -O0 (judge verdict `o0`, front end) | `0` (`XSTR(__FLT_MAX__)` is `"<float>"`) |

`./armv8m-tcc -E -P` also prints `"<float>"` for `XSTR(__FLT_MAX__)`, `"<double>"` for `XSTR(__DBL_MAX__)`, and `"2147483647"` (instead of `"0x7fffffff"`) for `XSTR(__INT32_MAX__)`.

## Root cause

Pass: none (preprocessor predefine materialization).
`source/frontend/tccpp.c:predef_materialize`, lines 9244-9247 (`case PDT_NUM: parse_number(PREDEF_STR(t->text)); tok_str_add2(&str, tok, &tokc);`).
Unlike `parse_define()`, which stores numeric tokens in macro bodies as `TOK_PPNUM` and leaves `parse_number()` to expansion/evaluation time, `predef_materialize` eagerly stores `TOK_CFLOAT`/`TOK_CDOUBLE`/`TOK_CINT` tokens.

Missing condition: `PDT_NUM` tokens in `predef_materialize` must be stored as `TOK_PPNUM` carrying the raw spelling `PREDEF_STR(t->text)` rather than calling `parse_number()`.

## Regression lock

None.

## Likely fix

In `source/frontend/tccpp.c:predef_materialize` (`case PDT_NUM`), build a `CValue` with `str.data = (char *)PREDEF_STR(t->text)` and `str.size = (int)strlen(PREDEF_STR(t->text)) + 1`, and call `tok_str_add2(&str, TOK_PPNUM, &cv)`.

**Fix complexity:** S
