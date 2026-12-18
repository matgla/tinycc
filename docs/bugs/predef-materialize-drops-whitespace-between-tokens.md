# predef_materialize drops whitespace tokens between adjacent tokens in predefined macro bodies

**Status:** open · **Severity:** correctness (wrong preprocessor stringification and spurious redefinition warning, every level) · **Found:** 2026-12-16 (review of `predef_materialize`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`gen_predef_table.c` strips all whitespace when building `tcc_predef_toks[]`, and `predef_materialize` replays tokens with `tok_str_add` / `tok_str_add2` without `' '` separator tokens. As a result, stringifying (`#`) multi-token predefined macros such as `__INT8_TYPE__` (`signed char`) glues tokens together (`"signedchar"`), and identically redefining such a macro (`#define __INT8_TYPE__ signed char`) triggers a spurious `redefined` warning from `macro_is_equal()`.

## Reproducer

`out/predef_spc_str.c`:
```c
#include <stdio.h>
#include <string.h>

#define STR(x) #x
#define XSTR(x) STR(x)

int main(void)
{
  printf("%d\n", strcmp(XSTR(__INT8_TYPE__), "signed char") == 0);
  return 0;
}
```

`out/predef_redef.c`:
```c
// diag: -Wall
#define __INT8_TYPE__ signed char
int x = 1;
```

| | `predef_spc_str.c` | `predef_redef.c` |
|---|---|---|
| clang -fsanitize=address,undefined | `1` | no warnings |
| clang -O2 | `1` | no warnings |
| gcc -O2 | `1` | no warnings |
| tcc -O0 (judge verdict `o0`, front end) | `0` (`"signedchar"`) | `2: warning: __INT8_TYPE__ redefined` |
| tcc -O1 (`./armv8m-tcc -Wall -O1 -c`) | — | `predef_redef.c:2: warning: __INT8_TYPE__ redefined` |

## Root cause

Pass: none (preprocessor predefine table generation and materialization).
`gen_predef_table.c:tokenize_body` (lines 165-169) discards whitespace, and `source/frontend/tccpp.c:predef_materialize` (lines 9236-9252) adds tokens to `str` with no `' '` tokens between whitespace-separated tokens, whereas `parse_define()` inserts `' '` via `tok_str_add2_spc()`.

Missing condition: predefined macro bodies materialized by `predef_materialize` must include `' '` tokens wherever whitespace separated non-space tokens in `include/tccdefs.h`, matching `parse_define()`.

## Regression lock

None.

## Likely fix

Have `gen_predef_table.c:tokenize_body` track whether whitespace appeared since the previous token and emit `{ PDT_FIXED, ' ', 0 }` before the next token (updating `roundtrip_ok` accordingly), so `predef_materialize` replays `' '` tokens into `str`.

**Fix complexity:** M
