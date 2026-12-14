# tcc_ir_mem_ssa_load_fwd forwards a store over a store through a second block-scope `extern` of the same variable

**Status:** open · **Severity:** correctness (miscompile; only with the opt-in `TCC_MEM_SSA_FWD`) · **Found:** 2026-12-04 (function review) · **Reported by:** MiniMax-M4

## Summary

Two block-scope `extern int g;` declarations name one object, and while `g` has no ELF symbol yet each is a `Sym` of its own in the IR.
Memory-SSA decides "same global" by the `Sym *`, so `mem_may_alias` calls the second symbol's store disjoint from the first symbol's
load; `msa_resolve_cover` steps over it and `tcc_ir_mem_ssa_load_fwd` hands the load the value of the older store.

Same class as [mem-ssa-fwd-ignores-alias-symbol.md](mem-ssa-fwd-ignores-alias-symbol.md),
but that report is the `alias` attribute / asm label; this one is the split `Sym` of
[dead-global-stores-split-undefined-extern.md](dead-global-stores-split-undefined-extern.md),
which the alias test does not cover.

## Reproducer

Run with `TCC_MEM_SSA_FWD=1` (the pass is off by default). The other passes with the same defect are switched off so the pass named
here is the only one that can change the result:
`TCC_DISABLE_PASS=global_sl_fwd,ZZ_gslfwd,ZZ_csfwd,sl_forward,memory_group,ssa:load_cse,load_cse,copy_fwd,ssa:copy_fwd,dse,entry_store,entry_store_group,ZZ_iglh,ssa:diamond_store_fwd,ssa:ptr_store_dse,global_store_dse,ssa:guard_collapse,ssa:dce`.
(`ssa:load_cse` alone is not enough: `guard_collapse.c:34` calls `ssa_opt_load_cse` itself.)

```c
#include <stdio.h>
__attribute__((noinline)) int f(int c, int x, ...)
{
  extern int g;
  int y;
  g = x;
  if (c) { extern int g; g = x + 7; }
  y = g;
  return y;
}
int g = 3;
int main(void)
{
  printf("%d\n", f(1, 5));
  printf("%d\n", f(0, 5));
  return 0;
}
```

Program: `out/bext1.c`.

| level | output |
| --- | --- |
| clang -O0 -fsanitize=undefined,address | `12\n5\n` |
| clang -O2 | `12\n5\n` |
| gcc -O2 | `12\n5\n` |
| tcc -O0 (with `TCC_MEM_SSA_FWD=1`) | `12\n5\n` |
| tcc -O1, -O2, -Os (with `TCC_MEM_SSA_FWD=1`) | `5\n5\n` |
| tcc -O1, -O2, -Os without `TCC_MEM_SSA_FWD` (same `TCC_DISABLE_PASS`) | `12\n5\n` |

The last line is the control: with every other store->load pass that compares `Sym *` switched off and memory-SSA off, the judge
answers `same`; with `TCC_MEM_SSA_FWD=1` it answers `hit`.

IR around the pass (`ssa_phi` is dumped before memory-SSA, `ssa:sccp` after it):

```
0001: GlobalSym(1593)***DEREF*** <-- T0 [STORE]      /* the outer extern */
0005: GlobalSym(1593)***DEREF*** <-- T1 [STORE]      /* the inner extern: another Sym */
0006: T3 <-- GlobalSym(1593)***DEREF*** [LOAD]       was; now: T3 <-- T0 [ASSIGN]
```

The memory-SSA dump of `f`: `blk2: m1(phi) = phi(m2(store), m3(store))`, `i=6 USE reaches m1(phi)`. Both incoming operands
resolve to `m2`, the outer store, because `mem_may_alias` answers 0 for the two symbols.

## Root cause

- `source/opt/analysis/memref.c: mem_may_alias` (line 205) answers 0 for `a.sym != b.sym`;
- `source/opt/analysis/mem_ssa.c: msa_resolve_cover` (line 293) takes that as "disjoint store: L's value is unchanged across it"
  and keeps walking to the older store;
- `source/opt/analysis/mem_ssa.c: msa_exact_cover` (line 264) has the same `s.sym != l.sym` test;
- `source/opt/analysis/mem_ssa.c: tcc_ir_mem_ssa_load_fwd` (lines 379-380) rewrites the load into a copy of the older store's value.

Pass: `tcc_ir_mem_ssa_load_fwd` (the memory-SSA phase 2 of `tcc_ir_ssa_regalloc`, run only with `TCC_MEM_SSA_FWD`).
Function and line: `msa_resolve_cover`, `source/opt/analysis/mem_ssa.c:293`, with `mem_may_alias`,
`source/opt/analysis/memref.c:205`.

Missing condition: one object has one `Sym` in the IR also before it has an ELF symbol, so two symrefs are disjoint only when the
two `Sym`s are known to name different objects.

## Regression lock

None.

## Likely fix

Not verified. The `alias` sibling proposes an alias-aware "same object" test in `mem_may_alias`; that does not close this one,
because neither `Sym` is an alias of the other. The split itself belongs in
`source/frontend/gen/sym/attr_merge.c: canonical_global_sym` (`sym->c <= 0` returns the block-scope `Sym` unchanged): look for the
file-scope `Sym` of the same name and type, and do not merge a `static` local that hides a global. Until then, memory-SSA could
refuse to forward whenever either location's `Sym` has no linker address yet.

**Fix complexity:** M
