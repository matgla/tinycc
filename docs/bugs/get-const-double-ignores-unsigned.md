# Constant folding reads an unsigned int/long long operand as signed (copysignl(4000000000u, 1.0) = 2.94967e+08)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `unary_builtin_fp2`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`get_const_double` converts a `VT_INT` / `VT_LLONG` constant through `int` / `long long` without looking at
`VT_UNSIGNED`. `__builtin_copysignl(4000000000u, 1.0)` folds to `copysign(-294967296.0, 1.0)` = `294967296`.
Found through `out/d.c` (judged `o0`).

## Reproducer
`out/cs_uns.c`:
```c
#include <stdio.h>
int main(void) {
  printf("%g\n", (double)__builtin_copysignl(4000000000u, 1.0));
  return 0;
}
```
| | output |
|---|---|
| hosts (gcc -O0, clang -O2) | `4e+09` |
| tcc -O0, -O1, -O2, -Os | `2.94967e+08` |

## Root cause
Pass: none (front end constant folding). source/frontend/gen/op/fold_math.c:475 `get_const_double`, lines 486-493:
`case VT_INT: return (double)(int)sv->c.i;` and `case VT_LLONG: return (double)(long long)sv->c.i;`, called from
fp2.c:407-408 (copysignl fold). Other callers (objsize.c:1367 snprintf folding, the math-call folds in fold_math.c)
may be reached the same way; not tried.
Missing condition: an operand with `VT_UNSIGNED` is converted as unsigned.

## Regression lock
none

## Likely fix
In `get_const_double` (and `get_const_float` if it has the same switch) return `(double)(uint32_t)` /
`(double)(uint64_t)` (and the unsigned short/char forms) when `sv->type.t & VT_UNSIGNED`.

**Fix complexity:** S

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `unary_builtin_fp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The constant fold of `__builtin_copysign` / `copysignf` accepts integer constants and converts them
ignoring `VT_UNSIGNED`, so the sign and the magnitude can both be wrong.

## Reproducer
`out/ai.c` (judge: hit). Core:

```c
static inline __attribute__((always_inline)) double cs(unsigned s) { return __builtin_copysign(1.0, s); }
/* printf("%f\n", cs(4294967295u)); */
```
| | `cs(4294967295u)` |
|---|---|
| gcc, clang | `1.000000` |
| tcc -O0 | `1.000000` |
| tcc -O1, -O2, -Os | `-1.000000` |

Run on QEMU (mps2-an505, `tcc_run`); judge verdict `hit`. At -O0 the always_inline call is not folded with a
constant; from -O1 `inline_subst_const_arg` hands the constant to the fold. No TCC_DISABLE_PASS gate (front end).

Written directly (`out/k.c`) it is wrong at -O0 too:

| expression | want | tcc |
|---|---|---|
| `__builtin_copysign(1.0, 4294967295u)` | 1.0 | -1.0 |
| `__builtin_copysign(3000000000u, 1.0)` | 3000000000.0 | 1294967296.0 |
| `__builtin_copysign(1.0, (unsigned char)200)` | 1.0 | -1.0 |
| `__builtin_copysign(1.0, 18446744073709551615ull)` | 1.0 | -1.0 |
| `__builtin_copysignf(1.0f, 4294967295u)` | 1.0 | -1.0 |

## Root cause
`source/frontend/gen/builtin/fp.c:unary_builtin_fp` (lines 463-478) folds through
`source/frontend/gen/op/fold_math.c:get_const_double` / `get_const_float`, whose integer cases cast to
`int`, `short`, `char` (host signedness) and `long long`.

Missing condition: an integer constant operand must be converted according to its signedness before folding.

## Regression lock
None.

## Likely fix
In the fold, `gen_cast` both operands to the result type before reading them, or honour `VT_UNSIGNED`
in the two getters (other callers of the getters share the defect's source).

**Fix complexity:** S
