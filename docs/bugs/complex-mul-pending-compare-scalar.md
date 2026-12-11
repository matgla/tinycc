# `z * (a < b)` reads the comparison from stale flags

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of gen_complex_float_mul) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A comparison, `&&`, `||` or `!` as the right operand of a floating `_Complex` multiplication gives wrong parts.

## Reproducer
`out/cmp.c`
```c
#include <stdio.h>
#define P(z) do{double _r=__real__(z),_i=__imag__(z);printf("%g ",_r);printf("%g\n",_i);}while(0)
#define NI __attribute__((noinline))
NI void f(_Complex double z,int a,int b){ P(z*(a<b)); P(z*(a&&b)); P(z*!a); }
NI void g(_Complex float z,float a,float b){ P(z*(a<b)); P(z*(a||b)); }
int main(void){ f(3+4i,1,2); f(3+4i,0,2); g(3+4i,1,2); g(3+4i,2,0); return 0; }
```
Hosts `3 4 / 3 4 / 0 0 / 3 4 / 0 0 / 3 4 / 3 4 / 3 4 / 0 0 / 3 4`, tcc -O0 `3 0 / 3 4 / 0 4 / 3 0 / 3 0 / 3 0 / 3 4 / 3 -2.94439e-39 / 0 4 / 0 -2.94439e-39` (one line per `/`).

Judge verdict `o0`; tcc -O1 (tcc_run) is wrong as well.

## Root cause
Pass: none (front end). `source/frontend/gen/op/complex.c:gen_complex_float_mul`, lines 1186-1189: `saved_rhs` keeps a `VT_CMP`/`VT_JMP` value, which `vpop` backpatches and the later `vpushv` calls reuse twice. IR: the second `(cond=0x9c)` comes after soft-float calls with no new `CMP`.

Missing condition: a pending compare or jump operand must be materialised before it is copied and used twice.

## Regression lock
none

## Likely fix
Before line 1186, `if ((vtop->r & VT_VALMASK) >= VT_CMP) gv(RC_TYPE(vtop->type.t));`.

**Fix complexity:** S
