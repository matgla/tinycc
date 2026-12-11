# `#pragma comment(option, "-fsigned-char")` leaves `__CHAR_UNSIGNED__` defined

**Status:** open · **Severity:** correctness (wrong value of CHAR_MIN / CHAR_MAX) · **Found:** 2026-12-07 (Sonnet review of `tcc_predefs_base`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

The pragma makes plain `char` signed, but `__CHAR_UNSIGNED__` was already written into the `<command line>` buffer.
`<limits.h>` (include/limits.h:58) then gives `CHAR_MIN == 0` for a signed `char`.

## Reproducer

```c
#ifdef __TINYC__
#pragma comment(option, "-fsigned-char")
#endif
#include <stdio.h>
#include <limits.h>
__attribute__((noinline)) int f(int x) { char c = x; return (c < 0) == (CHAR_MIN < 0); }
int main(void) { printf("%d\n", f(-1)); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `1` |
| tcc -O0, -O1, -O2, -Os | `0` |

Judge verdict `o0` (`out/schar.c`); the other levels run on QEMU through `tcc_run`. `0` means `c < 0` held (the
pragma did make `char` signed) while `CHAR_MIN` was `0`. A second form, `out/opt.c` (`-funsigned-char` then
`-fsigned-char` by pragma, `#ifdef __CHAR_UNSIGNED__` tested directly), also prints `0` at every level, hosts `1`.

## Root cause

Pass: preprocessor (no IR pass). `source/frontend/tccpp.c:tcc_predefs_base`, lines 9380-9381, defines the macro once
from the command-line value of `s1->char_is_unsigned`. The `#pragma comment(option)` handler in the same file (line 5046)
calls `tcc_set_options` and does not update the macro.

Missing condition: `__CHAR_UNSIGNED__` must be defined exactly when plain `char` is unsigned, including after an option pragma changes it.

By reading only (not run): `__OPTIMIZE__`, `__OPTIMIZE_SIZE__`, `__SSP*__`, `__ARM_FP` and `__ARM_PCS_VFP` are written the same way.

## Regression lock

none

## Likely fix

After `tcc_set_options` in the pragma handler, define or undefine `__CHAR_UNSIGNED__` if `char_is_unsigned` changed.

**Fix complexity:** S
