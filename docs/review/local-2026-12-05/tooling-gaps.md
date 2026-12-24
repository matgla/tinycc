## Gap analysis

The two reports hit three tool gaps. They are ordered by how much they block finding a root cause.

1. **gdcse report: no function-named frontend IR for a function containing unsupported `IJUMP`.**  
   At the `IR evidence` and `Root cause` sections, the report needed the actual frontend IR for `f`, specifically the lowering of:

   ```c
   void *targets[2] = { &&first, &&skip };
   goto *targets[1];
   ```

   It needed to know whether the target index `targets[1]` was preserved, whether the landing instruction was marked as a jump target / CFG entry, and whether any later pass could therefore assume `first` dominates `skip`. That decides whether the defect is in computed-goto lowering, in CFG representation, or in a later optimizer. Without that IR, the report cannot name a root cause.

   The tools do not provide it:

   - `irexec` cannot run the function: it printed `unsupported: instruction IJUMP`.
   - The judge’s `--ir-dump` fallback for functions `irexec` cannot run uses the `-dump-ir` “BEFORE OPTIMIZATIONS” section, but the tool facts state that those sections have **no function name**.
   - `-dump-ir` itself prints three unnamed sections.

   Smallest tool change: make `-dump-ir` name each function and make `scripts/review_pipeline.py eval --ir-dump` emit that named frontend IR for functions `irexec` cannot run. Then the report would have shown the actual computed-goto IR and could either name the lowering/CFG defect or rule out the guessed `gdcse_apply` path.

2. **rcmp2 report: no IR snapshot immediately before the named optimizer pass.**  
   At the `Relevant IR` and `Root cause` sections, the report needed the IR immediately before `ra:redundant_cmp`, not the frontend IR and not the post-regalloc IR. It needed to see the exact pair of `CMP` instructions that `ra:redundant_cmp` considered equivalent. That proves the pass actually saw the bad pair.

   The tools do not provide it:

   - `-dump-ir` only prints fixed points: “BEFORE OPTIMIZATIONS”, “AFTER LOOP ROTATION”, “AFTER OPTIMIZATIONS”.
   - `TCC_IR_EXEC_DUMP=1` prints “the frontend's IR and the IR that failed”, i.e. the IR after the failing pass, not before it.
   - `TCC_DISABLE_PASS` can disable `ra:redundant_cmp`, but it does not dump that pass’s input IR.

   Smallest tool change: add a pass-boundary dump, e.g. `TCC_IR_EXEC_DUMP_BEFORE=ra:redundant_cmp` or `--dump-ir-before-pass=ra:redundant_cmp`. Then the report could show the exact candidate `CMP` pair and prove that `ra:redundant_cmp` saw it.

3. **rcmp2 report: no side-table annotations in IR dumps.**  
   At the `Root cause` section, the decisive fact was that the two `CMP`s had different effective operand meanings recorded in `ir->barrel_shifts[orig_index]`. The report needed the side-table values for the candidate instructions. That decides whether `rcmp_operand_same` incorrectly matched raw operands while ignoring the fused shift meaning.

   The tools do not provide it:

   - `TCC_IR_EXEC_DUMP=1` is described as printing IR “with registers when they are assigned”, not side tables.
   - `-dump-ir` prints IR instruction sections, not `barrel_shifts` or `orig_index` annotations.
   - The provided post-regalloc dumps show collapsed instructions but no side-table annotations.

   Smallest tool change: print side-table annotations, especially `barrel_shifts[orig_index]`, in pass-boundary IR dumps. Then the report could prove that the two `CMP`s were not semantically identical despite having identical raw operand fields.

## Reports

# --ir-dump cannot provide function-named frontend IR for functions containing unsupported IJUMP

**Status:** open · **Severity:** tooling (blocks bug finding) · **Priority:** top · **Found:** 2026-12-06 (stage-3 report review) · **Reported by:** qwen3.8-flash-next

## Summary

The review pipeline cannot provide usable frontend IR for a function that `irexec` cannot run because it contains `IJUMP`. For the gdcse computed-goto report, this blocked the root cause completely: the report needed the frontend IR for `f` to inspect how `goto *targets[1]` was lowered and whether the landing label was represented as a CFG entry.

