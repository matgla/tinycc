# flat `deref_indexed_fusion` reads the redefined index in the scaled-index form when reassigned between `SHL` and `ADD`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `tcc_ir_opt_run_gens` / `ir_range_safe_except` callers) · **Reported by:** Antigravity, 2026-12-16

## Summary

At `-O1`, `-O2`, and `-Os`, flat `deref_indexed_fusion` (`source/opt/flat/fusion/gens_fusion.c: ir_gen_deref_indexed_fusion`) folds `V0 <-- P1 SHL #2` (`shl_idx`), `T0 <-- P0 ADD V0` (`add_idx`), and a dereferencing consumer `CMP T0***DEREF***, #20` (`i`) into `T3 <-- P0 LOAD_INDEXED P1, #2` placed at `add_idx`. When `P1` (`index_op`) is overwritten between `shl_idx` and `add_idx` (`P1 <-- #0 [STORE]`), the `LOAD_INDEXED` placed at `add_idx` reads `P0[0]` using the new `P1` instead of `P0[old_P1]`.

## Reproducer

Program (`out/test_deref_shl_redef_min.c`):

```c
#include <stdio.h>
#include <stdint.h>

__attribute__((noinline))
int f_shl_redef(int *base, int idx)
{
    uintptr_t off = (uintptr_t)idx * sizeof(int);
    idx = 0;
    if (*(int *)((char *)base + off) == 20)
        return idx + 100;
    return idx + 200;
}

int main(void)
{
    int a[4] = {10, 20, 30, 40};
    printf("%d\n", f_shl_redef(a, 1));
    printf("%d\n", f_shl_redef(a, 2));
    return 0;
}
```

| Level / compiler | Output |
|---|---|
| Hosts (clang ASan/UBSan, clang -O2, gcc -O2), `tcc -O0` | `100` `200` |
| `tcc -O1`, `-O2`, `-Os` | `200` `200` |
| `tcc -O1`, `-O2`, `-Os` with `-fno-indexed-memory` (`out/test_deref_shl_redef_nomem.c`) | `100` `200` |

IR of `f_shl_redef` (`dump test_deref_shl_redef.c 1`):

```
=== AFTER compact_nops_pre_jthread ===
0000: V0 <-- P1 SHL #2
0001: P1 <-- #0 [STORE]
0002: T0 <-- P0 ADD V0
0003: CMP T0***DEREF***,#20
...
=== AFTER compact_nops_pre_slfwd ===
0000: P1 <-- #0 [STORE]
0001: T3 <-- P0 LOAD_INDEXED P1
0002: CMP T3,#20
```

## Root cause

Pass: `gen:deref_indexed_fusion` (flat fusion phase, `tcc_ir_opt_gens_deref_indexed_ex`, driven by `tcc_ir_opt_run_gens`).

In `source/opt/flat/fusion/gens_fusion.c`, `ir_gen_deref_indexed_fusion` lines 680-700 (the scaled-index branch `shl_idx >= 0`) only checks `ir_xform_same_block(ir, shl_idx, i)` at line 698 and never checks whether `index_op` (or `base_op`) is redefined in `(shl_idx, add_idx)` / `(shl_idx, i)`. Unlike the displacement branch (lines 737-749) and `ir_gen_indexed_memory_fusion` (lines 455-467), it rewrites `add_q` (`add_idx`, after `P1 <-- #0 [STORE]`) to `LOAD_INDEXED [P0, P1, #2]` and NOPs `shl_q`, evaluating `P1` at `add_idx` instead of `shl_idx`.

Missing condition: neither `index_op` nor `base_op` may be redefined (directly or through its address if address-taken) between `shl_idx` and `add_idx` (and `i`), and no control-flow join or exit may lie in `(shl_idx, i]`.

## Regression lock

None.

## Likely fix

In `source/opt/flat/fusion/gens_fusion.c: ir_gen_deref_indexed_fusion` (around line 698), add the same redefinition check for `base_op` and `index_op` across `(shl_idx, i)` as in `ir_gen_indexed_memory_fusion` lines 455-467 (and refuse if `index_op` / `base_op` is address-taken and memory is written in `(shl_idx, i)`).

**Fix complexity:** S
