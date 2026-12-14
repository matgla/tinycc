# ssa:vrp: `(x & 0x80000000u) == 0` on a 64-bit x, narrowed to a 32-bit AND by and64_narrow, pins the whole 64-bit x to [0, 0x7fffffff]

**Status:** open · **Severity:** correctness (miscompile, -O1/-O2/-Os) · **Found:** 2026-12-11 (Sonnet review of `sv_enter_and_test`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`and64_narrow` rewrites `T0(i64) = P0 AND #0x80000000` whose result is only read as 32 bits into a 32-bit AND whose
src1 is a 32-bit view (low word) of the 64-bit PARAM `P0`. `sv_enter_and_test` then takes its 32-bit path (t, x and
dest are all `IROP_BTYPE_INT32`) and, on the `== 0` edge, intersects the range of `P0`'s slot with [0, 0x7fffffff].
That range describes only the low word, but the slot is the whole 64-bit value: the later 64-bit compare
`x >= 0x80000000ull` is folded to false, although x = 0x100000000 has a zero low word bit 31 and is above the bound.

## Reproducer

`out/and64_imm32_signext.c`, reduced:
```c
#include <stdio.h>
__attribute__((noinline)) int g1(unsigned long long x)
{ if ((x & 0x80000000u) == 0) return x >= 0x80000000ull ? 1 : 0; return 2; }
int main(void) { printf("%d\n", g1(0x100000000ull)); return 0; }
```

| | g1(0x100000000) |
|---|---|
| gcc / clang (-m32) | 1 |
| tcc -O0 | 1 |
| tcc -O1 / -O2 / -Os | 0 |
| tcc -O1 / -O2 with `-fno-vrp` | 1 |
| tcc -O1 / -O2 with `TCC_DISABLE_PASS=and64_narrow` | 1 |

(Full program: 12 lines, only the first differs; judge `hit` on O1, O2, Os; out/b2.c g1 is the same function.)

IR (`-O1 -dump-ir-passes=all`): before `ZZ2_a64n` the op is `T0 <-- P0 AND #2147483648`, after it
`T0 <-- P0 AND #-2147483648` (32-bit). After the first `ssa:vrp`: `T1 <-- #0 [ASSIGN]` (the compare is gone).

## Root cause

Pass: ssa:vrp (with the input shaped by and64_narrow, `source/opt/flat/fusion/and64_narrow.c:124-134`, which narrows
dest and src1 to `IROP_BTYPE_INT32` but keeps src1's 64-bit vreg). `source/opt/ssa/cfg/vrp.c:2900-2961`
(`sv_enter_and_test`): the btype tests at 2917 and 2927 see INT32 for t, x and dest; `sv_operand_slot` (line 2929,
defined at vrp.c:226) maps the narrowed operand to the slot of the 64-bit `P0` without looking at the vreg's width;
line 2959 then calls `sv_set_intersect(s, xslot, 0, 0x7fffffff)`. Line coverage of the reduced program (instrumented
compiler) confirms the 32-bit path ran (2943, 2951-2959) and the 64-bit branch 2934-2940 did not.

Missing condition: in the 32-bit path x's vreg must hold a 32-bit value; an INT32 operand that reads the low word of a
64-bit vreg says nothing about that vreg's range.

(The Sonnet draft blamed the sign extension of a 32-bit-typed immediate at vrp.c:2934; that branch does not run for
this program. The same `irop_get_imm64_ex` read of a possibly 32-bit `kop` at 2934, and at 2224, was not shown to
misbehave.)

## Regression lock

none.

## Likely fix

In `sv_enter_and_test` (and wherever a 32-bit fact is written through `sv_operand_slot`), return when x's vreg is a
64-bit value (e.g. compare the operand's btype with the vreg's own width / the SSA vinfo, or refuse operands that
and64_narrow narrowed); alternatively record the fact only in a low-word range that the 64-bit compare folds never read.

**Fix complexity:** S
