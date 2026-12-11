# Redundant compare elimination treats different barrel-shifted compares as identical

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-06 (local review pipeline) · **Reported by:** qwen3.8-flash-next (report, analysis) + qwen4-35b-a3b (reproducer)

## Summary

The reproducer contains three functions that compare the same left operand against two different shifts of `n`. For the selected inputs, the first comparison is false and the second comparison is true. At `-O1`, `-O2`, and `-Os`, the program returns the third return value instead of the second. That is the observable signature of deleting the second `CMP` and letting its branch read flags produced by the first `CMP`.

The supplied target names `rcmp_can_drop` and says: “different fused operand shifts become identical src1/src2 after barrel_shift_fusion”. The shown pass code supports that failure mode. `barrel_shift_fusion` can rewrite two different shifted comparisons so that their visible `src1`/`src2` operands become identical, while the real shift type/amount is stored outside the operands in `ir->barrel_shifts[q->orig_index]`. `rcmp_can_drop` decides whether a compare may be dropped only by comparing visible operand fields through `rcmp_operand_same`; it never inspects the `orig_index` side tables that define the actual operand semantics.

Reviewer analysis checked against the evidence:

- The reviewer’s Path 1, branch-target `NOP` before `L` on the taken edge, is not supported by this reproducer. The wrong outputs are produced when the second comparison’s result is used, not when a branch can fall through into a label carrying unrelated flags.
- Path 2, 64-bit `del` paired with 32-bit `keep`, is not supported: the program uses `unsigned int`, not 64-bit operands.
- Path 3, `rcmp_operand_same` being incomplete, is directionally close but misses the decisive missing identity field: the per-instruction `orig_index` side tables introduced by `barrel_shift_fusion`.
- Path 4, kept compare lowered flaglessly as `CBZ`/`CBNZ`, is not supported by the shown inputs or code; the kept comparisons are not known to be `CMP reg, #0` with `EQ/NE` readers.
- Path 5, switch-table or computed-jump targets, is not supported: the reproducer has no `switch`, computed goto, or `IJUMP`.
- Paths 6 and 7, volatile or non-volatile memory reads, are not supported: the comparisons use ordinary function parameters, not volatile or memory lvalues.
- `irexec` names `regalloc` as the first IR-exec divergence. The provided evidence does not include IR after `regalloc` or after `redundant_cmp`, so that blame cannot be confirmed or refuted from the dumps. It is not used as the root cause. The code pack, target hint, and output pattern point to `rcmp_can_drop`’s operand-identity check.

Pass-disabling evidence:

- `TCC_DISABLE_PASS=redundant_cmp -O1`: still wrong, recorded as `compile error`.
- `TCC_DISABLE_PASS=ra:redundant_cmp -O1`: still wrong, recorded as `compile error`.
- `TCC_DISABLE_PASS=ssa:redundant_cmp -O1`: still wrong, recorded as `compile error`.
- `TCC_DISABLE_PASS=flat:redundant_cmp -O1`: still wrong, recorded as `compile error`.
- `TCC_DISABLE_PASS=<every gated pass> -O1`: still wrong, recorded as `compile error`.

No provided `TCC_DISABLE_PASS` run makes `-O1` correct. Therefore no pass name is shown that cleanly fixes the miscompile by disabling it.

## Reproducer

```c
// target: rcmp_can_drop - operand identity #5 - taken edge: different fused operand shifts become identical src1/src2 after barrel_shift_fusion
#include <stdio.h>

__attribute__((noinline)) int f1(unsigned a, unsigned n)
{
    if (a != (n >> 4)) goto L;
    if (a != (n >> 8)) return 2;
    return 3;
  L:
    return 1;
}

__attribute__((noinline)) int f2(unsigned a, unsigned n)
{
    if (a == (n << 3)) goto L;
    if (a == (n << 6)) return 2;
    return 3;
  L:
    return 1;
}

__attribute__((noinline)) int f3(unsigned a, unsigned n)
{
    if (a != (n >> 1)) goto L;
    if (a != (n >> 9)) return 2;
    return 3;
  L:
    return 1;
}

int main(void)
{
    printf("%d %d %d\n", f1(4, 64), f1(4, 256), f1(1, 16));
    printf("%d %d %d\n", f2(256, 4), f2(32, 4), f2(3, 4));
    printf("%d %d %d\n", f3(2, 2), f3(2, 512), f3(1, 2));
    return 0;
}
```

Correct output, from the provided host/gcc/clang/ASan/UBSan and `tcc -O0` reference:

```text
2 1 2
2 1 3
1 1 2
```

Wrong output from the target compiler at `-O1`, `-O2`, and `-Os`:

```text
3 1 3
3 1 3
1 1 3
```

Observed pattern:

- `f1(4, 64)`: `4 == 64 >> 4`, so the first branch is not taken; `4 != 64 >> 8` is true, so the correct result is `2`. The wrong result `3` is what is observed if the second comparison is removed and its branch reuses flags from the first comparison.
- `f1(4, 256)`: the first branch is taken, so the result remains correct.
- `f1(1, 16)`: same pattern as `f1(4, 64)`.
- `f2(256, 4)`: `256 == 4 << 3` is false; `256 == 4 << 6` is true, so the correct result is `2`. The wrong result `3` matches reuse of the first comparison’s flags.
- `f2(32, 4)`: first branch is taken, result remains correct.
- `f3(2, 512)` and `f3(1, 2)`: same flag-reuse pattern as `f1`.

