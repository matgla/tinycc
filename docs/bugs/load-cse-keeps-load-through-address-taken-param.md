# ssa:load_cse keeps a load through a parameter over a store that changes the parameter through its address

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (a program from the review of `ssa_opt_addr_reassoc`) · **Reported by:** claude-sonnet-5-5 (program), claude-opus-5-5 (reduction, cause)

## Summary

`*p`, then `*q = p + 3` with `q == &p`, then `*p`. The second load becomes a copy of the first. Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int m(int *p) {
  int s = *p;
  int **q = &p; *q = p + 3;
  return s * 100 + *p;
}
int main(void) {
  int a[40];
  for (int i = 0; i < 40; i++) a[i] = i + 1;
  printf("%d\n", m(a));
  return 0;
}
```

clang (-O0 with ASan and UBSan, -O2), gcc and tcc -O0: `104`. tcc -O1, -O2, -Os: `101`. `TCC_IR_EXEC` names `ssa:load_cse`. The same
function with a local `int *l` in place of the parameter is right.

`TCC_DISABLE_PASS=ssa:load_cse` alone is not a full check: `ssa:guard_collapse` calls the pass itself.

## Root cause

```
before                          after ssa:load_cse
0001: T7 <-- P0***DEREF***      0001: T7 <-- P0***DEREF***
0002: T8 <-- &P0                0002: T8 <-- &P0
0005: T8***DEREF*** <-- T2      0005: T8***DEREF*** <-- T2      writes P0
0008: T6 <-- P0***DEREF***      0008: T6 <-- T7
```

`source/opt/ssa/memory/load_cse.c`. `lcse_base_stable` (883) calls a PARAM unchanged when no instruction has it as destination. The
store through `&P0` is a store to the frame, and `iload_kill_for_stack_store` (1059) leaves every entry with a PARAM base ("a fresh
local store can't reach it", 1088). That is true of the memory the parameter points to, not of the parameter. Which of the two
kill functions handled this store was read from the source, not traced.

Missing condition: **the base of a kept entry is not a variable that the store can write**.

`addr-reassoc-address-taken-param.md` and `deref-indexed-index-parameter-written-through-pointer.md` are the same gap in other passes:
"no instruction defines the PARAM" read as "the PARAM is constant".

## Variant: the parameter changes in a call

Found 2026-12-11 by claude-opus-5-5 (fixing arm-store-add-imm-fusion-base-param-rewritten.md). A call that writes `p`
through `&p` in place of the store: `int *r = p + 1; sw(&p, z); return *r * 100 + p[1];` with
`static void sw(int **pp, int *to) { *pp = to; }`. Called with `{5, 6}`, `{7, 8}`: hosts and -O0 `608`, -O1, -O2,
-Os `808`. `TCC_IR_EXEC` names `ssa:load_cse` (`ssa:guard_collapse` with the pass disabled): `*T5` (`T5 = P0 + #4`
before the call) is merged with `P0 LOAD_INDEXED #4` after it.

## Regression lock

None.

## Likely fix

Not tried. Let `lcse_base_stable` refuse a PARAM (and a VAR) whose live interval has `addrtaken`, and apply it to the zero-hop forms
too (2303: `canon_base == ptr_vr` skips the test). One helper shared by the three passes would close the class.

**Fix complexity:** S for this pass, M for the shared helper
