# `asm_input_memory_source` rejects spilled pointer vregs, reading uninitialized `r0` for `"m"(*q)`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `asm_input_memory_source` and `tcc_ir_asm_inputs_from_ir`) · **Reported by:** Antigravity, 2026-12-16

## Summary

When a `"m"(*q)` operand's address temp `T3` is replaced in `ASM_INPUT` by another vreg `T24` (`T24***DEREF***`) and register allocation spills `T24`, `asm_input_memory_source` rejects `T24***DEREF***` because `interval->allocation.r0 & PREG_SPILLED` is set. `tcc_ir_asm_inputs_from_ir` then falls back to the dead saved `SValue` (`T3***DEREF***`, `PREG_NONE`), emitting `ldr r0, [r0]` through an uninitialized register at `-O1`, `-O2`, and `-Os` — even though `arm-thumb-asm.c` explicitly supports `VT_LLOCAL` `"m"` operands by loading the spilled pointer into a register.

## Reproducer

`DIR/out/t05_asm_spilled_mem_addr.c`:

```c
// expect: 123 456
#include <stdio.h>

struct pair { int a, b; };

__attribute__((noinline)) int sink(int x) { return x + 1; }

__attribute__((noinline)) int test_spilled(int a, int b, int c, int d, int e, int f, int g, int h, int i, int j) {
    struct pair s = { a, b };
    int *p = &s.b;
    int *q = p;
    int v1 = sink(c);
    int v2 = sink(d);
    int v3 = sink(e);
    int v4 = sink(f);
    int v5 = sink(g);
    int v6 = sink(h);
    int v7 = sink(i);
    int v8 = sink(j);
    int out;
    __asm__ volatile("ldr %0, %1" : "=r"(out) : "m"(*q));
    return out + v1 + v2 + v3 + v4 + v5 + v6 + v7 + v8 - (c+d+e+f+g+h+i+j+8) + (*p - b);
}

int main(void) {
    printf("%d %d\n", test_spilled(100, 123, 1,2,3,4,5,6,7,8), test_spilled(200, 456, 1,2,3,4,5,6,7,8));
    return 0;
}
```

| build | output |
|---|---|
| expected, tcc -O0 | `123 456` |
| tcc -O1, -O2, -Os | `-384827389 -384827389` |

## Root cause

`source/ir/codegen.c:asm_input_memory_source` (lines 1251-1258):

In `test_spilled`, SSA copy propagation rewrites `0026: VReg? <-- T3***DEREF***` to `T24***DEREF***` and eliminates `T3 <-- V1`. Because `T24` is live across eight `sink` calls under high register pressure, linear scan spills `T24` (`allocation.r0 & PREG_SPILLED`). `asm_input_memory_source` tests `if (!interval || interval->allocation.r0 == PREG_NONE || (interval->allocation.r0 & PREG_SPILLED)) return 0;`, causing `tcc_ir_asm_inputs_from_ir` (line 1331) to keep the dead `T3***DEREF***` `SValue` (`PREG_NONE`) instead of rebuilding `T24***DEREF***` (`VT_LLOCAL | VT_LVAL`), which `tcc_ir_fill_registers` (lines 1111-1149) and `arm-thumb-asm.c` (line 1237, `VT_LLOCAL`) already handle.

Missing condition: `asm_input_memory_source` must accept a spilled `cur.is_lval` vreg when `interval` has a valid spill slot (`(interval->allocation.r0 & PREG_SPILLED) || interval->allocation.offset != 0`), rejecting only `allocation.r0 == PREG_NONE && allocation.offset == 0`.

## Regression lock

None.

## Likely fix

In `source/ir/codegen.c:asm_input_memory_source` (line 1254), allow `(interval->allocation.r0 & PREG_SPILLED)` (rejecting only `!interval || (interval->allocation.r0 == PREG_NONE && interval->allocation.offset == 0)`).

**Fix complexity:** S
