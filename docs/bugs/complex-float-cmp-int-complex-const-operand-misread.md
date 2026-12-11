# Floating `_Complex` ==/!= against a constant `_Complex int` (`3+4i`) compares with the wrong value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-11 (Sonnet review of `gen_complex_float_cmp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When a floating complex value is compared with a constant integer complex (`3+4i`, GNU: `4i` is `_Complex int`),
`gen_complex_float_cmp` converts the whole packed constant `c.i` (real in the low word, imaginary in the high word) to
one double for the real part and uses 0 for the imaginary part. `a == 3+4i` compares `a` with
`17179869187 + 0i`, so it is false for `a = 3+4i`.

## Reproducer
Program: `out/b1.c` (also `out/a3.c`, functions e1, e2)
```c
#include <stdio.h>
__attribute__((noinline)) int e1(double _Complex a){return a==(3+4i);}
int main(void){ double _Complex d=3+4i; printf("%d\n",e1(d)); return 0;}
```

| | output |
|---|---|
| gcc, clang (-m32) | `1` |
| tcc -O0, -O1, -O2 | `0` |

Judge verdict `o0`; -O1 and -O2 run with `tcc_run` (claude-opus-5-5). a3.c line 1 (`float _Complex == 3+4i`,
`(3+4i) != double _Complex`): hosts `1 0 0 1`, tcc every level `0 0 1 1`.

IR before optimizations of `e1` at -O0: the real compare gets the double `0x4210000000C00000` (= 17179869187.0 =
`(double)(3 | 4ULL << 32)`, low word `#786432`), the imaginary compare gets `#0`:
```
0005: PARAM1[call_0] #786432
0006: CALL GlobalSym(1236) CALL #2
0011: PARAM1[call_1] #0
```

## Root cause
Pass: none (front end).
source/frontend/gen/op/complex.c:186-191 (right operand) and 219-223 (left operand), `gen_complex_float_cmp`: a
constant operand whose base type is not floating is treated as a real integer (`real = (double)c.i`, imag 0). That is
right for a real integer constant, which op.c:1045-1048 marks VT_COMPLEX before the call, but a `_Complex int`
constant arrives with both parts packed in `c.i`.
Missing condition: a constant integer operand that was already complex must be split into its parts (element size
`btype_size`, sign as the element type) and each part converted to double.

## Regression lock
none

## Likely fix
Pass the original VT_COMPLEX flags of the operands from gen_op_impl (as gen_complex_int_arith gets them), or in the
`!is_float` branch split `c.i` into low/high element halves when the constant was complex.

**Fix complexity:** S
