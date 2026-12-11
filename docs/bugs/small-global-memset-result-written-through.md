# small_global_memset_to_store drops a memset call whose result is the base of a store

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (function review) · **Reported by:** claude-sonnet-5-5

## Summary
`tcc_ir_opt_small_global_memset_to_store` turns `memset(&global, 0, N)` (N = 1, 2, 4) into one
`STORE #0` and NOPs the call's PARAMs. For a `FUNCCALLVAL` it first checks that nothing reads the
returned pointer, but the scan (lines 52-69) looks only at the src1 and src2 operands of other
instructions. A store through the returned pointer carries the pointer in its DEST operand
(`STORE` with a `***DEREF***` dest, or `STORE_INDEXED` with the base as dest), so it is not seen.
The call is rewritten, its result vreg is never defined, and the later store goes to an undefined
register or address: the write is lost, or goes to a wild address.

The pass is ungated by -O (`ssa:mem_init` runs at -O0 too). It is reached only when `mem_inline`
has declined the call. `mem_inline` declines it because its own reader scan (`mi_result_used`)
counts an lval dest (in out/e1.c at that time the result is still the src1 of an `ADD`; a later
pass fuses `ADD` + store into `STORE_INDEXED`, whose base is a dest operand, before this pass runs).
Plain `memset(&g, 0, 4)` with an unused result never gets here (`mem_inline` makes it stores
first), which is why the bug needs the result to be used as an address.

## Reproducer
Program: out/e1.c, judged `hit` (-O1, -O2, -Os; -O0 and the hosts agree).
```c
#include <stdio.h>
#include <string.h>
int g8[2] = {0x11111111, 0x22222222};
__attribute__((noinline)) int f(int v) {
  ((int *)memset(&g8[0], 0, 4))[1] = v;
  return g8[0] + g8[1];
}
int main(void) { printf("%d\n", f(9)); return 0; }
```
Output: hosts and tcc -O0 `9`; tcc -O1, -O2, -Os `572662306` (0x22222222: the store of 9 into
`g8[1]` is lost). IR after `small_global_memset_to_store` at -O1:
`GlobalSym<g8>***DEREF*** <-- #0 [STORE]` then `T0 <-- T2 STORE_INDEXED #4` with T0 never defined.

Second form, a plain store through the result, wrong at every level, -O0 included: out/b1.c
(`*(int *)memset(&g4, 0, 4) = v; return g4;`: want `9`, tcc -O0 `0`) and out/e2.c
(`*(short *)memset(&gs2[1], 0, 2) = (short)v;`). The judge calls these `o0` because the pass has
no -O gate; `TCC_DISABLE_PASS=ssa:mem_init` gives the right result at -O0 (checked on b1.c:
the call to memset stays and `str r1, [r0]` stores through its result).

## Root cause
source/opt/flat/memory/small_global_memset_to_store.c: tcc_ir_opt_small_global_memset_to_store,
lines 52-69 (the `has_reader` scan). Missing condition: no instruction may use the call's
destination vreg in its DEST operand as an address (`STORE`, `STORE_INDEXED`, any op whose dest is
an lval or a base and not a definition). Sibling of memmove-result-written-through.md
(`tcc_ir_opt_memmove_to_indexed_stores`, same scan, same omission).

## Regression lock
none

## Likely fix
In the scan also test the DEST operand: if `irop_config[sq->op].has_dest` and the dest vreg equals
`ret_vr` and the dest is read as an address (lval dest of `STORE`, base of `STORE_INDEXED`), count
a reader (as `mi_result_used` in mem_inline.c does for an lval dest, but it must also take the
`STORE_INDEXED` base, which is a non-lval dest). One shared helper for the three passes would do.

**Fix complexity:** S
