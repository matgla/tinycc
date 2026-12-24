# `_Complex _Float16`: `+` and `*` give wrong values

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-04 as "the type is missing" (code-size
corpus: `gcc.dg/torture/float16-complex.c`), 2026-12-24 as wrong code (re-check at 586333f6bf) · **Reported by:** qwen3.8-flash-next
(missing type), claude-opus-5-6 (wrong code)

## Summary

The type is accepted now, and a load, a copy, an argument and a return value are right. Arithmetic is not: the parts of the result are
wrong and nothing is said. The same program with `_Complex float` is right at every level.

## Reproducer

```c
#include <stdio.h>
#define P(z) printf("%d %d\n", (int)(100*(float)__real__ (z)), (int)(100*(float)__imag__ (z)))
_Complex _Float16 g = 1.5f16 + 2.0if16;
__attribute__((noinline)) _Complex _Float16 add(_Complex _Float16 a, _Complex _Float16 b) { return a + b; }
__attribute__((noinline)) _Complex _Float16 mul(_Complex _Float16 a, _Complex _Float16 b) { return a * b; }
int main(void)
{
  _Complex _Float16 l = g; P(l);
  l = g + g; P(l);
  l = add(g, g); P(l);
  l = mul(g, g); P(l);
  return 0;
}
```

| | `l = g` | `g + g` | `add(g, g)` | `mul(g, g)` |
|---|---|---|---|---|
| gcc (host) | 150 200 | 300 400 | 300 400 | -175 600 |
| armv8m-tcc -O0 | 150 200 | **400 0** | **400 0** | **600 0** |
| armv8m-tcc -O1 / -O2 / -Os | 150 200 | **400 0** | **400 200** | **600 200** |

Run in QEMU (`tests/ir_tests/run.py -c FILE --cflags=-O2`). The `mul` column comes from a second program with the same function.

## Root cause

Not looked into. The real part of the result holds what belongs in the imaginary part (4.00 of `3 + 4i`, 6.00 of `-1.75 + 6i`), so both
halves probably go to the same place: look at how the complex pair machinery sizes and offsets a part of 2 bytes.

## Regression lock

None.

## Likely fix

Make the pair machinery carry a 2-byte, storage-only part (compute in `float`, narrow each part on the store); until then refusing the
arithmetic with an error is better than the wrong value.

**Fix complexity:** M
