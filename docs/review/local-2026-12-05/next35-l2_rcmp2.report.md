# Redundant compare elimination ignores barrel-shift side tables and deletes a needed CMP

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-05 (local review pipeline) · **Reported by:** qwen3.8-flash-next (report, analysis) + qwen4-35b-a3b (reproducer)

## Summary

At `-O1`, `-O2`, and `-Os`, the RA-stage redundant compare pass (`ra:redundant_cmp`, implemented in `source/opt/flat/dce/redundant_cmp.c`) changes the program’s behaviour. The provided outputs show wrong results for `f1`, `f3`, and `f5`. Disabling `ra:redundant_cmp` makes `-O1` correct.

The shown predicate `rcmp_can_drop` decides whether a second `CMP` may be deleted by comparing only the raw operand fields through `rcmp_operand_same`. It does not compare the instruction-level `barrel_shifts` side table, which is part of the effective meaning of a fused operand. The shown `barrel_shift_fusion` pass records different shift amounts in `ir->barrel_shifts[q->orig_index]` while rewriting the visible operand to the shift source. `rcmp_can_drop` can therefore treat two compares with different effective operands as identical.

The reviewer’s broader latent paths are not claimed here. The provided main program does **not** show a wrong result for the two `f2` calls in `main`; the reviewer’s additional `f2(256,4)` and `f3(1,2)` examples are not part of the supplied reproducer and are not used. The `irexec` note shows a generated-input failure for `f2` after regalloc, but the exact input is not shown.

## Reproducer

Program: `r1_1.c` (full source in `## Full program`).

Correct output, produced by host compilers with ASan/UBSan and by `tcc -O0`:

```text
2 2
1 3
2 2
3 1
2
```

Wrong output, produced by `tcc -O1`, `tcc -O2`, and `tcc -Os`:

```text
3 3
1 3
3 3
3 1
4
```

Commands:

```sh
tcc -O1 r1_1.c && ./a.out
tcc -O2 r1_1.c && ./a.out
tcc -Os r1_1.c && ./a.out
```

The wrong output is identical for `-O1`, `-O2`, and `-Os`.

### Relevant IR from the provided dumps

The exact IR immediately before `ra:redundant_cmp` is **not shown**. The closest provided dumps are the front-end IR and the post-regalloc IR blamed by `irexec`.

Front-end IR for `f1`, showing two different shifts feeding two different compares:

```text
0000: T0 <-- P1 SHR #4
0001: CMP P0,T0
0002: JMP to 5  if "=="
0003: RETURNVALUE #1
0004: JMP to 11 
0005: T1 <-- P1 SHR #8
0006: CMP P0,T1
0007: JMP to 10  if "=="
0008: RETURNVALUE #2
0009: JMP to 11 
0010: RETURNVALUE #3
```

Front-end IR for `f5`, showing three different shifts feeding three compares:

```text
0000: T0 <-- P1 SHR #4
0001: CMP P0,T0
0002: JMP to 5  if "=="
0003: RETURNVALUE #1
0004: JMP to 16 
0005: T1 <-- P1 SHR #8
0006: CMP P0,T1
0007: JMP to 10  if "=="
0008: RETURNVALUE #2
0009: JMP to 16 
0010: T2 <-- P1 SHR #12
0011: CMP P0,T2
0012: JMP to 15  if "=="
0013: RETURNVALUE #4
0014: JMP to 16 
0015: RETURNVALUE #5
```

Post-regalloc IR blamed by `irexec` for `f2`, showing the second compare absent and a `SELECT` using the first compare’s condition:

```text
0000: CMP R0(P0),R1(P1)
0001: JMP to 3  if "!="
0002: RETURNVALUE #1
0003: NOP 
0004: R0(T2) <-- #2 SELECT #3 [SELECT cond=0x94]
0005: RETURNVALUE R0(T2)
```

Post-regalloc IR blamed by `irexec` for `f3`, same collapsed shape:

```text
0000: CMP R0(P0),R1(P1)
0001: JMP to 3  if "<=S"
0002: RETURNVALUE #1
0003: NOP 
0004: R0(T2) <-- #2 SELECT #3 [SELECT cond=0x9f]
0005: RETURNVALUE R0(T2)
```

`irexec` also reports:

```text
irexec: r1_1.c:f2: after regalloc: input 180: returns 0x3, was 0x2 (at 5)
```

This supports that `f2` can be affected by the post-regalloc IR, but the exact generated input is not shown and the provided `main` calls to `f2` are not observably wrong in the supplied wrong output.

### Pass-disable evidence

