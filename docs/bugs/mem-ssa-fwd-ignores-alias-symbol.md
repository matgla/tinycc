# tcc_ir_mem_ssa_load_fwd forwards a store over a store through an `alias` of the variable

**Status:** open · **Severity:** correctness (miscompile; only with the opt-in `TCC_MEM_SSA_FWD`) · **Found:** 2026-12-03 (function review) · **Reported by:** claude-sonnet-5-5

## Summary

Memory-SSA treats two different symbols as two disjoint objects. A store through an `alias` name of a global is skipped when the load of the
original name looks for the store that covers it, so the load gets the value of an older store.

## Reproducer

Run with `TCC_MEM_SSA_FWD=1` (the pass is off by default). The other passes with the same alias defect are switched off so the pass named here is
the only one that can change the result: `TCC_DISABLE_PASS=global_sl_fwd,ZZ_gslfwd,ZZ_csfwd,sl_forward,memory_group,ssa:load_cse,load_cse,copy_fwd,ssa:copy_fwd,dse,entry_store,entry_store_group,ZZ_iglh,ssa:diamond_store_fwd,ssa:ptr_store_dse,global_store_dse`.

```c
#include <stdio.h>
#define NI __attribute__((noinline))
int g1 = 1;
extern int g2 __attribute__((alias("g1")));
NI int f(int x)
{
  int *p = &g2;
  g1 = x;
  *p = x + 7;
  int y = g1;
  return y * 2;
}
int main(void){ printf("%d\n", f(5)); return 0; }
```

Program: `~/.cache/tinycc-review/batch2/tcc_ir_mem_ssa_load_fwd/out/h1.c` (also `h2.c`, same with a volatile pointer). clang (ASan/UBSan, -O2), gcc -O2 and
tcc -O0 print `24`; tcc -O1, -O2 and -Os print `10`. Without `TCC_MEM_SSA_FWD` the same command line prints `24` (the pass does not run).
IR before and after the pass (`ssa_phi` -> `ssa:sccp`):

```
0001: GlobalSym(1589)***DEREF*** <-- T0 [STORE]
0004: T1***DEREF*** <-- T2 [STORE]          (T1 = GlobalSym(1590), the alias)
0005: T4 <-- GlobalSym(1589)***DEREF*** [LOAD]       was; now: T4 <-- T0 [ASSIGN]
```

With the flag on, even `tcc -O0` is wrong for the direct form (`g2 = x + 7;` without `p`): the pass runs at every level.

## Root cause

`source/opt/analysis/memref.c: mem_may_alias` answers 0 for `a.sym != b.sym`; `source/opt/analysis/mem_ssa.c: msa_resolve_cover` (line 293)
then steps over the alias store and returns the first store as the cover, and `tcc_ir_mem_ssa_load_fwd` (lines 379-380) rewrites the load.

Missing condition: two symbols are disjoint only if neither is an `alias` (or asm-label name) of the other's object. Same class as
[global-sl-fwd-ignores-alias-symbol.md](global-sl-fwd-ignores-alias-symbol.md); another function.

## Regression lock

None.

## Likely fix

Make `mem_may_alias` answer 1 for GLOBAL locations of different symbols when either symbol is an alias or has an asm label (the other passes need the
same query). Not verified.

**Fix complexity:** M

## Verified

Not judged again with `TCC_MEM_SSA_FWD=1`.
