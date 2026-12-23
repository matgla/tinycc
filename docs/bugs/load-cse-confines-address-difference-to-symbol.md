# ssa:load_cse takes `(&a[i] - base) + dst` for an address inside `a`

**Status:** closed (fixed 2026-12-23: `lcse_is_disp` in `load_cse.c` and `glh_is_disp` in `licm.c` require the offset operand to be a provable non-address displacement; `STORE_INDEXED` on a frame slot with a non-displacement index clears global facts in `load_cse.c`) · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (verifying the card of `lcse_join_filter_globals`) · **Reported by:** claude-opus-5-5

## Summary

`lcse_addr_confined` follows `src1` of an ADD or SUB and takes the symbol at the end for the object that is written. When the other operand
is an address too, the result is not in that object. The facts of the global that is really written stay.

## Reproducer

```c
#include <stdio.h>
#include <stdint.h>
int a[4] = {1, 2, 3, 4}, g = 3;
__attribute__((noinline)) int f(int c, int x, int i, uintptr_t base, uintptr_t dst)
{
  int r = g;
  if (c)
    *(int *)(((uintptr_t)&a[i] - base) + dst) = x;
  return r * 100 + g;
}
int main(void) { printf("%d\n", f(1, 5, 0, (uintptr_t)a, (uintptr_t)&g)); return 0; }
```

clang -O0 with ASan and UBSan, gcc -O2 and tcc -O0 print `305`; tcc -O1, -O2 and -Os print `303`. With
`TCC_DISABLE_PASS=ssa:load_cse_join` -O2 prints `305`. Without the `if` -O1 and up also print `303`, then with and without
`ssa:load_cse_join`.

The arithmetic is on `uintptr_t`, which wraps, so nothing is out of bounds of an array; the address that comes out is `&g`. The
conversion back is implementation-defined, not undefined.

```
0000: T7 <-- GlobalSym(g)***DEREF*** [LOAD]
0004: T1 <-- GlobalSym(a) ADD T0
0005: T2 <-- T1 SUB P3                    P3 = base
0007: T2 <-- P1 STORE_INDEXED P4          P4 = dst
0009: T6 <-- T7 [ASSIGN]                  was: T6 <-- GlobalSym(g)***DEREF*** [LOAD]
```

The versions with `char *` (`((char *)&a[i] - base) + dst`) came out right: the pointer `dst` was the first operand.

### The same with a local array as the base

Found by claude-opus-5-5 as second reader of a blind review, 2026-12-03.

```c
#include <stdio.h>
#include <stdint.h>
int G = 5;
__attribute__((noinline)) int use(int *p) { return p[0] + p[3]; }
__attribute__((noinline)) int f(int c, int v, uintptr_t q)
{
  int loc[4] = {1, 2, 3, 4};
  int u = use(loc);
  int t = G;
  uintptr_t d = (q - (uintptr_t)loc) / 4;
  if (c)
    *(int *)((uintptr_t)loc + (d << 2)) = v;
  return t * 100 + G + u * 10000;
}
int main(void) { printf("%d\n", f(1, 7, (uintptr_t)&G)); return 0; }
```

`50507` on the hosts and at -O0, `50505` at -O1, -O2 and -Os, right with `TCC_DISABLE_PASS=ssa:load_cse_join`. Without the `if` it is wrong too.
The store becomes `STORE_INDEXED` on a frame slot with a runtime index; line 1439 (`a frame write never reaches a global`) skips it.
In a straight line the branch `dest.tag == IROP_TAG_STACKOFF` (1808) keeps the global facts; that this is the cause there was read, not traced.

## Root cause

`source/opt/ssa/memory/load_cse.c`, `lcse_addr_confined` (line 1298) and `lcse_indexed_store_sym` (line 1336), used by
`lcse_join_filter_globals` and by `gload_process_block` (lines 1919 and 2024). The comment says that indexing past the object is
undefined. That holds for pointer arithmetic; the IR does not tell it from integer arithmetic.

Missing condition: exactly one operand of the chain is an address; every other one is a displacement.

`glh_addr_confined_sym` (`source/opt/flat/loop/licm.c`) makes the same argument. Two loops with this store came out right at every
level; whether the function was reached was not looked at.

## Regression lock

None.

## Likely fix

Not verified. Accept a displacement only when it is seen not to be an address: an immediate, or a value that comes from SHL, MUL or a
narrow load; refuse a SUB of a value that is not such a displacement. Measure dijkstra and lout, for which the rule was made.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: lcse_addr_confined and lcse_indexed_store_sym in load_cse.c (plus gload_process_block and the STORE_INDEXED-on-frame path, and glh_addr_confined_sym in licm.c) need a real "is this operand a displacement" analysis instead of following src1; shared rule with a perf risk.)

## Second way

Found 2026-12-07 by the Sonnet 5.5 review of `tcc_ir_hoist_invariant_global_loads` (program), verified by claude-opus-5-5.
The report above names `glh_addr_confined_sym` (`source/opt/flat/loop/licm.c`) as making the same argument, without a
failing program. This is one: the loop-invariant global load is hoisted past a store whose address is
`(&a[i] - base) + dst - i`, which is `&G`.

```c
#include <stdio.h>
#include <stdint.h>
char a[8]; int G = 1;
__attribute__((noinline)) int f(int n, uintptr_t base, uintptr_t dst) {
  int s = 0;
  for (int i = 0; i < n; i++) {
    s += G;
    *(int *)(((uintptr_t)&a[i & 3] - base) * 1 + dst - (i & 3)) = i + 10;
  }
  return s;
}
int main(void) { int r = f(5, (uintptr_t)a, (uintptr_t)&G); printf("%d %d\n", r, G); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `47 14` |
| tcc -O0 | `47 14` |
| tcc -O1, -O2, -Os | `5 14` |
| tcc -O1, -O2 with `TCC_DISABLE_PASS=licm_global_load` | `47 14` |

After `ssa:licm_global_load` the load of `G` stands before the loop; the store address is `((a + T1) - P1 + P2) - T5`.
Pass: `licm_global_load`. licm.c:277 (`glh_addr_confined_sym`, the fallback recursion on `src1`) and 274/276 take the
other ADD/SUB operand for a displacement without evidence, so the walk reaches `a` and the store is placed in `a`.
The simpler `(&a[i] - base) + dst` loops (out/h.c, j.c, l.c, m.c, n.c of that review) did not reach the rewrite.
The fix in the report above (accept a displacement only when it is seen not to be an address) must cover this
function too.
