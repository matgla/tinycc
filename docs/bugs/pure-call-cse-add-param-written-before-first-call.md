# ssa:pure_call_cse drops a second pure call on `p + 1` when `*(&p) = v` writes `p` before the first call

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (code review) · **Reported by:** Antigravity, 2026-12-16

## Summary

When `pcse_same_value` recurses through `ADD`/`SUB` (or `LOAD`) operands and reaches the same non-lvalue `VREG` (`va == vb`, such as an address-taken `PARAM` or `VAR`), it only checks `pcse_vreg_unchanged(ctx, va, apos, bpos)` (which scans for direct destination definitions of `va`) and never lowers `*lo` to `min(apos, bpos)`. Consequently, `pcse_match` only checks `pcse_instr_clean` back to the first call's argument setup (`lo`) and misses an indirect store `*(&p) = v` (or call/asm) sitting between `a = p + 1` and the first pure call, reusing the stale call result for the second call at `-O1`, `-O2`, and `-Os`.

## Reproducer

File `out/t06_pcse_addrtaken.c`:

```c
#include <stdio.h>

__attribute__((noinline, pure))
int pure_id(int x) {
    return x * 3 + 1;
}

__attribute__((noinline))
int test_pcse_addrtaken_add(int p, int v) {
    int *q = &p;
    int a = p + 1;
    *q = v;
    int r1 = pure_id(a);
    int b = p + 1;
    int r2 = pure_id(b);
    return r1 + r2;
}

int main(void) {
    printf("%d\n", test_pcse_addrtaken_add(1, 50));
    return 0;
}
```

Output:
- Hosts (`clang` ASan/UBSan, `clang -O2`, `gcc -O2`) and `tcc -O0`: `161`
- `tcc -O1`, `-O2`, `-Os`: `14` (`irexec` identifies `ssa:pure_call_cse`; disabling `ssa:pure_call_cse` restores `161`)

IR before and after `ssa:pure_call_cse` (`test_pcse_addrtaken_add`, `-O1`):

```
0000: T3 <-- &P0                    0000: T3 <-- &P0
0001: T4 <-- P0 ADD #1              0001: T4 <-- P0 ADD #1
0004: T3***DEREF*** <-- P1 [STORE]  0004: T3***DEREF*** <-- P1 [STORE]
0005: PARAM0[call_0] T4             0005: PARAM0[call_0] T4
0006: CALL pure_id --> T5           0006: CALL pure_id --> T5
0007: T6 <-- P0 ADD #1              0007: T6 <-- P0 ADD #1
0008: PARAM0[call_1] T6             0008: NOP
0009: CALL pure_id --> T7           0009: NOP
0010: T2 <-- T5 ADD T7              0010: T2 <-- T5 ADD T5
0011: RETURNVALUE T2                0011: RETURNVALUE T2
```

## Root cause

Pass `ssa:pure_call_cse` (`source/opt/ssa/scalar/gvn.c`: `pcse_same_value`, lines 1470-1471, called recursively from lines 1491-1492 and 1500, and top-level from `pcse_match` line 1582). When `a` and `b` are non-lvalue `IROP_TAG_VREG` operands with `va == vb`, `pcse_same_value` returns `pcse_vreg_unchanged(ctx, va, apos, bpos)` without updating `*lo` to `min(*lo, apos, bpos)` and without checking whether `va` is address-taken (`tcc_ir_vreg_flag_addrtaken_get`). Because `pcse_match` only runs `pcse_instr_clean` on `[lo .. k]`, any indirect store (`*q = v`) or call between `da` (`0001`) and `k` (`0006`) is never inspected.

Missing condition: when `pcse_same_value` matches a non-single-def-TEMP vreg (`va == vb`) across positions `apos` and `bpos`, `*lo` must be updated to `min(*lo, apos, bpos)` (just as the `a.is_lval` branch does at lines 1459-1462) so `pcse_match` checks memory stability over the full span back to the `ADD`/`SUB`/`LOAD` definition, and an address-taken vreg must not be trusted across indirect stores/calls.

## Regression lock

None.

## Likely fix

In `pcse_same_value` (`source/opt/ssa/scalar/gvn.c`:1470-1471), if `va` is not a single-definition `TEMP` (`!pcse_single_temp(ctx, va)`), update `*lo` with `apos` and `bpos` (as lines 1459-1462 do), and reject `tcc_ir_vreg_flag_addrtaken_get(ir, va)` unless the full `[lo .. k]` / `[k .. i]` region is proven free of memory writes and calls (and `pcse_stable_arg` when `across` is set).

**Fix complexity:** S
