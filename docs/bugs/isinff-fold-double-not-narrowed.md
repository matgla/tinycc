# Constant `__builtin_isinff` tests a double argument without narrowing it to float

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `unary_builtin_fp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`__builtin_isinff(x)` converts `x` to float. The runtime path does; the constant fold picks the format
from the argument's own type, so a finite double beyond float range is reported as not infinite.

## Reproducer
`out/ai2.c` (judge: hit; hosts use `__builtin_isinf((float)(x))`). Core:

```c
static inline __attribute__((always_inline)) int f(double x) { return __builtin_isinff(x) != 0; }
/* printf("%d\n", f(1e300)); */
```
| | `f(1e300)` |
|---|---|
| gcc, clang (`isinf((float)x)`) | `1` |
| tcc -O0 | `1` |
| tcc -O1, -O2, -Os | `0` |

Run on QEMU (mps2-an505, `tcc_run`); judge verdict `hit`. From -O1 the inlined constant reaches the fold
(`inline_subst_const_arg`, fp.c:354). No TCC_DISABLE_PASS gate (front end).

`__builtin_isinff(1e300) != 0` written directly gives `0` at -O0 too (`out/k2.c`).

## Root cause
`source/frontend/gen/builtin/fp.c:unary_builtin_fp` lines 358-389: `bt` is the argument's type and
`tok1 == TOK_builtin_isinff` is consulted only on the runtime path (line 426).

Missing condition: the constant must be converted to the builtin's parameter type before it is classified.

## Regression lock
None.

## Likely fix
`gen_cast` to float before the constant test when `tok1 == TOK_builtin_isinff`.

**Fix complexity:** S
