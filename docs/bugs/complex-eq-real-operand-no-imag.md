# `_Complex` ==/!= against a real operand reads the real operand's imaginary part from beside it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of gen_op_impl) · **Reported by:** claude-sonnet-5-5

## Summary

`z == s` / `s != z` with `z` a `_Complex` of any element type and `s` a non-constant real integer or float (or a constant `double`) is
wrong: the real operand is given `VT_COMPLEX` without any imaginary half, and the component comparison reads a second element from
the memory next to it. Judge verdict `o0`: tcc -O0 differs from clang/gcc; the other levels were not run separately.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int c2(int _Complex z, int s) { return z != s; }
int main(void)
{
  int _Complex zi; __real__ zi = -1; __imag__ zi = 0;
  printf("%d\n", c2(zi, -1));
  return 0;
}
```

Hosts print `0`, tcc -O0 prints `1`. More: `out/g1.c` (`double _Complex a != double b`: host 0, tcc 1), `g2`..`g8` (float, short, int,
`b == a` and `b != a`; all wrong), `j1.c` (`double _Complex a == 1.0`: host 1, tcc 0), `b4.c` (`float _Complex a != double b`).
Programs: `out/b2.c`, `out/g1.c`..`g8.c`, `out/j1.c`, `out/b4.c`.

## Root cause

source/frontend/gen/op/op.c:gen_op_impl lines 980-996 (integer) and 1037-1040 (float): a real operand only gets `type.t |= VT_COMPLEX`; only an
integer *constant* is masked (987, 994). A non-constant real operand, or a float constant, has no imaginary half, and
gen_complex_int_cmp / gen_complex_float_cmp (complex.c) read it at offset `elem_size`. (a == 1 with an int constant, `j4`, is fine.)

Missing condition: a real operand of a complex ==/!= must be materialised as a (value, 0) pair (as the `/` branch at 1084-1101 does with gen_cast) before the decomposition.

## Likely fix

Reuse the scalar-to-complex gen_cast of the division branch for both comparisons, or make the comparison helpers push 0 for the imaginary part of an operand that was not complex.

**Fix complexity:** S
