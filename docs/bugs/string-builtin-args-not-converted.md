# `__builtin_memset/strchr/...` pass arguments unconverted: a `long long` shifts the later ones

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (review of `unary_primary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The builtins are redirected to an unprototyped (K&R) symbol, so a `long long` where the library takes `int` or `size_t` goes in a register pair and the callee reads the wrong registers.

## Reproducer
`out/m2.c`, judged `o0` (every level run on QEMU with `tcc_run`).
```c
#include <stdio.h>
char buf[16];
__attribute__((noinline)) void ms(long long c){ __builtin_memset(buf, c, 3); }
__attribute__((noinline)) void sc(const char *s, long long c){ const char *p = __builtin_strchr(s, c); printf("[%s]\n", p ? p : "(null)"); }
int main(void){ ms('a'); printf("[%s]\n", buf); sc("xyzw", 'z'); return 0; }
```

| | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `[aaa] / [zw]` |
| tcc -O0, -O1, -O2, -Os | `[] / []` |

## Root cause
Pass: none (front end).
source/frontend/gen/expr/primary.c (`unary_primary`): lines 1761-1902: `vpush_typed_helper_func` with `func_old_*` types. Not the `__*_chk` path of `chk-builtin-fixed-args-not-converted-to-parameter-types.md`.
Missing condition: each argument is converted to the library function's parameter type.

## Regression lock
none

## Likely fix
Declare these helpers with full prototypes.

**Fix complexity:** M
