# `__tcc_*_chk` helpers abort when the run-time size argument is (unsigned long)-1, which means "unknown size"

**Status:** open · **Severity:** correctness (miscompile: a valid program aborts) · **Found:** 2026-12-10 (Sonnet review of `__tcc_strcpy_chk`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`__builtin___strcpy_chk(d, s, sz)` with `sz` a run-time value. In the fortify contract (gcc, clang, glibc's
`__strcpy_chk`) a size of `(size_t)-1` means "object size unknown": no check, a plain copy. tcc redirects the call
to `__tcc_strcpy_chk` (lib/builtin.c), whose first test is `if (size == (unsigned long)-1) __tcc_chk_fail_or_abort();`,
so a valid call aborts with "*** buffer overflow detected ***: terminated" (rc 1). The frontend
(source/frontend/gen/builtin/chk.c:242) folds the -1 case to the plain function only when the size is a
compile-time constant. Wrong at every level.

The test comes from gcc's torture-test library (gcc.c-torture/execute/builtins/lib/chk.c), where it is a test oracle
("GCC should always optimize a constant -1 into strcpy"); it was copied into the runtime with the gcc testsuite
(commit 708e2f5307). As a runtime function it rejects valid calls.

## Reproducer
```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) int f1(char *d, const char *s, unsigned long sz) { __builtin___strcpy_chk(d, s, sz); return (int)strlen(d); }
__attribute__((noinline)) int f2(char *d, const char *s, unsigned long n, unsigned long sz) { __builtin___strncat_chk(d, s, n, sz); return (int)strlen(d); }
int main(void)
{
  char b[16] = "x";
  printf("%d\n", f1(b, "hello", 16));
  printf("%d\n", f2(b, "abc", 2, 16));
  printf("%d\n", f2(b, "abc", 10, 16));
  printf("%d\n", f1(b, "world", (unsigned long)-1));
  return 0;
}
```
| | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `5 7 10 5`, rc 0 |
| tcc -O0 (judge `o0`) | `5 7 10`, then "*** buffer overflow detected ***: terminated", rc 1 |
| tcc -O1 / -O2 / -Os | same as -O0 |

File: out/a1.c.

## Root cause
Pass: none (runtime helper in libtcc1). lib/builtin.c, the first test of each helper:
`__tcc_strcpy_chk` line 1069 (shown by the program), and the same line, read from the source, in
`__tcc_stpcpy_chk` 1079, `__tcc_stpncpy_chk` 1089, `__tcc_strncpy_chk` 1099, `__tcc_strcat_chk` 1109,
`__tcc_strncat_chk` 1123.
Missing condition: a size of -1 means "unchecked" and must skip the length test and call the plain function.

## Regression lock
none

## Likely fix
Replace the -1 test by `if (size != (unsigned long)-1) { ...checks... }` in each helper (keep
`__tcc_chk_record_call()` where it is). The gcc builtins torture tests run through these helpers (`chk_calls`,
`__chk_fail`); they rely on the frontend folding a constant -1, which stays, but run them after the change.

**Fix complexity:** S
