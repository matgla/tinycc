# select pass miscompiles `return *p == g` when `p` is a VAR holding a global address

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (local review pipeline) · **Reported by:** qwen4-35b-a3b (report, reproducer) + qwen3.8-flash-next (analysis)

## Summary
`symref_var_address_reentry(0)` returns 0 instead of 1 under tcc -O1/-O2/-Os. The function stores the address of the global `g` into a local `int *p` through an if/else whose two arms assign the same address, writes `sel` into `g`, then returns `*p == g`; the correct answer is always 1. The frontend IR is correct. The miscompile is introduced by a pass: disabling the `select` pass alone restores the correct output at -O1, while disabling `branch`, `ra:branch`, `ssa:branch` or `flat:branch` does not. The `select` pass source is not in the supplied pack (the pack is `source/opt/ssa/cfg/branch.c` and its helpers), so the faulty check cannot be quoted from the code shown.

## Reproducer
```c
// target: ssa_operand_symref_id - condition 3 - VAR-held address reaching def may miss a later control-flow entry
#include <stdio.h>

static int g;

__attribute__((noinline))
int symref_var_address_reentry(int sel) {
    int *p;
    if (sel)
        p = &g;
    else
        p = &g;
    g = sel;
    return *p == g;
}

int main(void) {
    g = 0;
    printf("%d\n", symref_var_address_reentry(0));
    g = 0;
    printf("%d\n", symref_var_address_reentry(1));
    return 0;
}
```
Compile with `-O1` (also wrong at `-O2`, `-Os`). Correct output (gcc, clang ASan/UBSan, tcc `-O0`): `1\n1\n`. Wrong output (tcc `-O1`/`-O2`/`-Os`): `0\n1\n`.

IR the passes start from (frontend dump, relevant lines):
```
0000: TEST_ZERO P0
0001: JMP to 4  if "=="
0002: V0 <-- GlobalSym(1594) [ASSIGN]
0003: JMP to 5 
0004: V0 <-- GlobalSym(1594) [ASSIGN]
0005: T0 <-- P0 [LOAD]
0006: GlobalSym(1594)***DEREF*** <-- T0 [STORE]
0007: T1 <-- V0 [ASSIGN]
0008: CMP T1***DEREF***,GlobalSym(1594)***DEREF***
0009: T2 <-- (cond=0x94)
0010: RETURNVALUE T2
```
The pass that changes the program's behaviour is `select`. Its post-pass IR is not available: `-dump-ir-passes=all` reported no visible change for the suspect pass (or no dump for it), and `irexec` reported no failing pass (`None`), which is consistent with the program calling `printf` (libc is unsupported by irexec).

## Root cause
The deciding fact lies in the `select` pass, which is not in the supplied code pack; the pack contains only `source/opt/ssa/cfg/branch.c` and the listed helpers. What must be checked there is how the pass decides the outcome of the `SELECT` at 0009 that follows the `CMP` at 0008 over two derefs of one global, where the left side is reached through a local `VAR` (`V0`) holding the address of `g`: the VAR's reaching def must be proven to dominate the use on every path, and the two CMP operands may be treated as equal only under that guarantee. Missing condition: the VAR slot def found for the address operand must reach the SELECT's condition on every path (no jump or later control-flow entry lands between the def and the use), and the SELECT outcome must not be folded unless the CMP operands are proven equal on that path.

The reviewer's branch.c analysis is not supported by this reproducer. The frontend IR has no barrel-annotated `CMP` (so the "barrel cleared before validation" path never runs), no `UBFX`/`SHR`/`SAR`/`SHL` bitfield operands (the `V0`/`T1` slots are not `TEMP` bitfield extracts), no `ADD`/`SUB` over reflexive bases, and no `{0,1}` `bool01` shape feeding `CMP #0 ; SETIF NE`; the `CMP` operands are `T1***DEREF***` and `GlobalSym(1594)***DEREF***`, which the supplied `ssa_cmp_values_*` proofs do not accept, and `ssa_fold_cmp_jumpif` returns 0 at line 1043. The pass-disabled runs agree: `TCC_DISABLE_PASS=branch` still prints `0\n1\n`, so the branch.c fold is not the cause.

## Regression lock
None.

## Likely fix
1. In the `select` pass, when a `SELECT`'s condition comes from a `CMP` whose operands are two derefs of one symref reached through a VAR-held address, require a proof that the VAR's reaching def dominates the `SELECT` on every path before folding the `SELECT` to a constant arm; otherwise leave the `CMP`/`SELECT` pair for a later pass. Cost: a dominance/reaching-def check in the select pass plus a unit test in `tests/unit/arm/armv8m` mirroring the if/else-identical-arms shape.
2. Alternatively, if the select pass reuses the branch.c operand-resolution helpers, export and fix the VAR slot-def scan there (the `ssa_var_block_def_src` path used by `ssa_operand_symref_id` condition 3) so that a jump or later entry into the block after the textual def rejects the fold; cost: changing a shared helper and re-running the branch.c unit tests.

Not verified (no compiler change made).

**Fix complexity:** M

## Missing evidence
Needed: the `select` pass source (file, function and line of the faulty check) and the IR after the `select` pass. Not obtained: the pack covers only `source/opt/ssa/cfg/branch.c`; `-dump-ir-passes=all` produced no visible change (or no dump) for the suspect pass, so the post-`select` IR is unknown; `irexec` with `TCC_IR_EXEC_DUMP=1` would print the frontend IR and the IR after the failing pass, but it reported `None` because the program calls `printf` (unsupported). No tool listed gives the `select` pass source; a debug build with a dump added to that pass, or a reduced reproducer without libc, would.

## Full program
```c
// target: ssa_operand_symref_id - condition 3 - VAR-held address reaching def may miss a later control-flow entry
#include <stdio.h>

static int g;

__attribute__((noinline))
int symref_var_address_reentry(int sel) {
    int *p;
    if (sel)
        p = &g;
    else
        p = &g;
    g = sel;
    return *p == g;
}

int main(void) {
    g = 0;
    printf("%d\n", symref_var_address_reentry(0));
    g = 0;
    printf("%d\n", symref_var_address_reentry(1));
    return 0;
}
```
