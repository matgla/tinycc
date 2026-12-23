# `attr_format_end` leaks the `$`-operand table when a `-Werror=format` error ends the compilation inside `fmt_run`

**Status:** closed (fixed 2026-12-23: tracked `r.used` in `fmt_active_used` and freed it in `attr_checks_recover` / `attr_checks_reset` so fatal errors unwinding out of `fmt_run` do not leak it) · **Severity:** minor (memory leak on a fatal-error path) · **Found:** 2026-12-21 (fixing the double free of the format strings in the same function) · **Reported by:** Claude Sonnet 5.5, 2026-12-21

## Summary
`attr_format_end` runs each of a call's format strings through `fmt_run(&r)` with a stack-local `FmtRun r` and frees `r.used` (the table of operand numbers seen, `realloc`ed in the `$` handling, `attr_checks.c` ~line 719) only after `fmt_run` returns. When a diagnostic inside `fmt_run` is an error that ends the compilation (`-Werror=format` with `-fmax-errors=N`, or a plain `error()`), the error unwinds to `attr_checks_recover` and the pointer in `r` is lost: `fmt_call_free` frees `fc->fmts[]`, `fc->fmts`, `fc->args` and `fc->fa_str`, never `r.used`.

## Reproducer
Found by reading, not measured. Expected to show as a LeakSanitizer report of `tcc_realloc` from the `$` operand code in an ASan build of the compiler:
```c
int pf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void t(int x) { pf("%2$d %1$d %9$d", x, x); }
```
`armv8m-tcc -ccompat -c -Wall -Werror=format -fmax-errors=1 t.c` (the last operand is out of range: the error comes from inside `fmt_run` after `r.used` was grown).

## Root cause
`source/frontend/gen/expr/attr_checks.c:attr_format_end`: `r.used` is owned by a local that an error cannot reach. Either keep the table in the `FmtCheck` (freed by `fmt_call_free`) or free it before the first diagnostic that can unwind.

**Fix complexity:** S
