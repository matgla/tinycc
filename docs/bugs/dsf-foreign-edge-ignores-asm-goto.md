# `ssa:diamond_store_fwd` (`dsf_foreign_edge_into`) ignores `asm goto` edges into the diamond or merge load

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `ssa_opt_diamond_store_fwd_core`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`dsf_foreign_edge_into` checks `IJUMP`, `SWITCH_TABLE`, `JUMP`, and `JUMPIF` for control-flow edges entering `(then_start, load_idx]` other than the diamond's own edges, but does not inspect `TCCIR_OP_INLINE_ASM` (`asm goto`) targets. An `asm goto` jumping directly to `load_idx` bypasses both arm stores, yet `ssa_opt_diamond_store_fwd_core` forwards the arm constant to `load_idx`.

## Reproducer

`out/dsf_asm_goto.c`:

```c
#include <stdio.h>

__attribute__((noinline))
int f(int g, int c, int *a) {
  if (g) {
#ifdef __arm__
    asm goto("b %l0" : : : : skip);
#else
    asm goto("jmp %l0" : : : : skip);
#endif
  }
  if (c) {
    a[1] = 42;
  } else {
    a[1] = 42;
  }
skip:
  return a[1];
}

int main(void) {
  int a[4] = {0, 7, 0, 0};
  printf("%d\n", f(1, 0, a));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `7` |
| tcc -O0 | `7` |
| tcc -O1, -O2, -Os | `42` |

IR around `ssa:diamond_store_fwd` at `-O1`:
- `0002` is the `INLINE_ASM` (`asm goto`) targeting `0008` (`skip:`)
- `0005: P2 <-- #42 STORE_INDEXED #4` and `0007: P2 <-- #42 STORE_INDEXED #4`
- `0008: T0 <-- P2 LOAD_INDEXED #4` is rewritten to `0008: T0 <-- #42 [ASSIGN]`.

## Root cause

Pass: `ssa:diamond_store_fwd`, `source/opt/ssa/memory/diamond_store_fwd.c:336-365` (`dsf_foreign_edge_into`, called by `ssa_opt_diamond_store_fwd_core` at line 463).

`dsf_foreign_edge_into` skips `TCCIR_OP_INLINE_ASM` instead of checking its `asm goto` targets via `tcc_ir_asm_goto_target(ir, q, k)`.

Missing condition: **no `asm goto` target (`tcc_ir_asm_goto_target`) enters `(then_start, load_idx]` other than `else_target`**.

## Regression lock

none

## Likely fix

In `dsf_foreign_edge_into` (`source/opt/ssa/memory/diamond_store_fwd.c:340`), when `q->op == TCCIR_OP_INLINE_ASM`, iterate `for (int k = 0, t; (t = tcc_ir_asm_goto_target(ir, q, k)) >= 0; k++)` and return `1` if `t > then_start && t <= load_idx && t != else_target`.

**Fix complexity:** S
