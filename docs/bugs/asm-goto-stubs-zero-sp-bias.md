# `asm goto` output stubs zero `asm_save_sp_bias`, mis-storing SP-relative outputs on fall-through and later stubs

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `asm_out_edge_stubs` / `tcc_asm_emit_inline`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When an `asm goto` has output operands, at least one reachable label (`asm_out_edge_stubs`), and a non-empty `saved_regset` (`STMDB SP!, {r4..}` in the asm prolog), the first stub's `asm_gen_code(..., is_output=1, ...)` unconditionally resets `asm_save_sp_bias = 0`. Every subsequent stub and the fall-through `asm_gen_code(..., is_output=1, ...)` in `tcc_asm_emit_inline` then compute SP-relative output stack slots (`ST_HOME` / `ST_LLOCAL`) without the `4 * popcount(saved_regset)` SP bias, clobbering saved registers on the stack and leaving the output variable unwritten.

## Reproducer
`out/t01_asm_goto_stub_sp_bias.c` (fails at every -O level, judged at `-O0`):

```c
// expect: ft: out=77 dummy=99
// expect: br: out=88 dummy=99
#include <stdio.h>

__attribute__((noinline))
static void sink(int *p) { (void)p; }

__attribute__((noinline))
static int test_ft(int take) {
    int out = 11;
    int dummy = 99;
    sink(&out);
    sink(&dummy);
    asm goto(
        "cmp %[t], #0\n\t"
        "mov %[o], #77\n\t"
        "beq 1f\n\t"
        "mov %[o], #88\n\t"
        "b %l[L]\n"
        "1:\n"
        : [o] "=r"(out)
        : [t] "r"(take)
        : "r4", "r5", "cc"
        : L
    );
    printf("ft: out=%d dummy=%d\n", out, dummy);
    return out;
L:
    printf("br: out=%d dummy=%d\n", out, dummy);
    return out;
}

int main(void) {
    test_ft(0);
    test_ft(1);
    return 0;
}
```

Output:
- expected: `ft: out=77 dummy=99\nbr: out=88 dummy=99\n`
- `tcc -O0`: `ft: out=11 dummy=99\nbr: out=88 dummy=99\n`

(Also `out/t02_asm_goto_two_labels.c` with two reachable labels prints `ft: a=1 b=10` and `L2: a=1 b=12` instead of `ft: a=10 b=20` and `L2: a=12 b=22`.)

## Root cause
Pass: none (front end / backend inline asm lowering).
- `source/backend/arch/arm/thumb/arm-thumb-asm.c:842` (`asm_gen_code`, `is_output != 0`) sets `asm_save_sp_bias = 0;` after emitting `LDMIA SP!, {saved_regset}`.
- `source/frontend/tccasm.c:2848-2869` (`asm_out_edge_stubs`) calls `asm_gen_code(..., 1, ...)` for each reachable label stub before `tcc_asm_emit_inline` (`source/frontend/tccasm.c:2923`) calls `asm_gen_code(..., 1, ...)` for the fall-through edge. Because the fall-through edge jumped over the stubs (`b out_join`), `saved_regset` is still on the stack when the fall-through (and each stub) begins, so `asm_save_sp_bias` is wrongly `0` after the first stub.

Missing condition: `asm_save_sp_bias` must remain equal to `4 * popcount(saved_regset)` at entry to every output-store block (each stub in `asm_out_edge_stubs` and the fall-through `asm_gen_code` in `tcc_asm_emit_inline`), and only be cleared once all output-store blocks have been emitted.

## Regression lock
none

## Likely fix
In `asm_out_edge_stubs` (`source/frontend/tccasm.c`), save `asm_save_sp_bias` (or restore it around each stub's `asm_gen_code` call) so each stub and the trailing fall-through `asm_gen_code` in `tcc_asm_emit_inline` emit stores with the prolog's SP bias intact.

**Fix complexity:** S