The judge’s fallback path is unusable because `-dump-ir` sections do not name functions. Therefore the evidence pipeline cannot attach the “BEFORE OPTIMIZATIONS” dump to `f`.

## Reproducer

Program `r1_3.c`:

```c
// target: gdcse_apply - condition 2 - computed-goto entry reaches later use without first
#include <stdio.h>

static int g = 0x1234;

__attribute__((noinline)) int f(int x)
{
    int a = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    a = g + 1;
skip:
    int b = g & 0xff;
    return a + b;
}

int main(void)
{
    printf("%d %d\n", f(0), f(1));
    return 0;
}
```

Command:

```sh
TCC_IR_EXEC=20 scripts/review_pipeline.py eval --ir-dump r1_3.c
```

What the tool prints now:

```text
irexec: f: 0 of 20 inputs usable; unsupported: instruction IJUMP
IR the front end wrote: (irexec cannot run this function)
IR after the pass irexec blames: (none)
```

What it should print:

```text
=== frontend IR for f ===
...
... IJUMP / computed-goto lowering ...
... target selection for targets[1] ...
... jump target / CFG entry marking for skip ...
```

The exact instruction text is not required here; the required capability is a function-named frontend IR dump for `f`.

## Root cause

The tool gap is in the IR-dump path:

- `scripts/review_pipeline.py eval --ir-dump` falls back to `-dump-ir` “BEFORE OPTIMIZATIONS” for functions `irexec` cannot run.
- `-dump-ir` prints “IR BEFORE OPTIMIZATIONS”, “IR AFTER LOOP ROTATION”, and “IR AFTER OPTIMIZATIONS”, but the sections do not name the function.
- `source/ir/irexec.c` cannot run the function because it reports `unsupported: instruction IJUMP`.

The missing tool feature is a function-named frontend IR dump for functions containing unsupported instructions such as `IJUMP`.

## Regression lock

None.

## Likely fix

Option 1: add function names to `-dump-ir` sections and make `scripts/review_pipeline.py eval --ir-dump` use those named sections for functions `irexec` cannot run.

Cost: small. This is a naming/selection change in the debug dump and judge fallback.

Option 2: make `source/ir/irexec.c` emit the frontend IR for unsupported functions without executing them.

Cost: medium. This touches `irexec`’s unsupported-function handling and dump path.

Not verified.

**Fix complexity:** S

=====

# IR dumps do not show the IR immediately before a named optimizer pass

**Status:** open · **Severity:** tooling (blocks bug finding) · **Priority:** top · **Found:** 2026-12-06 (stage-3 report review) · **Reported by:** qwen3.8-flash-next

## Summary

For the rcmp2 report, the pass was identified by disabling `ra:redundant_cmp`, but the tools could not show the IR that pass saw. The report had the frontend IR and the post-regalloc IR blamed by `irexec`, but not the IR immediately before `ra:redundant_cmp`.

That missing pass-boundary IR blocks the proof. To prove the root cause, the report needed to show the exact pair of `CMP` instructions presented to `ra:redundant_cmp`.

## Reproducer

Program `r1_1.c`:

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

Command:

```sh
TCC_IR_EXEC=200 TCC_IR_EXEC_FUNC=f2 TCC_IR_EXEC_DUMP=1 scripts/review_pipeline.py eval r1_1.c
```

What the tool prints now:

```text
=== irexec: f2 as the frontend wrote it ===
0000: T0 <-- P1 SHR #4
0001: CMP P0,T0
0002: JMP to 5  if "!="
0003: RETURNVALUE #1
0004: JMP to 11 
0005: T1 <-- P1 SHR #8
0006: CMP P0,T1
0007: JMP to 10  if "!="
0008: RETURNVALUE #2
0009: JMP to 11 
0010: RETURNVALUE #3

=== irexec: f2 after regalloc ===
0000: CMP R0(P0),R1(P1)
0001: JMP to 3  if "!="
0002: RETURNVALUE #1
0003: NOP 
0004: R0(T2) <-- #2 SELECT #3 [SELECT cond=0x94]
0005: RETURNVALUE R0(T2)
```

What it should print:

```text
=== IR before ra:redundant_cmp for f2 ===
...
... two CMP instructions that ra:redundant_cmp considers equivalent ...
... raw operands identical ...
... original instruction indices preserved ...
```

