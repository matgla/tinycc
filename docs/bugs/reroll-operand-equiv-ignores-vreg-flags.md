# ssa:reroll (`operand_equiv`) ignores `is_unsigned`, `is_lval`, and related operand flags on VREG/STACKOFF operands, collapsing signed and unsigned loads into one loop

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `tcc_ir_opt_reroll` group, `reroll.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`operand_equiv` (`source/opt/flat/loop/reroll.c:130-158`) treats `IROP_TAG_VREG` and `IROP_TAG_STACKOFF` operands as matching as soon as `btype`, `PARAM`-ness, and the vreg/rename binding agree, skipping all flag checks (`is_unsigned`, `is_lval`, `is_local`, `is_llocal`, `is_const`, `is_param`, and `u.imm32` offset for `vr >= 0`) that are only checked later at lines 161-169 for non-vreg tags. As a result, `ssa:reroll` matches a `*(signed char *)base` load (`is_unsigned == 0`) with a `*(unsigned char *)base` load (`is_unsigned == 1`) of the same `btype` (`IROP_BTYPE_INT8`) and collapses four alternating signed/unsigned operations into a loop executing only the signed load at `-O2` and `-Os`.

## Reproducer

`out/p24_reroll_out_signed_unsigned.c` (judge verdict: `hit`, `"irexec": "ssa:reroll"`):

```c
#include <stdio.h>

__attribute__((noinline))
void f(void *base, int k, int c, int *out)
{
  *out = (*out * k + *(signed char *)base) ^ c;
  *out = (*out * k + *(unsigned char *)base) ^ c;
  *out = (*out * k + *(signed char *)base) ^ c;
  *out = (*out * k + *(unsigned char *)base) ^ c;
}

int main(void)
{
  unsigned char buf[4] = {250, 250, 250, 250};
  int out = 1;
  f(buf, 3, 7, &out);
  printf("%d\n", out);
  return 0;
}
```

| compiler / level | output |
| --- | --- |
| clang -O0 (ASan+UBSan), clang -O2, gcc -O2 | `2365` |
| tcc -O0, tcc -O1 | `2365` |
| tcc -O2, tcc -Os | `-195` |
| tcc -O2, tcc -Os with `TCC_DISABLE_PASS=ssa:reroll` | `2365` |

IR of `f` before and after `ssa:reroll` at `-O2`:

```
Before ssa:reroll:
0003: T3 <-- P0 [ASSIGN]
0004: T4 <-- T3***DEREF*** [LOAD]       (btype=INT8, is_unsigned=0)
...
0011: T10 <-- P0 [ASSIGN]
0012: T11 <-- T10***DEREF*** [LOAD]     (btype=INT8, is_unsigned=1)
...
0019: T17 <-- P0 [ASSIGN]
0020: T18 <-- T17***DEREF*** [LOAD]     (btype=INT8, is_unsigned=0)
...
0027: T24 <-- P0 [ASSIGN]
0028: T25 <-- T24***DEREF*** [LOAD]     (btype=INT8, is_unsigned=1)

After ssa:reroll:
0000: V0 <-- #0 [ASSIGN]
0001: T0 <-- P3 [ASSIGN]
0002: T1 <-- P3 [ASSIGN]
0003: T2 <-- T1***DEREF*** MUL P1
0004: T3 <-- P0 [ASSIGN]
0005: T4 <-- T3***DEREF*** [LOAD]       (runs 4 times with is_unsigned=0)
0006: T5 <-- T2 ADD T4
0007: T6 <-- T5 XOR P2
0008: T0***DEREF*** <-- T6 [STORE]
0009: V0 <-- V0 ADD #1
0010: CMP V0,#4
0011: JMP to 1  if "<S"
```

## Root cause

Pass: `ssa:reroll` (`source/ir/regalloc_entry.c:2632`), calling `tcc_ir_opt_reroll` (`source/opt/flat/loop/reroll.c:527`).

In `source/opt/flat/loop/reroll.c`, `operand_equiv` (lines 138-158) enters an early `if (va_is_vlike && vb_is_vlike)` branch for `IROP_TAG_VREG` / `IROP_TAG_STACKOFF` operands and returns before reaching the flag comparisons at lines 161-169 (`is_lval`, `irop_is_llocal`, `irop_is_local`, `irop_is_const`, `is_unsigned`, `irop_is_sym`, `is_param`). It therefore treats two vreg operands as equivalent even when their signedness (`is_unsigned`) or dereference/addressing flags (`is_lval`, `is_local`, `is_llocal`) differ.

Missing condition: two `VREG`/`STACKOFF` operands may only match in `operand_equiv` when their semantic access flags (`is_unsigned`, `is_lval`, `is_local`, `is_llocal`, `is_const`, `is_param`, and `u.imm32` offset when `STACKOFF`) also agree.

## Regression lock

none

## Likely fix

In `operand_equiv` (`source/opt/flat/loop/reroll.c:141-158`), require `a.is_unsigned == b.is_unsigned`, `a.is_lval == b.is_lval`, `irop_is_local(a) == irop_is_local(b)`, `irop_is_llocal(a) == irop_is_llocal(b)`, `irop_is_const(a) == irop_is_const(b)`, and `a.is_param == b.is_param` (and check `a.u.imm32 == b.u.imm32` when both are `IROP_TAG_STACKOFF` with `vr >= 0`, or reject `VREG` vs `STACKOFF` unless both encode the same access form). Also consider checking `tcc_ir_access_is_volatile(ir, a) == tcc_ir_access_is_volatile(ir, b)` and `IROP_A_SLOT3` ops in `extra_operand_equiv` / `run_safe_no_external_use`.

**Fix complexity:** S
