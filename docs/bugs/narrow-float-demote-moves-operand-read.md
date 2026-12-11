# narrow_float_demote moves the read of the converted operand to the math call, after it changed

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `narrow_float_demote` with generated programs; judge verdict `hit`) · **Reported by:** MiniMax-M4

## Summary

`narrow_float_demote` rewrites `__aeabi_f2d(x) -> floor -> __aeabi_d2f` into `floorf(x)`. It
takes the operand `orig` that the `__aeabi_f2d` call's parameter read and writes it into the math
call's parameter, then NOPs the `__aeabi_f2d` call. Nothing checks that `orig` still holds the same
value at the math call: a parameter that is assigned again, an address-taken parameter written through
its address, a global that is stored, or a call that writes it between the two parameters all make the
float call see the new value. Every level from -O1 up prints the wrong result; -O0 is right.

## Reproducer

`out/p2_param_redef.c`:

```c
// condition: the operand the f2d read (a parameter) is redefined between the f2d and the math call
#include <stdio.h>
#include <math.h>
__attribute__((noinline)) float f(float x, int c) {
  double d = (double)x;
  if (c) x = 2.5f;
  return (float)floor(d);
}
int main(void) {
  printf("%.3f\n", (double)f(1.5f, 0));
  printf("%.3f\n", (double)f(1.5f, 1));
  return 0;
}
```

| build | output |
|---|---|
| clang -O0 -fsanitize=undefined,address | `1.000\n1.000\n` |
| clang -O2 | `1.000\n1.000\n` |
| gcc -O2 | `1.000\n1.000\n` |
| armv8m-tcc -O0 | `1.000\n1.000\n` |
| armv8m-tcc -O1 | `1.000\n2.000\n` |
| armv8m-tcc -O2 | `1.000\n2.000\n` |
| armv8m-tcc -Os | `1.000\n2.000\n` |

Judge verdict `hit`; the IR interpreter names the pass `ssa:narrow`. The IR of `f` before the pass:

```
0000: PARAM0[call_0] P0          <- __aeabi_f2d reads the parameter
0001: CALL GlobalSym(1693) --> T2
0002: TEST_ZERO P1
0003: JMP to 5  if "=="
0004: P0 <-- #1075838976 [STORE] <- x = 2.5f
0005: PARAM0[call_1] T2          <- floor reads the converted value
0006: CALL GlobalSym(1631) --> T0
```

and after it:

```
0000: NOP
0001: NOP
0004: P0 <-- #1075838976 [STORE]
0005: PARAM0[call_1] P0          <- floorf now reads the parameter after the store
0006: CALL GlobalSym(1655) --> T1
```

The same defect with other writers of `orig` (all judged `hit`, all -O1/-O2/-Os): `out/p4_global_store.c`
(a global stored between), `out/p5_addrtaken_param.c` (an address-taken parameter written through its
address), `out/p8_loop_read.c` (the f2d outside the loop, the math call inside it: 3.000 becomes 9.000),
`out/p13_call_writes.c` (a call writes the global), `out/p16_two_calls.c` (two demotions in one function).

## Root cause

`source/opt/ssa/scalar/narrow.c`, `narrow_float_demote`, line 660 (the soft-float case 1):

```c
tcc_ir_set_src1(ir, func_param_idx, orig);
```

**Missing condition:** the operand `orig` that the widening conversion read must still hold that value
where the math call's parameter is evaluated.

`narrow_f2d_def` (line 384) proves only that the *result* of the conversion is a single-def,
single-use TEMP; it says nothing about the operand the conversion read, which may be a PARAM or VAR
vreg with a second definition, an address-taken vreg, or an lvalue naming a global. The hard-float
twins of the same write are at lines 604 and 634 and have the same defect. The soft-float case 2
(lines 673-684) swaps the callees instead and keeps the read where it was; it is not affected
(`out/p3_case2_control.c` is `same`).

## Regression lock

none

## Likely fix

Move the read only when it cannot change: `orig` must be an immediate, or a TEMP vreg with one
definition, no phi, and no address taken. Otherwise skip the rewrite (case 2's callee swap, which does
not move the read, may still apply). For example, before line 660 (and 604, 634):

```c
if (orig.tag == IROP_TAG_VREG) {
  int32_t ov = irop_get_vreg(orig);
  IRSSAVregInfo *ovi = ssa_opt_vinfo(ctx, ov);
  if (!ovi || ovi->def_count != 1 || ovi->def_phi_block >= 0 || tcc_ir_vreg_flag_addrtaken_get(ir, ov))
    continue;
} else if (!irop_is_immediate(orig) || orig.is_lval) {
  continue;
}
```

**Fix complexity:** S
