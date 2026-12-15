# Inline asm constraint preference hints (`*`, `#`) are rejected as `unknown constraint`

**Status:** open · **Severity:** rejects-valid · **Found:** 2026-12-15 (local review of `arm_thumb_asm__asm_sym_here_11`) · **Reported by:** Antigravity

## Summary

`asm_compute_constraints` calls `constraint_priority` directly on each character of an inline asm constraint string without stripping or skipping GCC register-preference hint characters (`*` and `#`). While `asm_check_constraints` handles `*` and `#` before calling `constraint_priority`, `asm_compute_constraints` fails on `*` or `#` with `error: unknown constraint`.

## Reproducer

Tested with `./libs/tinycc/armv8m-tcc -ccompat -fno-pic -mno-sb-relative-got -c`, `arm-none-eabi-gcc -march=armv8-m.main -mthumb -O2 -c`, and `clang --target=arm-none-eabi -march=armv8-m.main -mthumb -O2 -c`:

```c
#include <stdio.h>

__attribute__((noinline)) static int add_one(int x)
{
    int r = x;
    __asm__ volatile("" : "+r"(r) : "*r"(x));
    return r + 1;
}

int main(void)
{
    printf("%d\n", add_one(41));
    return 0;
}
```

- `arm-none-eabi-gcc` and `clang`: exit `0` (valid GCC constraint preference hint).
- `armv8m-tcc -c`: exits `1` with `error: unknown constraint '*'`.

## Root cause

`source/backend/arch/arm/thumb/arm-thumb-asm.c:848-894` (`constraint_priority`) and `arm-thumb-asm.c:1034,1109` (`asm_compute_constraints`):

- `asm_check_constraints` (`arm-thumb-asm.c:935-950`) handles `*` (skip next character for register-preference calculation) and `#` (skip to next `,` alternative), but `asm_compute_constraints` (`arm-thumb-asm.c:1034`) passes the raw constraint string characters straight to `constraint_priority` (and its selection loop at line 1109 also walks raw characters), causing `constraint_priority` to return `-1` and emit `error: unknown constraint`.

## Regression lock

none.

## Likely fix

Strip or skip `*` (ignore the following letter for preference) and `#` (skip remaining characters up to `,` or end of constraint) consistently in `asm_compute_constraints` (or handle `*`/`#` in `constraint_priority` / a shared constraint iterator).

**Fix complexity:** S
