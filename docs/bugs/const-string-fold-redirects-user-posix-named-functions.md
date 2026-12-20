# ssa:const_string_fold folds a program's own function that has a POSIX/BSD string name

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-20 (variant test while fixing docs/bugs/string-calls-redirects-user-posix-named-functions.md) · **Reported by:** Qwen4 35B-A3B Q8_0 (Strata 0.2.31)

## Summary
A program may define its own external `strchr`, `index`, ... (names outside ISO C) with a prototype that does not
match the library's. The frontend redirect and the `string_calls` pass keep such a call (the fix of
docs/bugs/string-calls-redirects-user-posix-named-functions.md), but pass `ssa:const_string_fold` still resolves the
callee by name and folds the call with the library's semantics when the arguments are constant strings: the program's
function never runs.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) size_t strchr(const char *s, int c) { return s[1]; }
int main(void) { printf("%d\n", (int)strchr("abc", 98)); return 0; }
```

| | output |
|---|---|
| gcc -O0/-O2 | `98` |
| tcc -O0 | `98` |
| tcc -O1/-O2/-Os | `268455973` (the fold replaces the call with `__tcc_strchr`'s result, the address of `"abc"+1`) |

With `TCC_DISABLE_PASS=ssa:const_string_fold` the -O1/-O2/-Os difference is gone and the program's `strchr` runs.
Registered as tests/ir_tests/NNN_const_string_fold_user_posix_names.c (xfail); -O0 passes, -O1/-O2/-Os fail.

## Root cause
Pass: `ssa:const_string_fold`, source/opt/ssa/string/const_string_fold.c:tcc_ir_ssa_opt_const_string_fold
(`const_string_fold_core`, lines 565-576): the callee name is resolved via `ir_opt_helper_table_name` +
`resolve_str_builtin_id` and the handler folds the call without checking the callee's declared prototype.
Missing condition (the one docs/bugs/string-calls-redirects-user-posix-named-functions.md named for the frontend
and the `string_calls` pass): the callee is the library function, i.e. its declared prototype is compatible with
that function's.

## Regression lock
tests/ir_tests/NNN_const_string_fold_user_posix_names.c, registered `--xfail` (strict) against this report.

## Likely fix
Gate `const_string_fold_core` with `str_builtin_decl_matches(callee, id)`, the helper the fix of
docs/bugs/string-calls-redirects-user-posix-named-functions.md added in source/opt/util/const_string_eval.c.

**Fix complexity:** S