# The value of `c ? a : b` on `_Complex float` is used as an address by `*` and `+`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of gen_complex_float_mul) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`(c ? a : b) * b` stops at run time (exit 1 under the judge, no output).

## Reproducer
`out/cond.c`
```c
#include <stdio.h>
#define P(z) do{double _r=__real__(z),_i=__imag__(z);printf("%g ",_r);printf("%g\n",_i);}while(0)
#define NI __attribute__((noinline))
NI void g(_Complex float a,_Complex float b,int c){ P((c?a:b)*b); }
int main(void){ g(1+2i,3+4i,1); g(1+2i,3+4i,0); return 0; }
```
Hosts `-5 10 / -7 24`, tcc -O0 exit 1 with no output. `out/condadd.c` (the same with `+`) fails the same way, and so does `g` of `out/rval.c`. At -O1 cond.c faults with BFAR=0x3F800004 (the float 1.0 plus 4 used as an address).

Judge verdict `o0`; tcc -O1 (tcc_run) is wrong as well.

## Root cause
Pass: none (front end). `source/frontend/gen/op/complex.c:gen_complex_float_mul`, lines 1246-1251: every non-constant complex operand is taken for an lvalue. The `?:` result is a 64-bit value `T0`; `incr_offset` makes `T0 ADD #4` and dereferences it. Same condition as complex-div-result-used-as-address.md, on the `?:` path, which a fix to `/` alone leaves open.

Missing condition: a complex operand that is not an lvalue must be stored to a held temp slot before it is split into parts.

## Regression lock
none

## Likely fix
Materialise non-lvalue, non-constant complex operands into a temp local at the start of the function (and of gen_complex_float_arith), or make `?:` yield a local lvalue.

**Fix complexity:** M