```text
TCC_DISABLE_PASS=redundant_cmp -O1: still wrong: '3 3\n1 3\n3 3\n3 1\n4\n'
TCC_DISABLE_PASS=ra:redundant_cmp -O1: prints the correct output
TCC_DISABLE_PASS=ssa:redundant_cmp -O1: still wrong: '3 3\n1 3\n3 3\n3 1\n4\n'
TCC_DISABLE_PASS=flat:redundant_cmp -O1: still wrong: '3 3\n1 3\n3 3\n3 1\n4\n'
TCC_DISABLE_PASS=<every gated pass> -O1: prints the correct output
```

The only listed single pass whose disabling makes `-O1` correct is `ra:redundant_cmp`.

## Root cause

`source/opt/flat/dce/redundant_cmp.c`, function `rcmp_can_drop`, lines 81–82, using `rcmp_operand_same`, lines 50–55.

Missing condition: `rcmp_can_drop` must reject a candidate pair when the two `CMP`s have different effective operand meanings recorded in the instruction-level `barrel_shifts` side table, i.e. when `ir->barrel_shifts[qk->orig_index]` differs from `ir->barrel_shifts[qd->orig_index]`.

The shown `rcmp_operand_same` compares only raw operand fields:

```c
return a.vr == b.vr && a.u.imm32 == b.u.imm32 && a.is_unsigned == b.is_unsigned &&
       irop_is_sym(a) == irop_is_sym(b) && a.is_param == b.is_param &&
       a.aux == b.aux;
```

It does not consult `ir->barrel_shifts`. The shown `barrel_shift_fusion` pass records the effective shift in:

```c
ir->barrel_shifts[q->orig_index] = (uint8_t)((stype << 5) | (int)amount);
```

and the backend/function code states that these side tables are part of what the final IR means.

The decisive fact that the two `CMP`s seen by `ra:redundant_cmp` have different `barrel_shifts` annotations is **not shown** in the provided dumps. To confirm the exact annotated pair, dump the IR immediately before `ra:redundant_cmp` and inspect `barrel_shifts[orig_index]` for the two `CMP` instructions. The provided front-end IR shows separate shifts, and the provided post-regalloc IR already shows the collapsed shape.

## Regression lock

None.

## Likely fix

Option 1: add a side-table equality guard in `rcmp_can_drop` before calling `rcmp_operand_same`.

Conceptual change:

```c
if (ir->barrel_shifts &&
    qk->orig_index >= 0 && qk->orig_index < ir->barrel_shifts_len &&
    qd->orig_index >= 0 && qd->orig_index < ir->barrel_shifts_len &&
    ir->barrel_shifts[qk->orig_index] != ir->barrel_shifts[qd->orig_index])
  return 0;
```

Cost: small, local to `rcmp_can_drop`; preserves the optimization only for compares whose raw operands and side-table meanings are actually identical.

Option 2: make `barrel_shift_fusion` avoid creating raw-identical `CMP` operands whose side-table meanings differ, or mark fused `CMP`s so `rcmp_operand_same` cannot match them unless the side-table annotations match.

Cost: broader; touches fusion and may lose more optimizations.

Not verified (no compiler change made).

**Fix complexity:** S

## Full program

```c
// target: rcmp_can_drop - condition 4 (operand identity ignores barrel_shifts) - two 32-bit CMPs on the same vreg with different fused shift amounts are not the same comparison
#include <stdio.h>

__attribute__((noinline)) int f1(unsigned a, unsigned n)
{
    if (a != (n >> 4)) return 1;
    if (a != (n >> 8)) return 2;
    return 3;
}

__attribute__((noinline)) int f2(unsigned a, unsigned n)
{
    if (a == (n >> 4)) return 1;
    if (a == (n >> 8)) return 2;
    return 3;
}

__attribute__((noinline)) int f3(int a, int n)
{
    if (a > (n >> 4)) return 1;
    if (a > (n >> 8)) return 2;
    return 3;
}

__attribute__((noinline)) int f4(unsigned a, unsigned n)
{
    if (a <= (n >> 4)) return 1;
    if (a <= (n >> 8)) return 2;
    return 3;
}

__attribute__((noinline)) int f5(unsigned a, unsigned n)
{
    if (a != (n >> 4)) return 1;
    if (a != (n >> 8)) return 2;
    if (a != (n >> 12)) return 4;
    return 5;
}

int main(void)
{
    /* f1(4,64): 64>>4==4 so first false, 64>>8==0 so second true -> 2 */
    printf("%d %d\n", f1(4u, 64u), f1(1u, 16u));      /* want 2 2 */
    printf("%d %d\n", f2(4u, 64u), f2(0u, 256u));    /* want 2 2 */
    printf("%d %d\n", f3(3, 64), f3(1, 16));         /* want 2 2 */
    printf("%d %d\n", f4(5u, 64u), f4(1u, 16u));     /* want 2 2 */
    printf("%d\n", f5(4u, 64u));                     /* want 2 */
    return 0;
}
```
