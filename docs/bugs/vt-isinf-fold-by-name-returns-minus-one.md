# value_tracking folds a call named `isinf` with a constant -inf to -1, but the called function (the runtime's too) returns 1

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (Sonnet review of `vt_try_fold_float_classify`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`vt_try_fold_float_classify` folds a call to a function merely *named* `isinf` (or `isinff`, `__isinf`, `__isinfd`,
`__isinff`) once its argument is a known constant, and gives -1 for -inf (the glibc convention). The shipped runtime
`isinf` (lib/builtin.c:331, weak) returns 0/1, and so does a user's own function of that name. The call runs at -O0 and
is folded at -O1/-O2/-Os, so the levels differ.

## Reproducer
`out/e.c`:
```c
#include <stdio.h>
__attribute__((noinline)) int isinf(double x) { return x > 1.7e308 || x < -1.7e308; }
__attribute__((noinline)) int ninf(void) { double d = -1e300; d = d * 1e300; return isinf(d); }
__attribute__((noinline)) int pinf(void) { double d = 1e300; d = d * d; return isinf(d); }
int main(void) {
  printf("%d\n", ninf());
  printf("%d\n", pinf());
  return 0;
}
```
| | output |
|---|---|
| hosts (gcc, clang, ASan/UBSan), tcc -O0 | `1` `1` |
| tcc -O1, -O2, -Os | `-1` `1` |
| tcc -O1, -O2, -Os with TCC_DISABLE_PASS=value_tracking | `1` `1` |

The same with the runtime's own `isinf` (no user definition; hosts not comparable, glibc's `isinf` returns -1):
```c
#include <stdio.h>
extern int isinf(double);
__attribute__((noinline)) int ninf(void) { double d = -1e300; d = d * 1e300; return isinf(d); }
int main(void) { printf("%d\n", ninf()); return 0; }
```
tcc -O0: `1` (lib/builtin.c isinf), tcc -O1: `-1`.

## Root cause
Pass: value_tracking (TCC_DISABLE_PASS=value_tracking restores `1`). source/opt/flat/scalar/value_tracking.c,
`vt_try_fold_float_classify`, line 512: `result = isinf(v) ? (signbit(v) ? -1 : 1) : 0;`. The callee is recognised
by name only (`vt_fname_match`, lines 492-497), and the value it models (glibc's sign) is not what the runtime
`isinf` (lib/builtin.c:331, `exp == 0x7FF && mant == 0`) or a user function of that name returns. Related to
isinf-sign-runtime-never-negative.md (the `__builtin_isinf_sign` lowering to the same 0/1 runtime call), but this is
a different site (the optimizer's fold).
Missing condition: the folded value equals what the callee actually returns (1, not -1, for -inf with the 0/1 runtime), or the callee is known to be the modelled library function.

## Regression lock
none

## Likely fix
Fold to `isinf(v) ? 1 : 0` (what the runtime returns), and leave the call alone when the callee is defined in the unit
(user's own function).

**Fix complexity:** S