### IR lines from the supplied dumps

No IR lines are available from the supplied material. The provided sections are empty:

```text
IR the front end wrote:
(none)

IR after the pass irexec blames:
(none)

IR right before and after the suspect pass:
(the suspect pass changed nothing visible, or it has no dump)
```

Therefore no exact IR lines that `redundant_cmp` sees or leaves can be quoted from the dumps.

## Root cause

`source/opt/flat/dce/redundant_cmp.c:rcmp_can_drop`, lines 81–82, through `rcmp_operand_same`, lines 50–55.

`rcmp_can_drop` returns true after checking only:

```c
return rcmp_operand_same(tcc_ir_op_get_src1(ir, qk), tcc_ir_op_get_src1(ir, qd)) &&
       rcmp_operand_same(tcc_ir_op_get_src2(ir, qk), tcc_ir_op_get_src2(ir, qd));
```

It does not inspect `qk->orig_index`, `qd->orig_index`, or the side tables keyed by them. `barrel_shift_fusion` stores the real shift semantics outside the operands:

```c
ir->barrel_shifts[q->orig_index] = (uint8_t)((stype << 5) | (int)amount);
```

Thus two compares can have identical visible `src1`/`src2` fields but different real operand values because their `orig_index` side-table entries encode different shifts.

Missing condition: rcmp_can_drop must reject a candidate pair whenever the `keep` and `del` instructions have different `orig_index` side-table encodings, including `barrel_shifts` and the related side tables `zero_half64`, `shift64_dead_half`, and `bfi_params`, because those encodings are part of the compare’s operand semantics even when the visible operand fields are identical.

## Regression lock

None.

## Likely fix

Option 1: Add an `orig_index` side-table equality check in `rcmp_can_drop` before accepting the pair.

Conceptually:

```c
if (side_table_entry(ir, qk) != side_table_entry(ir, qd))
    return 0;
```

where `side_table_entry` checks the relevant per-`orig_index` tables, at minimum `ir->barrel_shifts`, and preferably all known tables that affect operand meaning: `barrel_shifts`, `zero_half64`, `shift64_dead_half`, and `bfi_params`.

Cost: small, local to `rcmp_can_drop`; conservative. It may reject some safe optimizations where two different side-table encodings happen to produce equivalent flags, but it prevents the observed class of miscompiles.

Option 2: Prevent `barrel_shift_fusion` from producing `CMP` instructions that `redundant_cmp` can treat as identical, for example by not fusing shifts into `CMP`s whose flags are read by a following `JUMPIF`, or by marking fused compares ineligible for redundant compare elimination.

Cost: medium. This touches pass interaction and may reduce fusion opportunities or require additional eligibility metadata.

Not verified (no compiler change made).

**Fix complexity:** M

## Missing evidence

- The frontend IR for `f1`, `f2`, and `f3`. Needed to confirm the initial compare shapes. Tool: `-dump-ir`. The provided frontend IR section was empty.
- IR after `barrel_shift_fusion` and before/after `redundant_cmp` for the same functions. Needed to show that the two compares have identical visible `src1`/`src2` operands and that `redundant_cmp` deletes the second compare. Tool: `-dump-ir-passes=barrel_shift_fusion,redundant_cmp`; or `TCC_IR_EXEC_DUMP=1` if the failing pass is named. The provided dump sections were empty.
- The values of `ir->barrel_shifts[qk->orig_index]` and `ir->barrel_shifts[qd->orig_index]`, plus any other `orig_index` side tables. Needed to prove that different fused shifts were present. No listed dump prints these side tables; an instrumented debug dump of `orig_index` side tables would be required.
- A clean `TCC_DISABLE_PASS` run that makes `-O1` correct, such as disabling `redundant_cmp` without producing a compile error, or disabling `barrel_shift_fusion`. Tool: `TCC_DISABLE_PASS`. The provided runs did not produce the correct output.
- Why `irexec` blames `regalloc`. Needed to reconcile the `irexec` attribution with the target hint and the `rcmp_can_drop` code. Tool: `-dump-ir-passes=regalloc` plus the register-allocation source; neither IR nor RA source was provided.
- The definition of `IROperand.aux` and whether it encodes fused-shift state. Needed to determine whether `rcmp_operand_same` already has partial side-table information. Source not shown; no listed tool provides it.

## Full program

```c
// target: rcmp_can_drop - operand identity #5 - taken edge: different fused operand shifts become identical src1/src2 after barrel_shift_fusion
#include <stdio.h>

__attribute__((noinline)) int f1(unsigned a, unsigned n)
{
    if (a != (n >> 4)) goto L;
    if (a != (n >> 8)) return 2;
    return 3;
  L:
    return 1;
}

__attribute__((noinline)) int f2(unsigned a, unsigned n)
{
    if (a == (n << 3)) goto L;
    if (a == (n << 6)) return 2;
    return 3;
  L:
    return 1;
}

__attribute__((noinline)) int f3(unsigned a, unsigned n)
{
    if (a != (n >> 1)) goto L;
    if (a != (n >> 9)) return 2;
    return 3;
  L:
    return 1;
}

int main(void)
{
    printf("%d %d %d\n", f1(4, 64), f1(4, 256), f1(1, 16));
    printf("%d %d %d\n", f2(256, 4), f2(32, 4), f2(3, 4));
    printf("%d %d %d\n", f3(2, 2), f3(2, 512), f3(1, 2));
    return 0;
}
```
