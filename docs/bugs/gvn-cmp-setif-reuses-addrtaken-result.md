# ssa:gvn reuses the result of an earlier CMP+SETIF although that result is an address-taken variable that was overwritten through its address

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `gvn_try_cmp_setif`) · **Reported by:** claude-sonnet-5-5

## Summary

`t = a < b;`, then `t` is changed through its address (a call, or a store through a pointer), then `u = a < b;`. The second
comparison becomes `u = t` (the new, overwritten `t`). Wrong code at -O1, -O2 and -Os; -O0 and the hosts are right. Plain C.
Both GVN paths do it: the dominator-scoped table (operands `a`, `b` stable: `v1.c`, `h2.c`) and the block-local cache (the operand is
a multi-def temp: `h3.c`).

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) void setv(int *p, int v) { *p = v; }
__attribute__((noinline)) int f(int a, int b) {
  int t;
  t = a < b;
  setv(&t, 7);
  int u = a < b;
  return t * 10 + u;
}
int main(void) {
  printf("%d\n", f(1, 5));
  printf("%d\n", f(9, 5));
  return 0;
}
```

(`out/v1.c` in the review directory; the same with a store through a `volatile` pointer instead of the call: `out/h1.c`; the second
compare in an `if` branch: `out/h2.c`; the compare operand a `c ? x : y` temp, block-local path: `out/h3.c`.)

clang (-O0 with ASan and UBSan, -O2), gcc -O2 and tcc -O0: `71` and `70`. tcc -O1, -O2, -Os: `77` and `77`.
`TCC_IR_EXEC` names `ssa:gvn`.

## Root cause

`source/opt/ssa/scalar/gvn.c`, `gvn_try_cmp_setif`. The IR (v1, -O2) before and after the pass:

```
0000: CMP P0,P1                       0000: CMP P0,P1
0001: V0 <-- (cond=0x9c)              0001: V0 <-- (cond=0x9c)         V0 is `t`, an address-taken VAR
0002: T0 <-- &V0                      0002: T0 <-- &V0
0003: PARAM0[call_0] T0               0003: PARAM0[call_0] T0
0004: PARAM1[call_0] #7               0004: PARAM1[call_0] #7
0005: CALL setv                       0005: CALL setv                  writes V0
0006: CMP P0,P1                       0006: NOP
0007: T3 <-- (cond=0x9c)              0007: T3 <-- V0 [ASSIGN]         reads the overwritten V0
```

The function takes `dest_vr` of the SETIF as the value number's result (lines 866-868, entry at 905-914 and 936-944) and checks only
that it is a vreg, not an lvalue, and that `dvi->def_count <= 1` (902-904, 931-933). `dvi = ssa_opt_vinfo(ctx, dest_vr)` is NULL for
every vreg that is not a TEMP (use_def.c: `ssa_opt_vinfo`), so for a VAR or PARAM dest the guard `dvi && ...` is skipped and no
single-definition test happens at all. An address-taken VAR is the case that matters: it is not renamed by SSA, and a call or a store
through its address writes it with no instruction that names it as a dest. The local cache's kill rule (`gvn_local_invalidate`) kills
an entry whose *source* is an address-taken PARAM or an lvalue on a store, never an entry whose *result* is an address-taken VAR.
The pure-ALU path of the same pass has the condition (`gvn_visit`: `TCCIR_DECODE_VREG_TYPE(dest_vr) != TCCIR_VREG_TYPE_TEMP` ->
`continue`); this function lacks it.

Missing condition: the vreg that `gvn_try_cmp_setif` records and later copies from must be a single-definition TEMP, not an address-taken VAR (or PARAM) that something else can overwrite.

## Regression lock

None.

## Likely fix

In `gvn_try_cmp_setif`, right after the `dest_vr < 0 || lval` test at line 867, return 0 unless
`TCCIR_DECODE_VREG_TYPE(dest_vr) == TCCIR_VREG_TYPE_TEMP` (as the ALU path does), or at least unless the vreg's live interval is not
`addrtaken`. See also [gvn-cmp-setif-dest-is-own-operand.md](gvn-cmp-setif-dest-is-own-operand.md): the same test fixes it.

**Fix complexity:** S
