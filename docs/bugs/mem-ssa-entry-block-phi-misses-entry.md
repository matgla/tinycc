# Memory SSA: the MemoryPhi of the entry block has no operand for the function's entry

**Status:** closed (fixed 2026-12-23: `tcc_ir_mem_ssa_build` gives the entry block's `MemoryPhi` an extra incoming slot filled with `m->entry_def`, and `tcc_ir_mem_ssa_verify` expects it) · **Severity:** correctness (miscompile), only with `TCC_MEM_SSA_FWD=1` (off by default) · **Found:** 2026-12-03 (card of `tcc_ir_mem_ssa_build`) · **Reported by:** claude-opus-5-5

## Summary

When block 0 is the header of a loop, memory at its start is what the caller left or what a back edge brings.
`tcc_ir_mem_ssa_build` gives the phi one operand per predecessor, and the caller is no predecessor. If one store reaches
all the back edges, `msa_resolve_cover` returns that store for a read in block 0, and `tcc_ir_mem_ssa_load_fwd` replaces
the read by a temp that has no value in the first trip.

## Reproducer

```c
#include <stdio.h>
int g;
__attribute__((noinline)) int f(int n) {
top:;
  int t = g;
  if (t > 100) return t;
  g = n * 3;
  n--;
  if (n & 1) goto top;
  if (n > 0) goto top;
  return g + t;
}
int main(void) {
  g = 1000; int a = f(3);
  g = 50; int b = f(1);
  g = 7; int c = f(40);
  printf("%d %d %d\n", a, b, c);
  return 0;
}
```

`1000 53 120` in clang -O0 with the sanitizers and in tcc at -O0 and -O2. `6 6 120` at -O1, -O2 and -Os with
`TCC_MEM_SSA_FWD=1 python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -w -O1"`.

`TCC_MEM_SSA_DUMP=1` (with the IR after ssa_rename):

```
  blk0: m1(phi) = phi(m2(store), m2(store))        no m0(entry)
  i=0 USE reaches m1(phi)                          0000: T6 <-- GlobalSym***DEREF*** [LOAD]
  i=6 DEF m2(store) <- m1(phi)                     0006: GlobalSym***DEREF*** <-- T1 [STORE]
```

`TCC_MEM_SSA=1` (`tcc_ir_mem_ssa_verify`) is silent: it compares the phi's operands with `num_preds`.

## Root cause

`source/opt/analysis/mem_ssa.c:156`: `num_incoming = cfg->blocks[df].num_preds`. The same gap in the CFG as
[cfg-entry-loop-header-misses-phi.md](cfg-entry-loop-header-misses-phi.md), which is about scalars and the dominance
frontier; a loop with a single back edge has no phi here because of that report (`cfg_df_walk` skips a block with one
predecessor), and the read is then said to reach `entry`, which resolves to nothing.

Missing condition: **a phi in the entry block has the function's entry as one of its values**.

## Regression lock

None.

## Likely fix

An empty entry block, or an entry edge counted as a predecessor, in `tcc_ir_cfg_build` fixes both reports. Here alone: give
the phi of block `entry` one more operand, `m->entry_def`, and let the verifier expect it.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: tcc_ir_mem_ssa_build in opt/analysis/mem_ssa.c (num_incoming at 156) must give the entry-block phi an extra operand for the function entry and tcc_ir_mem_ssa_verify (415) must expect it; the cleaner fix (empty entry block in tcc_ir_cfg_build) touches shared CFG code.)
