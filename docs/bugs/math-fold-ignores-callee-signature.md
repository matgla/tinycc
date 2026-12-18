# `try_fold_math_call` folds a user-defined function with an incompatible signature by name

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `try_fold_math_call`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`try_fold_math_call` (and its call-site gate in `unary_funcall_body`) constant-folds any non-`static` call whose name is in `foldable_math_funcs` whenever the argument count and constancy match, without checking that the callee's declared signature matches the math library prototype or is not defined in the current translation unit. A program's own `int sin(int x)` is folded to `double sin(1.0)` and never called.

## Reproducer
`out/fold_bad_sig.c` (judge verdict: `o0`):
```c
#include <stdio.h>

__attribute__((noinline)) int sin(int x)
{
    return x + 42;
}

__attribute__((noinline)) static int call_sin(int sel)
{
    if (sel)
        return sin(1);
    return sin(5);
}

int main(void)
{
    printf("s=%d %d\n", call_sin(1), call_sin(0));
    return 0;
}
```
| compiler | output |
|---|---|
| hosts (`clang` ASan+UBSan, `clang -O2`, `gcc -O2`) | `s=43 47` |
| `tcc -O0` | `s=0 0` |

## Root cause
Pass: none (front end, every level). `source/frontend/gen/builtin/call.c:unary_funcall_body` (lines 1864-1885, 2260-2262) sets `can_try_fold = 1` and keeps `libcall_by_name_ok = 1` for any non-`static` symbol matching by name, and `source/frontend/gen/op/fold_math.c:try_fold_math_call` (lines 533-627) matches only `func_name` and `nb_args == fmf->num_args`, returning a `VT_DOUBLE`/`VT_FLOAT` `VT_CONST` even when the declared function takes and returns `int` (or is defined in this TU).

Missing condition: by-name math constant folding must run only when the callee is a direct call to an external function symbol whose declared return and parameter types are compatible with the library math function's prototype.

## Regression lock
none

## Likely fix
Verify in `unary_funcall_body` (or pass `call_func_sym` into `try_fold_math_call`) that the callee is a direct function call (`(call_func_sym->type.t & VT_BTYPE) == VT_FUNC`), is not user-defined in the TU (`!call_func_sym->c`), and has a prototype compatible with `(double) -> double` or `(float) -> float` (matching the `FoldType`).

**Fix complexity:** S
