# `a++` on a floating `_Complex` uses the value as an address

**Status:** open · **Severity:** correctness (miscompile; crash at run time for `_Complex float`) · **Found:** 2026-12-07 (review of tcc_gen_machine_fp_mop) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

Post-increment of a `_Complex float` faults; of a `_Complex double` it gives a garbage imaginary part. Wrong at every level.

## Reproducer

```c
#include <stdio.h>
typedef __complex__ float cf;
__attribute__((noinline)) cf inc(cf a){a++; return a;}
int main(void){cf r=inc(1+2i); printf("%g ", __real__ r); printf("%g\n", __imag__ r); return 0;}
```

| | `out/inc.c` (above) | same with `_Complex double` |
|---|---|---|
| gcc, clang (ASan, UBSan) | `2 2` | `2 2` |
| tcc -O0, -O1, -O2, -Os | HardFault (BFAR 0x3F800004), exit 1 | `2 1.28906e-231` (-O0), `2 1.28904e-231` (-O1) |

The judge's verdict is `o0` (`out/inc.c`, `out/inc_np.c`, and `out/unary.c`, which stops at its `inc`); the other levels
were run on QEMU with `tcc_run`. Pre-increment is right (`++a`: `out/incd.c` double, and a float copy).

## Root cause

Pass: none (front end). `source/frontend/gen/decl/attribute.c:inc` (line 27): for `post` it calls `gv_dup()` (line 32), so the
operand of `+` is a value; `gen_complex_float_arith` (`frontend/gen/op/complex.c:982`) reads the imaginary half as memory at
operand+4. -dump-ir of `out/inc.c` at -O0 (soft float):

```
0003: T0 <-- StackLoc[-12] [ASSIGN]          real part loaded as a value
0004: PARAM0[call_0] T0
0005: PARAM1[call_0] #1065353216
0006: CALL GlobalSym(1592) --> ?131070       __aeabi_fadd(real, 1.0f)
0007: T2 <-- T0 ADD #4                       the value 1.0f used as an address
0008: PARAM0[call_1] T2***DEREF***
```
That `gv_dup` is the line to change is read from the code, not confirmed with a changed compiler.

Related: complex-div-result-used-as-address.md (the same consumer, `gen_complex_float_arith`, given a division result that is
a value); the producer here is `inc`, so a fix of that report does not cover this one.

Missing condition: **the operand of complex `+` is an lvalue (memory), not a register value**.

## Regression lock

None.

## Likely fix

In `inc`, for a complex type copy the old value to a temporary frame slot instead of `gv_dup`.

**Fix complexity:** S

## Second way

(To be appended to `docs/bugs/complex-float-postincrement-value-as-address.md`: the same producer, `inc` -> `gv_dup`,
reached with an integer `_Complex`; the consumer is the complex integer `+`, not `gen_complex_float_arith`.)

Found 2026-12-08 (Sonnet review of `gv_dup`) · Reported by: Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification).

`a++` / `a--` on `_Complex int`, `_Complex short` and `_Complex char` (GNU extensions) also goes wrong, at every level:
the imaginary half is read through the real half's value used as an address.

```c
#include <stdio.h>
__attribute__((noinline)) int f(_Complex int a){ a++; return __real__ a * 100 + __imag__ a; }
int main(void){ printf("%d\n", f(3+4i)); return 0; }
```

| program | gcc, clang (ASan, UBSan) | tcc -O0 | tcc -O1, -O2, -Os |
|---|---|---|---|
| `out/cxi.c` (above) | `404` | `210592` | `206496` |
| `out/cxs.c` (`_Complex short`, `b = a--`) | `2434` | `2000` | `2000` |
| `out/cx.c` (int, short, char post-inc/dec through pointers) | `3 4 4` / `5 6 6` / `7 8 6` | exit 1, no output | HardFault (CFSR 0x01000000), no output |

Judge verdict `o0` for all three; -O1, -O2, -Os run on QEMU with `tcc_run`. Pre-increment does not go through
`gv_dup` (`out/cxpre.c`: the function did not run).

`source/frontend/gen/decl/attribute.c:inc` line 33 calls `gv_dup()` for `post`; `source/frontend/gen/value/load.c:gv_dup`
(lines 787-795) copies the operand with one `ASSIGN` into a single `VT_INT` temp and makes vtop that value (`r = 0`).
First IR dump of `f` (cxi.c):

```
0002: T0 <-- StackLoc[-8] [ASSIGN]      real half only
0003: ?131070 <-- T0 ADD #1
0004: T2 <-- T0 ADD #4                  the value 3 used as an address
0005: ?131070 <-- T2***DEREF*** [LOAD]
```

A fix of the main report that tests for a floating complex type only would leave this case: the copy in `inc` (or
`gv_dup`) has to keep every `VT_COMPLEX` operand in a temporary frame slot, as an lvalue.
