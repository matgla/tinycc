# `parse_include` searches include directories after an absolute path fails to open

**Status:** open · **Severity:** correctness (wrong header lookup at every level) · **Found:** 2026-12-16 (group review of `tccpp.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When `#include` or `__has_include` is given an absolute path (`IS_ABSPATH(name)`, e.g. `"/stdio.h"`) and opening that exact path at `i == 0` fails, `parse_include` continues its directory search loop (`i == 1` and `i >= 2`), concatenating `dir + "/" + "/stdio.h"` and opening `<sysinclude>/stdio.h` instead of failing / returning `0`.

## Reproducer
`out/t05_include_abspath.c`:
```c
#include <stdio.h>

__attribute__((noinline)) int f(void) {
#if __has_include("/stdio.h")
    return 1;
#else
    return 0;
#endif
}

int main(void) {
    printf("%d\n", f());
    return 0;
}
```

| | output |
|---|---|
| gcc -O2, clang -O2, clang (ASan, UBSan) | `0` |
| tcc -O0 (judge `o0`) | `1` |

## Root cause
Pass: none (preprocessor).
- `source/frontend/tccpp.c:3765-3825` (`parse_include`): `i == 0` handles `IS_ABSPATH(name)` by setting `buf[0] = '\0'`, appending `name`, and calling `tcc_open(s1, buf)`. When that returns `< 0`, the loop increments `i` instead of stopping, so `i == 1` and `i >= 2` search relative, `-I`, and system include directories with `buf` formed by `dir + "/" + name`. (Contrast `embed_open` at `tccpp.c:4006-4009`, which returns `-1` if `IS_ABSPATH(name)`.)

Missing condition: when `IS_ABSPATH(name)` is true and `i > 0` is reached (the direct open at `i == 0` failed and was not cached), `parse_include` must stop (`return 0` if `test`, otherwise `yasc_header_module` / `tcc_error`) without searching include directories.

## Regression lock
none

## Likely fix
In `parse_include` (`source/frontend/tccpp.c`), immediately after the `if (i == 0)` block (mirroring `embed_open` at `tccpp.c:4006`), add `else if (IS_ABSPATH(name))` that returns `0` when `test` is nonzero and otherwise calls `tcc_error("include file '%s' not found", name)`.

**Fix complexity:** S
