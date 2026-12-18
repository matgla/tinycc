# `tcc_ir_collect_tu_static_reads_preopt` and summary Phase 1 miss pointer uses that precede `&g` assignment in instruction order

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `tcc_ir_collect_tu_static_reads_preopt`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`tcc_ir_collect_tu_static_reads_preopt` builds and queries its `vreg -> sym` map in a single linear forward pass over `0 .. n-1`. `tcc_ir_collect_tu_func_summary` Phase 1 does the same for pointer escapes (`FUNCPARAMVAL`, `STORE`, `LOAD`), and Phase 2 only checks `op.is_lval` vregs. When a `goto` or backward branch places a pointer use (`use_ptr(p)` or `p[idx]` via `LOAD_INDEXED`) at a lower IR index than its single definition `p = &g`, `tu_vreg_map_lookup` returns `NULL` at the use, so `g` is omitted from both `tu_source_reads` and `static_reads`. `tcc_ir_tu_analyze_dead_statics` marks `g->a.tu_no_readers = 1` and `dead_static_store` deletes stores to `g`.

## Reproducer

`out/a9c_goto_escape_before_def.c` (judged `hit`; also `out/a9d_goto_indexed_before_def.c` with `p[idx]`):
```c
#include <stdio.h>

static int g = 1;

__attribute__((noinline)) void set_g(int v) {
    g = v;
}

__attribute__((noinline)) int use_ptr(int *q) {
    return *q;
}

__attribute__((noinline)) int read_g(int k) {
    int *p;
    if (k) goto init;
    return 0;
use:
    return use_ptr(p);
init:
    p = &g;
    goto use;
}

int main(void) {
    set_g(42);
    printf("%d\n", read_g(1));
    return 0;
}
```

| Build | Output (`a9c`) | Output (`a9d`) |
| --- | --- | --- |
| clang (ASan+UBSan), clang -O2, gcc -O2, tcc -O0 | `42` | `42` |
| tcc -O1, tcc -O2, tcc -Os | `1` | `2` |

With `TCC_DISABLE_PASS=dead_static_store`, both `a9c_goto_escape_before_def.c` and `a9d_goto_indexed_before_def.c` print `42` at every level (`same`).

## Root cause

`source/opt/flat/ipa/tu_func_summary.c`: `tcc_ir_collect_tu_static_reads_preopt` (lines 231-298) and `tcc_ir_collect_tu_func_summary` Phase 1 (lines 478-592) and Phase 2 (lines 738-751, 800-822).

Missing condition: a vreg-to-static lookup at a pointer use or escape must see definitions that appear after the use in IR instruction order (reachable via backward jumps/`goto`), rather than consulting a partially populated map during the single forward scan.

## Regression lock

none.

## Likely fix

Split `tcc_ir_collect_tu_static_reads_preopt` into two passes (build the flow-insensitive `vreg -> sym` map across all instructions to a fixed point over chains first, then classify reads and escapes against the completed map), and in `tcc_ir_collect_tu_func_summary` build `vreg_map` completely in Phase 1 before collecting escapes/loads/derefs in Phase 2 (including non-`is_lval` `LOAD*` pointer bases and `FUNCPARAMVAL`/`STORE` vreg escapes).

**Fix complexity:** S
