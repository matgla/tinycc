# A `1.0f16` / `1.0bf16` literal has type float, not `_Float16` / `__bf16`

**Status:** open · **Severity:** correctness (wrong type; wrong value through `...`) · **Found:** 2026-12-24 (while moving halves
to xmm on x86_64) · **Reported by:** claude-opus-5-6

## Summary
C23 6.4.4.3: a floating constant suffixed `f16` has type `_Float16`. tcc rounds the value to the half but leaves the constant
a `float`. `sizeof` and `_Generic` are wrong, and as a variadic argument it is promoted to `double`, so `va_arg(ap, _Float16)`
in the callee reads part of a double.

## Reproducer
```c
#include <stdio.h>
int main(void)
{
  printf("%d %d %d\n", (int)sizeof(1.0f16), (int)sizeof(1.0bf16), _Generic(1.0f16, _Float16: 1, float: 2, default: 3));
  return 0;
}
```
gcc prints `2 2 1`, tcc (ARM and x86_64, every level) `4 4 2`.

## Root cause
Pass: none (preprocessor numbers). `parse_number` (`source/frontend/tccpp.c`, the comments "It stays a float constant") returns
`TOK_CFLOAT` for both suffixes; there is no token kind for a half constant.

## Likely fix
Two token kinds beside `TOK_CFLOAT` (the 16-bit image in `tokc.i`), known to the token string code (`tok_str_add2`, `TOK_GET`,
`get_tok_str`), and a `VT_HALF` / `VT_BF16` constant for them in `unary()`.

**Fix complexity:** S
