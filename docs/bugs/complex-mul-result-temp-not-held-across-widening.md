# Widening a `_Complex float` product on assignment converts into the product's own slot

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of `tcc_get_abi_softcall_name`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The result of a complex floating `*` is a temporary local that is not held while it is on the vstack. If an earlier
complex operation left a free temporary at least as large as the widened type, assigning the product to a wider complex
type allocates the product's own slot for the conversion. Storing the converted real part overwrites the source
imaginary part before it is read.

## Reproducer
```c
#include <stdio.h>
#include <complex.h>
__attribute__((noinline)) void f(double complex a, float complex b, float s)
{
  double complex p = a + s;
  double complex q = s * b;
  printf("%g %g\n", creal(p), cimag(p));
  printf("%g %g\n", creal(q), cimag(q));
}
int main(void) { f(1.0 + 2.0 * I, 3.0f + 1.0f * I, 3.0f); return 0; }
```

| level | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `4 2` / `9 3` |
| tcc -O0, -O1, -O2, -Os | `4 2` / `9 2.53125` |

Judge verdict `o0` (`out/j.c`; also `out/c.c` function `cd`, `out/g.c` function `q2`, `out/h.c` function `q6`); -O1,
-O2 and -Os were run on QEMU (`tcc_run`) and print the same wrong line. Without the `p = a + s` line the result is right
(`out/h.c`, function `q2`).

-O0 code of `out/i.c`:
```
str  r0, [r7, #40]     ; product, real (float)
str  r0, [r7, #44]     ; product, imag (float)
ldr  r0, [r7, #40]
bl   __aeabi_f2d
strd r0, r1, [r7, #40] ; widened real overwrites [44]
ldr  r0, [r7, #44]     ; reads the high word of 9.0 -> 2.53125
```

## Root cause
Pass: none (front end).
`source/frontend/gen/op/complex.c: gen_complex_float_mul` takes the result slot at line 1193, discards its temp vreg
(`(void)res_vr`) and pushes the result with `vr = -1` (line 1327). `get_temp_local_var`
(`source/frontend/gen/value/load.c:57`) keeps a slot only for vstack entries that carry its temp vreg, so
`source/frontend/gen/store/vstore.c:615`, converting the element type, gets the same slot.

Missing condition: the product's slot must stay reserved while the product is on the vstack.

Related: `complex-mul-result-overwrites-operand.md` (the same temporaries are given back too early, but there the
multiplication overwrites its own operand) and `complex-llong-const-cast-temp-slot-not-held.md` (same mechanism in
`gen_cast`). A fix of either does not necessarily cover this path.

## Regression lock
none

## Likely fix
Push the result with `vr = res_vr` and make the component stores of the multiplication work with it (as
`gen_complex_float_arith` does at lines 1091-1148), or give the result a frame slot of its own
(as `complex_cast_result_slot` in `gen/type/cast.c` does).

**Fix complexity:** S

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of gen_complex_float_mul) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`(a*b) - (c*d)` with floating `_Complex` operands: both products are written to the same frame slot.

## Reproducer
`out/twoadd.c`
```c
#include <stdio.h>
#define P(z) do{double _r=__real__(z),_i=__imag__(z);printf("%g ",_r);printf("%g\n",_i);}while(0)
#define NI __attribute__((noinline))
NI void f(_Complex double a,_Complex double b,_Complex double c,_Complex double d){ _Complex double r=(a*b)-(c*d); P(r); }
int main(void){ f(1+2i,3+4i,5+6i,7+8i); return 0; }
```
Hosts `8 -72`, tcc -O0 `0 0`. `out/two.c` (`+` and `*` of two products) is wrong too.

Judge verdict `o0`; tcc -O1 (tcc_run) is wrong as well.

## Root cause
Pass: none (front end). `source/frontend/gen/op/complex.c:gen_complex_float_mul`, line 1327: the result is pushed with `vr = -1`, so `get_temp_local_var` (value/load.c) does not see the slot as used and hands it to the second product (IR: both store `StackLoc[-64]`). Unlike complex-mul-result-overwrites-operand.md the clobbered value is not an operand of the clobbering multiplication, so computing all four products before the first store does not fix it.

Missing condition: the temp slot of a result still on the vstack must be marked as used.

## Regression lock
none

## Likely fix
`result.vr = res_vr;` at line 1327 (line 1194 discards it). The operand case of the other report needs its own change.

**Fix complexity:** S
