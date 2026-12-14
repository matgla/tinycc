# Constant complex cast to an integer / _Bool type writes the wrong CValue field

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of gen_cast) · **Reported by:** claude-sonnet-5-5

## Summary
Casting a constant complex value (compile-time folded) to a real integer type, to _Bool, or a floating complex constant to an
integer complex type, yields garbage or 0.  Three faults in the constant-complex handlers of gen_cast.

## Reproducer
`out/c3.c`, `out/c4.c`, `out/c2.c` (judge verdict "o0": hosts agree, tcc -O0 differs; the fold is in the frontend, so all levels).
```c
int m4(void){ return (int)(7.9 + 2.0*I); }             /* host 7, tcc -858992640 (uninitialised bytes) */
int m5(void){ return (int)(7.9f + 2.0f*I); }           /* host 7, tcc 0 */
unsigned char m6(void){ return (unsigned char)(7.9 + 2.0*I); } /* host 7, tcc garbage */
int m2(void){ return (int)(int _Complex)(7+9*I); }     /* host 7, tcc 0 */
int k1(void){ return (_Bool)(1.5f + 0.0f*I); }         /* host 1, tcc 0 */
int n1(void){ return (_Bool)(3i); }                    /* host 1, tcc 0 (imaginary part ignored) */
int n5(void){ return (_Bool)(5 + 0i); }                /* host 1, tcc 5: _Bool holding 5 */
```
Host outputs c3: `7 7 7 7 7 7 7.0 7.0 7`; tcc: `0 0 7 -858992640 0 -858992640 7.0 -858992640.0 0`.
c4: host `1 1 0 5 1 5`, tcc `0 0 0 5 5 5`.

## Root cause
source/frontend/gen/type/cast.c: gen_cast.
1. Line 641-727 (float complex const): the "complex -> real scalar" tail stores only `c.f`, `c.d` or `c.ld` (lines 718-723); for
   an integer or _Bool destination `vtop->c.i` is never set (reads stale bytes of the CValue).
2. Same block, line 710-713: a float complex const cast to an INTEGER complex type is repacked with cplx_const_set, which packs two doubles;
   the integer-complex consumers (lines 625-631, 611-624) read `(imag << shift) | real`.
3. Line 625-631 (int complex const -> real): for dst _Bool the real part is masked and not normalised to 0/1 and the imaginary part is
   not tested; the type is relabelled _Bool with c.i = 5.

Missing condition: the destination's class (integer / _Bool / integer-complex) is not consulted when a complex constant is converted.

## Regression lock
none

## Likely fix
In the complex-float const block convert `src_real`/`src_imag` to the destination class: integer dst -> saturate/truncate as the scalar
const code below (lines 767-819), _Bool dst -> `(re != 0 || im != 0)`, integer-complex dst -> pack as integers.  In the
integer complex block for dst _Bool use `(re|im) != 0`.

**Fix complexity:** M
