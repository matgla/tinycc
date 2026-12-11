# ts_type truncates a function type at 255 characters, so distinct pointer types share a -Wtainted-format shape (and -Wcross-tu signature)

**Status:** open · **Severity:** correctness (false diagnostic; the cross-TU mismatch check can also miss) · **Found:** 2026-12-09 (Sonnet review of `ts_anon` group, typesig.c) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`ts_type` writes a function type's parameter list into `char buf1[256]` (typesig.c:102, VT_FUNC case 164-192) with
`pstrcat`, which silently truncates. Two function types whose spelling differs only past character 255 get the same
string. `taint_shape` (ir/taint.c:470-478) uses that string, via `tcc_typesig_type`, as the key of "a call through a
pointer of type A may reach function B", and `-Wcross-tu` compares the same strings across units.

## Reproducer
`out/shape_trunc.c` (`// diag: -Wtainted-format`):
```c
// diag: -Wtainted-format
#include <stdio.h>
#define P U,U,U,U,U,U,U,U,U,U,U,U,U,U,U
typedef unsigned long long U;
__attribute__((noinline)) static void say(const char *s, P, short z) { printf(s); }
__attribute__((noinline)) static void quiet(const char *s, P, int z) { printf("%s", s); }
__attribute__((noinline)) int run(int argc, char **argv)
{
  void (*fp)(const char *, P, int) = argc ? quiet : quiet;
  void (*keep)(const char *, P, short) = argc > 100 ? say : 0;
  if (keep)
    keep("x", 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0);
  fp(argv[1], 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0);
  return 0;
}
int main(int argc, char **argv)
{
  return argc > 5 ? run(argc, argv) : 0;
}
```
`say` (tainted-format `printf(s)`) has its address taken, but the only untrusted call goes through
`fp`, whose type ends in `int`, not `short`, and which holds `quiet` only: no warning is correct.

| | diagnostics |
|---|---|
| expected (no expect comment) | none |
| tcc -O0, -O1, -O2, -Os | `5: warning: the format of 'printf' comes from untrusted input: write printf("%s", ...)` (+ note at line 18) |

Controls: `out/shape_short.c` (3 x `U` instead of 15, string short enough): no warning at any level. The same 15-`U`
program with the differing parameter moved first (`say(const char *, short, P)` / `fp(const char *, int, P)`), so
the difference falls inside the first 255 characters: no warning. Only the position of the difference changed, so the
truncation is the cause.

## Root cause
Pass: none (front end type signature, used by the taint check). source/frontend/gen/decl/typesig.c:`ts_type`, VT_FUNC
case (lines 164-192): `buf1[256]` is filled by `pstrcat` (truncating) from the parameter strings; the tail of a long
parameter list, including a differing last parameter, is lost. The same truncation can happen in `buf2[256]` per
parameter (line 181), `m[256]` in `ts_anon` (line 60), `buf[512]` in `taint_shape` (taint.c:472) and `sig[512]` in
`tcc_typesig_unit` (typesig.c:464) (those four are by reading, not run).

Missing condition: ts_type does not detect that its output was truncated, so a truncated signature is used as a type identity.

## Regression lock
none

## Likely fix
Build the signature in a growing CString (or have ts_type report truncation) and, when it would be truncated, fall
back to an unmatchable/always-match marker (for taint, treat as an "open" shape; for cross-tu, skip the record), or
hash the full text.

**Fix complexity:** M
