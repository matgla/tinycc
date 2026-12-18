# `asm_input_memory_source` rejects `IROP_TAG_SYMREF` when `"m"(*p)` is folded to `&global`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `asm_input_memory_source` and `tcc_ir_asm_inputs_from_ir`) · **Reported by:** Antigravity, 2026-12-16

## Summary

When a pointer `p = &g` is dereferenced in an inline asm memory input `"m"(*p)`, `symref_prop` folds the `ASM_INPUT` marker from `T0***DEREF***` to `GlobalSym(g)***DEREF***` (`IROP_TAG_SYMREF` with `is_lval = 1`) and `T0`'s defining assignment is deleted as dead. At codegen, `tcc_ir_asm_inputs_from_ir` calls `asm_input_memory_source`, which only recognizes `IROP_TAG_STACKOFF` and `IROP_TAG_VREG` and returns `0` for `IROP_TAG_SYMREF`. `tcc_ir_asm_inputs_from_ir` then leaves the saved `SValue` (`T0***DEREF***`, `PREG_NONE`), emitting `ldr r0, [r0]` through an uninitialized register at `-O1`, `-O2`, and `-Os`.

## Reproducer

`DIR/out/t03_f3.c`:

```c
// expect: 42
#include <stdio.h>

static int g = 42;

__attribute__((noinline)) int f3(void) {
    int *p = &g;
    int out;
    __asm__ volatile("ldr %0, %1" : "=r"(out) : "m"(*p));
    return out;
}

int main(void) {
    printf("%d\n", f3());
    return 0;
}
```

| build | output |
|---|---|
| expected, tcc -O0 | `42` |
| tcc -O1, -O2, -Os | `-2122309617` (garbage from uninitialized `[r0]`) |
| tcc -O1/-O2/-Os with `TCC_DISABLE_PASS=symref_prop` | `42` (`same`) |

## Root cause

`source/ir/codegen.c:asm_input_memory_source` (lines 1240-1271), called from `tcc_ir_asm_inputs_from_ir` (line 1331):

After `symref_prop`, the `ASM_INPUT` marker is `GlobalSym(1635)***DEREF***` (`IROP_TAG_SYMREF`, `is_lval = 1`), and `T0 <-- GlobalSym(1635)` is deleted by DCE. `asm_input_memory_source` accepts `IROP_TAG_STACKOFF && !irop_is_llocal(cur)` and `IROP_TAG_VREG`, then returns `0` for `IROP_TAG_SYMREF`, so `tcc_ir_asm_inputs_from_ir` keeps the dead `T0***DEREF***` `SValue`.

Missing condition: `asm_input_memory_source` must also accept a direct symbol object reference (`irop_get_tag(cur) == IROP_TAG_SYMREF && cur.is_lval && irop_is_sym(cur)`).

## Regression lock

None.

## Likely fix

In `source/ir/codegen.c:asm_input_memory_source`, handle `irop_get_tag(cur) == IROP_TAG_SYMREF && cur.is_lval && irop_is_sym(cur)` (returning `*out = cur; return 1;`) alongside `IROP_TAG_STACKOFF`. (`iroperand_to_svalue` already restores `VT_CONST | VT_SYM | VT_LVAL` and the addend.)

**Fix complexity:** S
