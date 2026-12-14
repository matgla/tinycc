# (_Bool) of a non-constant complex value tests only the real part

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of gen_cast) · **Reported by:** claude-sonnet-5-5

## Summary
`(_Bool)z`, and `z ? a : b` / `if (z)`, for a runtime `float _Complex` or `double _Complex` with real part 0 and
imaginary part nonzero gives false. C requires true (complex converts to _Bool as "both parts zero -> 0").

## Reproducer
`out/c1.c` (judge verdict "o0": hosts agree, tcc -O0 differs; the code is frontend-generated, so every level has it).
```c
__attribute__((noinline)) int cbd(double _Complex z){ return (_Bool)z; }
__attribute__((noinline)) int cbif(double _Complex z){ return z ? 1 : 0; }
/* z = 0.0 + 0.5*I */
```
Hosts: `1 1 0 1`; tcc: `0 0 0 0` (cbf, cbd, !z, z?1:0).  `!z` is right, `(_Bool)z` and `z ? :` are wrong.

## Root cause
source/frontend/gen/type/cast.c: gen_cast line 388 sends the cast to gen_cast_complex_runtime; there (line 250-255)
`src_complex && !dst_complex` strips VT_COMPLEX and casts the real element, whatever the destination.  For dst _Bool that
is `real != 0`.

Missing condition: a cast from complex to _Bool must test the imaginary element as well (real != 0 || imag != 0).

## Regression lock
none

## Likely fix
In gen_cast_complex_runtime, when dst is VT_BOOL build `(re != 0) | (im != 0)` from the two elements (gen_test_zero on each,
OR the results) instead of casting the real element only.

**Fix complexity:** S
