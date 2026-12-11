# `_Complex int` combined with a `float`/`double` operand is not converted to the floating complex type

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `gen_op_impl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`+ * /` between a `_Complex` integer and a floating scalar (a GNU extension: the result is a floating `_Complex`) gives wrong parts. `/` truncates the scalar to int and divides in integers; `+` and `*` with a `double` read a wrong imaginary part.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) void f(double s){
  _Complex int z = 7 + 9i;
  __asm__ volatile("" : : "r"(&z) : "memory");
  _Complex double q = z / s;
  printf("%f %f\n", __real__ q, __imag__ q);
}
__attribute__((noinline)) void g(double s){
  _Complex int z = 3 + 4i;
  __asm__ volatile("" : : "r"(&z) : "memory");
  _Complex double q = s / z;
  printf("%f %f\n", __real__ q, __imag__ q);
}
int main(void){ f(2.0); g(25.5); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `3.500000 4.500000` / `3.060000 -4.080000` |
| tcc -O0, -O1, -O2, -Os | `3.000000 4.000000` / `3.000000 -4.000000` |

Judge verdict `o0` (`out/b.c`); every level run on QEMU through `tcc_run`. tcc's numbers are the integer quotients
`(7+9i)/2` and `25/(3+4i)`.
`out/h.c`, function `g` (`z + 2.5`, `z * 2.5` with `z = 3+4i`, judge `o0`): hosts `5.5 4` / `7.5 10`, tcc at every
level `5.5 1` / `7 1075576832`. Control `out/m.c` (assign `z` to a `_Complex double` first): same as the hosts.

## Root cause

Pass: none (front end, every level). `source/frontend/gen/op/op.c: gen_op_impl`. The branches at 1062 (`+ -`), 1077 (`*`) and 1092 (`/`) are taken when either base type is floating, but the widening at 1015-1017 needs both to be floating, so an integer `_Complex` operand reaches them unconverted. At 1096-1101 the scalar is cast to the element type of the complex operand (`scalar_ct.t = cplx_type.t & ~VT_COMPLEX`) even when that is an integer and the scalar is floating. Which reads give the `+`/`*` imaginary garbage was not traced (inference: the component code takes the element size of the floating operand).

Missing condition: an integer `_Complex` operand of an operation with a floating operand must first be converted to the `_Complex` of the common floating type.

## Regression lock

none

## Likely fix

Before the complex branches, when one operand is an integer `_Complex` and the other is floating, `gen_cast` the integer one to the floating complex type (as lines 1020-1032 do), and recompute `t1`/`bt1`. Check `==`/`!=` too.

**Fix complexity:** S

## Second way
(of complex-int-with-floating-operand-not-converted.md: there the floating operand is a scalar; here it is a
floating `_Complex`.)

`out/b2.c` (also `out/b1.c` and `out/a2.c` `g6`):

```c
#include <stdio.h>
__attribute__((noinline)) double _Complex k1(double _Complex z){ return z + (2 + 3i); }
__attribute__((noinline)) double _Complex k2(double _Complex z){ return (2 + 3i) * z; }
__attribute__((noinline)) double _Complex k3(double _Complex z, int _Complex w){ return z * w; }
__attribute__((noinline)) float _Complex k4(float _Complex z){ return z * (2 + 3i); }
__attribute__((noinline)) double _Complex k5(double _Complex z){ return z * 3i; }
__attribute__((noinline)) double _Complex k6(double _Complex z){ return z * (2 + 0i); }
int main(void){
 double _Complex d; float _Complex f; int _Complex w = 2 + 3i;
 d = k1(1.0+2.0i); printf("%f %f\n",__real__ d,__imag__ d);
 d = k2(1.0+2.0i); printf("%f %f\n",__real__ d,__imag__ d);
 d = k3(1.0+2.0i, w); printf("%f %f\n",__real__ d,__imag__ d);
 f = k4(1.0f+2.0fi); printf("%f %f\n",(double)__real__ f,(double)__imag__ f);
 d = k5(1.0+2.0i); printf("%f %f\n",__real__ d,__imag__ d);
 d = k6(1.0+2.0i); printf("%f %f\n",__real__ d,__imag__ d);
 return 0;}
```

| | k1 `+` | k2 | k3 | k4 | k5 | k6 |
|---|---|---|---|---|---|---|
| gcc, clang (ASan, UBSan) | `3 5` | `-4 7` | `-4 7` | `-4 7` | `-6 3` | `2 4` |
| tcc -O0 | `3 5` | `-2147483648 0` | `-536922906 268461458` | `-0 0` | `0 0` | `-0 0` |
| tcc -O1, -O2, -Os | `3 5` | `-2147483648 -2130706440` | `2 4` | `-0 0` | `0 0` | `-0 0` |

`out/b1.c`: `z * (2 + 3i)` and `z * (-2 + 3i)` give `0 0` at every level (hosts `-4 7`, `-8 -1`); `z / (-2 + 3i)` gives
`-0.75 -0.25` (hosts `0.307692 -0.538462`). `z * (2.0 + 3.0i)` is right. The judge's verdict is `o0`; -O1/-O2/-Os
were run on QEMU through `tcc_run`.

Code: source/frontend/gen/op/op.c:1015-1017 converts a `_Complex` operand only when both base types are floating, so
a `_Complex int` operand reaches the floating `*` branch (op.c:1077, `gen_complex_float_mul`) and the `/` path to
`__divdc3` unconverted. `gen_complex_float_mul` (source/frontend/gen/op/complex.c:1178) takes `bt` from the left
complex operand and says both operands were already promoted. So it reads the packed `_Complex int` constant (in
`PUSH_FCOMP`) or its memory as two doubles or floats. When the left operand is the `_Complex int` (k2), `bt` is int and
the whole product is computed in the wrong type. `+`/`-` work because `gen_complex_float_arith` (complex.c:989-995)
takes the floating base type and converts each int part (`complex_const_components`, called at complex.c:1011-1013).
`complex_const_components` is not at fault.

Missing condition (as in the main report): an integer `_Complex` operand of an operation with a floating operand,
here a floating `_Complex` one, must first be converted to the floating `_Complex` type.

Fix: the main report's fix should also cover the case where both operands are `_Complex` (cast the integer
complex operand when the other base type is floating). Add these programs to its test.