The exact instruction text depends on the pass pipeline, but the required capability is a dump of the IR immediately before the named pass.

## Root cause

The tool lacks pass-boundary IR snapshots.

- `-dump-ir` only prints fixed pipeline points: “BEFORE OPTIMIZATIONS”, “AFTER LOOP ROTATION”, and “AFTER OPTIMIZATIONS”.
- `source/ir/irexec.c` / `TCC_IR_EXEC_DUMP=1` prints “the frontend's IR and the IR that failed”, not the IR before the failing pass.
- `TCC_DISABLE_PASS=ra:redundant_cmp` can identify the pass by making `-O1` correct, but it does not dump that pass’s input IR.

The missing feature is a way to dump the IR immediately before a named optimizer pass.

## Regression lock

None.

## Likely fix

Option 1: add a pass-boundary dump option, for example:

```sh
TCC_IR_EXEC_DUMP_BEFORE=ra:redundant_cmp
```

or:

```sh
--dump-ir-before-pass=ra:redundant_cmp
```

Cost: medium. It requires hooking the pass pipeline and preserving original instruction indices.

Option 2: make `TCC_IR_EXEC_DUMP=1` automatically print the IR before the first pass that `irexec` blames.

Cost: medium. This is more automatic but still requires pass-boundary instrumentation.

Not verified.

**Fix complexity:** M

=====

# IR dumps omit barrel_shifts side-table annotations needed to prove operand identity

**Status:** open · **Severity:** tooling (blocks bug finding) · **Priority:** top · **Found:** 2026-12-06 (stage-3 report review) · **Reported by:** qwen3.8-flash-next

## Summary

For the rcmp2 report, the decisive proof was that two `CMP` instructions had identical raw operand fields but different effective meanings because `barrel_shift_fusion` recorded different shift amounts in `ir->barrel_shifts[orig_index]`.

The tools could not show those side-table annotations. Without them, the report could infer the likely root cause from `rcmp_can_drop` and `rcmp_operand_same`, but it could not prove that the two candidate `CMP`s seen by `ra:redundant_cmp` were semantically different.

## Reproducer

Program `r1_1.c`:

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

Command:

```sh
TCC_IR_EXEC=200 TCC_IR_EXEC_FUNC=f2 TCC_IR_EXEC_DUMP=1 scripts/review_pipeline.py eval r1_1.c
```

What the tool prints now:

```text
=== irexec: f2 after regalloc ===
0000: CMP R0(P0),R1(P1)
0001: JMP to 3  if "!="
0002: RETURNVALUE #1
0003: NOP 
0004: R0(T2) <-- #2 SELECT #3 [SELECT cond=0x94]
0005: RETURNVALUE R0(T2)
```

No `barrel_shifts` annotations are printed.

What it should print, ideally together with the pass-boundary dump requested in the previous report:

```text
=== IR before ra:redundant_cmp for f2 ===
...
0001: CMP P0,P1 [orig_index=1]
      barrel_shifts[1] = (stype << 5) | 4
...
0006: CMP P0,P1 [orig_index=6]
      barrel_shifts[6] = (stype << 5) | 8
...
```

The exact encoding is not important; the required capability is printing the side-table annotations that define the effective operand meaning.

## Root cause

The tool lacks side-table annotations in IR dumps.

- `TCC_IR_EXEC_DUMP=1` is described as printing IR “with registers when they are assigned”, not side tables.
- `-dump-ir` prints instruction sections only.
- The rcmp2 root cause depends on `ir->barrel_shifts[q->orig_index]`, but neither dump path prints `barrel_shifts` or `orig_index`.

The missing feature is printing instruction side tables, especially `barrel_shifts`, in IR dumps.

## Regression lock

None.

## Likely fix

Option 1: extend the IR dump format to print side-table annotations for instructions that have them, especially:

```text
orig_index
barrel_shifts[orig_index]
```

Cost: small. This is a dump-format extension.

Option 2: make `barrel_shift_fusion` encode the fused shift meaning in visible IR operands instead of a hidden side table.

Cost: medium. This changes the IR representation and may affect multiple passes.

Not verified.

**Fix complexity:** S
