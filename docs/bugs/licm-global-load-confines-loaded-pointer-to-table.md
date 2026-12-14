# licm_global_load takes a store through a pointer loaded from a global table for a store into the table

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `tcc_ir_hoist_invariant_global_loads`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`glh_addr_confined_sym` follows the vreg of an operand of ADD/SUB/ASSIGN without looking at `is_lval`. `T5 <-- T3***DEREF*** ADD T4`
is "the value stored at T3, plus T4", but it is walked as "T3 plus T4". T3 is `&st + i*12`, so the write is placed in `st`, and the
load of `g`, which is really written, is hoisted.

## Reproducer

```c
#include <stdio.h>
int g = 1; struct S { int *p; int x, y; } st[4];
__attribute__((noinline)) int f(int n, int k) {
  int s = 0;
  for (int i = 0; i < n; i++) { s += g; st[i & 3].p[k] = i + 10; }
  return s;
}
int main(void) { for (int i = 0; i < 4; i++) st[i].p = &g; int r = f(5, 0); printf("%d %d\n", r, g); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `47 14` |
| tcc -O0 | `47 14` |
| tcc -O1, -O2, -Os | `5 14` |
| tcc -O1, -O2 with `TCC_DISABLE_PASS=licm_global_load` | `47 14` |
`*st[i & 3].p = i + 10;` fails the same way (`out/k.c`).

IR after `ssa:licm_global_load` (-O1; symbols shown by name, the dump prints numbers):

```
0003: T8 <-- GlobalSym(g)***DEREF*** [LOAD]        hoisted
0009: T3 <-- GlobalSym(st) ADD T2
0011: T5 <-- T3***DEREF*** ADD T4
0013: T5***DEREF*** <-- T6 [STORE]
```

## Root cause

Pass: `licm_global_load` (`ssa:licm_global_load` in the dump).
`source/opt/flat/loop/licm.c`, `glh_addr_confined_sym`, lines 259-277: the recursion on `s1`/`s2` accepts a TEMP operand with
`is_lval` set. Only the SYMREF cases (249, 273, 275) test `is_lval`.

Missing condition: **every operand followed through its definition is the value of that temp, not the memory it points at**.

## Regression lock

none

## Likely fix

Not verified. In the three recursive calls (270, 277, and the symref ones are already tested) return NULL when the source operand
`is_lval`. The top-level call must still accept the store's own destination, which is a deref. `lcse_addr_confined` in
`load_cse.c` is worth the same look (not checked).

**Fix complexity:** S
