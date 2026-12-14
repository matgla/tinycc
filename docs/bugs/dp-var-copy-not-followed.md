# -Wreturn-local-addr / -Wdangling-pointer: a pointer variable copied (or cast, or offset) from one that holds a local's address is not followed

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `lt_dangling_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`lt_dangling_check` (source/ir/lifetime.c) finds the variables to follow in a linear pre-pass: a VAR is followed only
when it is the destination of an instruction whose `frame` is set, and `frame` comes from a frame-address source or
a TEMP's `tflag`, never from a VAR source. So `int *p = &x; int *q = p; return q;` never makes `q` a followed
variable, and neither the return of `q` nor `g = q` (g a global) is reported at any level. Without the copy
(`return p;`, `g = p;`) both are reported. gcc -O2 reports every case.

## Reproducer
```c
// diag: -Wreturn-local-addr -Wdangling-pointer
#include <stdio.h>
int *g;
__attribute__((noinline)) void s1(int k) {
  int x = k;
  int *p = &x;
  int *q = p;
  g = q; // expect-warning: stored in global
}
__attribute__((noinline)) int *h4(int k) {
  int x = k;
  int *p = &x;
  int *q = p;
  return q; // expect-warning: may return the address
}
int main(void) { s1(1); g = 0; printf("%d\n", h4(1) != 0); return 0; }
```

`armv8m-tcc -ccompat -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -Wdangling-pointer -Wreturn-local-addr -c`:

| program (pack `out/`) | line | gcc -m32 -O2 | tcc -O0, -O1, -O2, -Os |
|---|---|---|---|
| d1.c s1 `q = p; g = q;` | 8 | `storing the address of local variable 'x' in 'g'` | nothing |
| d1.c s3 `q = p; return q;` | 20 | `function returns address of local variable` | nothing |
| c1.c h1 `char *q = (char *)p; return q;` | 7 | warning | nothing |
| c1.c h2 `p = &x[0]; q = p + 1; return q;` | 13 | warning | nothing |
| c1.c h3 `char *q = (char *)p + 1; return q;` | 19 | warning | nothing |
| c1.c h4 `int *q = p; return q;` | 25 | warning | nothing |
| a2.c f2 / b1.c g1 `q = (int *)((char *)p + 0)` | 7 | warning | nothing |
| b1.c g2 `q = (int *)((char *)p + 4)` | 13 | warning | nothing |
| control d1.c s2 `g = p;` | 13 | warning | `stored in global 'g', which outlives 's2'` |
| control e1.c w1 `return p;` | 8 | warning | `may return the address of a local variable (held in 'p')` |

Judge verdict `o0` for a2.c, b1.c (g1, g2), c1.c, d1.c. (d1.c's s2 expectation sits on line 14, the closing brace;
tcc and gcc both warn at line 13: that part of the d1.c difference is the program's stated line, not tcc.)

## Root cause
Pass: none (diagnostic).
Raw IR of h4 at -O0:
```
0000: V0 <-- P0 [LOAD]
0001: V1 <-- &V0
0002: V2 <-- V1 [LOAD]
0003: T3 <-- V2 [LOAD]
0004: RETURNVALUE T3
```
- source/ir/lifetime.c:8723-8728 (`lt_dangling_check`, pre-pass): `frame` is set from `dp_frame_source` /
  `lt_alloca_load`, or from `c.tflag` when src1 is a TEMP; a VAR source (V1 above) never sets it.
- source/ir/lifetime.c:8756-8760: only a VAR destination with `frame` set is added to `c.vars`, so V2 (`q`) is not
  followed; `dp_value`'s VAR case (8462-8466) returns 0 for it and the return / the store is silent.
That the dataflow would report once `q` is in `c.vars` is an inference from the code (the VAR case of `dp_value`
yields DP_VIA for a followed variable, as for `p` in the control); not confirmed by a patch.
Missing condition: a variable assigned from (a cast of, an offset of) a followed variable must itself be followed.

## Regression lock
none

## Likely fix
In the pre-pass, make `frame` true also when src1 is a VAR already in `c.vars`, and let TEMPs computed from such a
VAR (casts, ADD/SUB) carry `DP_FRAME` in `tflag`; iterate the pre-pass to a fixed point, since a copy can precede the
address in program order inside a loop.

**Fix complexity:** S
