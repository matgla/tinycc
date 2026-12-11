# diamond_store_fwd forwards the arm constant to a load whose index vreg was redefined after the stores

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `dsf_load_matches_addr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`ssa:diamond_store_fwd` replaces the merge-point `LOAD_INDEXED` by the constant both arms stored.
The address match for the register-index form compares the index *vreg number* only
(`dsf_index_same`, `dsf_load_matches_addr` line 302); nothing checks that the index vreg keeps its
value between the arm's store and the load. When both arms do `k++` after the store, the load reads
`p[k+1]` but is replaced by the constant stored to `p[k]`.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f_idx(int *p, int k, int c) {
  if (c > 3) { p[k] = 5; k++; } else { p[k] = 5; k++; }
  return p[k] + c;
}
int main(void) {
  int a[8];
  for (int c = 0; c < 8; c += 5) {
    for (int i = 0; i < 8; i++) a[i] = 100 + i;
    printf("%d\n", f_idx(a, 2, c));
  }
  return 0;
}
```
(judged form: out/p3.c, function f_idx).

| build | output |
|---|---|
| hosts | `103` `108` |
| tcc -O0 | `103` `108` |
| tcc -O1 | `5` `10` |
| tcc -O2 | `5` `10` |
| tcc -Os | `5` `10` |
| tcc -O1 / -O2, `TCC_DISABLE_PASS=ssa:diamond_store_fwd` | `103` `108` |

The load of a[3] became the constant 5 stored to a[2]. Judge verdict: hit, irexec `ssa:diamond_store_fwd`.

## Root cause
Pass: `ssa:diamond_store_fwd` (shown by the disabling run). The lines below are from reading the
source (inference, not shown by an IR dump).
source/opt/ssa/memory/diamond_store_fwd.c: `dsf_load_matches_addr` (line 302,
`tcc_ir_op_src2_vreg(ir, q) != addr->index_vr`) and `dsf_index_same` (line 245): the index is
matched by vreg identity, with no def-between check (the base, by contrast, goes through
`dsf_expr_equal`, which sees a second def). `dsf_find_merge_load` only stops at stores, jumps and
effect barriers, which a plain `ADD k,k,#1` is not.

## Regression lock
none

## Likely fix
Missing condition: the index vreg has no definition between the stores and the load (reject when
`dsf_vreg_single_real_def(index_vr)` is false, or scan [then_start, load_idx) for a dest equal to
`index_vr`). Do the same for the immediate-free path of `dsf_index_same` in the caller.

**Fix complexity:** S
