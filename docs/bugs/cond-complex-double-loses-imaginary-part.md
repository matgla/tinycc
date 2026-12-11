# `c ? z : w` on `_Complex double` gives an imaginary part of 0

**Status:** open · **Severity:** correctness (wrong value, -O0 included) · **Found:** 2026-12-07 (review of combine_types; NOT that function) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A run-time conditional whose result type is `_Complex double` keeps only the real part of the selected arm.

## Reproducer
Program: out/l_cplxd.c (judge: o0); out/k_cplx.c also shows `float _Complex` / `double` arms widened to `double _Complex`.
```c
#include <stdio.h>
#include <complex.h>
__attribute__((noinline)) static void sel(int c, double _Complex z, double _Complex w)
{ double _Complex g = c ? z : w; printf("%.1f %.1f\n", creal(g), cimag(g)); }
int main(void) { sel(1, 1.0 + 2.0 * I, 7.0 + 8.0 * I); sel(0, 1.0 + 2.0 * I, 7.0 + 8.0 * I); return 0; }
```
hosts: `1.0 2.0` / `7.0 8.0`; tcc -O0 and -O1: `1.0 0.0` / `7.0 0.0`. `out/j_float.c` line 3 (`cimag(c ? z : l)`) is the same bug.

## Root cause
Pass: none (front end). `source/frontend/gen/expr/cond.c`, the conditional-expression code after `combine_types` (line 248): line 274 sets `islv` (select the addresses) only for `VT_STRUCT`; a complex type keeps its element btype, so both arms go through `gv(RC_TYPE(type.t))` as one double and one vreg is merged (by reading; the sibling report complex-ternary-treated-as-element-scalar.md shows the IR `T0 <-- P4 [LOAD]` / `StackLoc[-40] <-- T0` for the same shape). `combine_types` returns the right type.
Missing condition: a result wider than a register pair (a 16-byte complex) must be copied as a whole object, as structs are.
Not `complex-select-stores-dropped.md` (that is `_Complex float` at -O1 and up).

## Likely fix
Handle a 16-byte complex result like the struct case (select the address, copy to a temporary).

**Fix complexity:** S

## Second way


**Status:** open · **Severity:** correctness (miscompile, fault) · **Found:** 2026-12-07 (review of gen_complex_int_arith) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A run-time conditional between two `_Complex int` lvalues yields garbage or crashes, alone or as an arithmetic operand.

## Reproducer
```c
#include <stdio.h>
int gz_r = 20, gz_i = 8;
__attribute__((noinline)) void f(int c)
{
  int _Complex z = 0, w = 0;
  __real__ z = gz_r; __imag__ z = gz_i; __real__ w = 7; __imag__ w = -3;
  int _Complex r = c ? w : z;
  printf("%d\n", __real__ r); printf("%d\n", __imag__ r);
}
int main(void) { f(1); f(0); return 0; }
```
Hosts: `7 -3 20 8`. tcc -O0: exit 1, no output (judge "o0"). Program: `out/i2.c`.
`(c ? w : z) + z` prints `27 164120 40 268436387` for hosts' `27 5 40 16` (`out/e.c`). At -O1 i2.c faults too (unaligned access, CFSR=0x01000000). Also out/d.c lines 5, 6, 8 (`(c ? z : w) * g(5, 6)`, `(x = w) + (c ? w : z)`).

## Root cause
Pass: none (front end). IR of `out/i.c` before optimizations: each arm is `T0 <-- StackLoc[..] [LOAD]` (one word), then
`memmove(&r, T0, 8)`. source/frontend/gen/expr/cond.c:274 and :302/:360 keep the address (`gaddrof`) only for
`VT_STRUCT`; `_Complex int` has btype VT_INT, so it goes the scalar `gv` path. Same cause as the `_Complex double` / `short` reports of other packs: line 274 sets `islv` only for `VT_STRUCT`.
Missing condition: a complex value wider than a register must be carried through `?:` as an object, not as one scalar.

## Regression lock
none

## Likely fix
Treat `VT_COMPLEX` types that do not fit the register class like structs in expr_cond (both arms by address, or copy
each arm into one temporary).

**Fix complexity:** M

## Second way


**Status:** open · **Severity:** correctness (miscompile, run-time crash) · **Found:** 2026-12-07 (review of `gen_complex_negate_parts`; NOT that function) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A conditional whose arms are complex lvalues is handled as a scalar of the element type. `_Complex double` loses the
imaginary part, `_Complex short` returns the real part twice, `_Complex int` crashes. No negation is needed.
`complex-select-stores-dropped.md` is about `_Complex float` at -O1 and above; this is wrong at -O0.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void u(_Complex double p, _Complex double r, int k)
{
  _Complex double a = (k ? p : r);
  printf("%g ", __real__ a);
  printf("%g\n", __imag__ a);
}
int main(void) { u(5 + 6i, 1 + 2i, 1); u(5 + 6i, 1 + 2i, 0); return 0; }
```
Programs in out/: t.c (double), v.c (int), w.c (short, `%d`).

| | double | int | short |
|---|---|---|---|
| gcc, clang | `5 6` / `1 2` | `5 6` / `1 2` | `5 6` / `1 2` |
| tcc -O0 | `5 2.47033e-323` / `1 2.47033e-323` | exit 1, no output | `5 5` / `5 5` |
| tcc -O1 | `5 1.91405e+11` / `1 1.91405e+11` | exit 1, no output | `5 5` / `5 5` |

The judge reports "o0" for all three; -O1 run on QEMU through `tcc_run` (claude-opus-5-5). The same arms with `-`/`~`
around the conditional (out/p.c, q.c, r.c, s.c) and `__imag__` of a `_Complex double`/`int` conditional (out/n.c)
fail the same way. `_Complex float` (8 bytes, one register pair) is right at -O0 when assigned
(`_Complex float a = k ? p : r;`).

## Root cause
Pass: none (front end, every level).
source/frontend/gen/expr/cond.c:274: `islv` (select the addresses, then dereference) is set only when
`VT_STRUCT == (type.t & VT_BTYPE)`. A complex type has its element's btype, so the arms are moved as one scalar.
(Line 274 read and confirmed; the following IR was not re-dumped by the verifier.) The IR of t.c shows `T0 <-- P4 [LOAD]` / `StackLoc[-40] <-- T0`. With `~` around an int conditional the value T0 is
then passed to the 8-byte copy as its source address.

Missing condition: a `_Complex` conditional must be selected as a whole object, like a struct.

## Regression lock
none

## Likely fix
Include `type.t & VT_COMPLEX` in the `islv` test, and give arms that are not lvalues (constants, arithmetic results) a
temporary. Check the `move_reg` / `indir` paths at cond.c:297-410.

**Fix complexity:** M
