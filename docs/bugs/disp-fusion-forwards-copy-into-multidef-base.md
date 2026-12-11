# disp fusion forwards `T1 <- T0` into a base temp that has a second definition on the other arm of a ternary

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (function review of ra_promote_multidef_temps_to_vars; the fault is upstream of it) · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary
`(c ? fp(a) : fp(b))->b = v;` (and the same with a load, or `[3]` on an `int *`) at -O1, -O2 and -Os uses the first arm's pointer
whatever `c` is. For `c == 0` the store goes through an uninitialised register (the store is lost, or the program faults).
The conditional leaves one temp `T1` with two definitions: the call result of the else arm, and `T1 <-- T0 [ASSIGN]` in a block of its own that the then arm
runs. The use `T2 <-- T1 ADD #4` follows at the join. The displacement fusion (flat pass, phase 2, before SSA) folds that ASSIGN into the access and
deletes it, so the join reads `T0` on both paths. It is the same shape as lea-fold-ternary-second-arm-use-reached-from-first.md, in another pass.

## Reproducer
Programs: ~/.cache/tinycc-review/son55/regalloc_entry__ra_promote_multidef_temps_to_vars/`h2.c` (store), `h3.c` (load, the program faults at -O1/-O2/-Os), `h4.c` (`int *`, `[3]`).
```c
#include <stdio.h>
struct S { int a, b, c, d; };
static struct S s1, s2;
__attribute__((noinline)) struct S *fp(int v) { return v ? &s1 : &s2; }
__attribute__((noinline)) void h2(int c, int a, int b, int v) { (c ? fp(a) : fp(b))->b = v; }
int main(void) {
  h2(1, 1, 0, 9); h2(0, 1, 0, 8);
  printf("%d %d\n", s1.b, s2.b);
  return 0;
}
```
Hosts (clang ASan/UBSan, clang -O2, gcc -O2) and tcc -O0: `9 8`. tcc -O1, -O2, -Os: `9 0`.
h3.c (`return (c ? fp(a) : fp(b))->c;`): expected `3 7 7 3`, tcc -O1/-O2/-Os print nothing. h4.c: expected `90 91 1 5`, tcc prints `90 8 1 5`.

IR after compact_nops_pre_jthread (before the fusion phase):
```
0003: CALL fp --> T0     0004: JMP to 8
0005: PARAM0 P2; 0006: CALL fp --> T1   0007: JMP to 9
0008: T1 <-- T0 [ASSIGN]
0009: T2 <-- T1 ADD #4   0010: T3 <-- P3 [LOAD]   0011: T2***DEREF*** <-- T3 [STORE]
```
After compact_nops_pre_slfwd: `0007: JMP to 8   0008: T3 <-- P3 [LOAD]   0009: T0 <-- T3 STORE_INDEXED #4`. The else arm's `T1` is no longer read.
`TCC_DISABLE_PASS=gen:disp` keeps the IR above and the program is right. `-fno-disp-fusion` and `-fno-indexed-memory` do not change it; no other
`gen:` name or pass name does (all 187 `pass_disabled` names and all 37 `OPT_GEN_FLAT` names tried).

## Root cause
source/opt/flat/fusion/disp.c, `OPT_GEN_FLAT(disp, ...)`, lines 119-136 (the block "A single-use ASSIGN copy feeding the base is forwarded through"):
`ir_opt_du_uses(du, base_vr) == 1` and `ir_opt_du_def(du, base_vr, add_idx)` are taken to mean that the ASSIGN is the one definition of the base.
`ir_opt_du_def` returns only the LAST definition in instruction order (analysis/du_chains.c line 102, `du->def[idx] = i`), whatever `def_cnt` is.
The base `T1` has two definitions here. Nothing checks `ir_opt_du_is_single_def(du, base_vr)`, that the copy is in the block of the ADD
(`ir_xform_same_block` is asked only for ADD and access, line 114), or that the copy's source is not written between the copy and the ADD.
Missing condition: the base temp whose copy is forwarded must have exactly one definition (the copy itself), in the same block as the use, and the copy's source must keep its value up to the ADD.

## Regression lock
None.

## Likely fix
In the copy-forward block of disp.c add `ir_opt_du_is_single_def(du, base_vr)` and `ir_xform_same_block(ir, copy_idx, add_idx)` to the guard, and refuse when `copy_src` is a
vreg with a definition between `copy_idx` and `add_idx` (the last point is not shown by a program here, only by reading the code).

**Fix complexity:** S

## Second shape (found in the review of `disp`, merged here)

`*((c ? p + 2 : q + 3) + 1)`: the join temp of an address ternary, forwarded by the same block of `disp.c`; the store form goes wrong the same way. Judged `hit` (2026-12-04).

`h1.c` (load), `h2.c` (store), `b3.c` (nested `?:`, `SUB`, 16-bit load). All judged `hit`.

```c
#include <stdio.h>
__attribute__((noinline)) int f(int c, int *p, int *q) {
  return *((c ? p + 2 : q + 3) + 1);
}
int main(void) {
  int a[8] = {0, 1, 2, 3, 4, 5, 6, 7}, b[8] = {10, 11, 12, 13, 14, 15, 16, 17};
  printf("%d %d\n", f(1, a, b), f(0, a, b));
  return 0;
}
```

clang -O0 with ASan and UBSan, clang -O2, gcc -O2 and tcc -O0: `3 14`. tcc -O1, -O2, -Os: `3 268435937` (the second number is
a leftover register value and changes from level to level; the first call is right because `T0` was set on its path).
`h2.c` (`*((c ? p + 2 : q + 3) + 1) = 99` for c = 1 and c = 0): `b[4]` stays 14 instead of 99, the store of the second call
goes to a stale address.

IR (`dump `h1.c` 1`):

```
=== AFTER compact_nops_pre_jthread ===        === AFTER compact_nops_pre_slfwd ===
0000: TEST_ZERO P0                              0000: TEST_ZERO P0
0001: JMP to 4  if "=="                         0001: JMP to 4  if "=="
0002: T0 <-- P1 ADD #8                          0002: T0 <-- P1 ADD #8
0003: JMP to 6                                  0003: JMP to 6
0004: T1 <-- P2 ADD #12                         0004: T1 <-- P2 ADD #12      (value now unused)
0005: JMP to 7                                  0005: JMP to 6
0006: T1 <-- T0 [ASSIGN]                        0006: T3 <-- T0 LOAD_INDEXED #4   (c == 0 arrives here with T0 unset)
0007: T2 <-- T1 ADD #4
0008: T3 <-- T2***DEREF*** [LOAD]
```

With `TCC_DISABLE_PASS=gen:disp` the IR keeps `T1 <-- T0 [ASSIGN]` and the program is right at every level.
`TCC_IR_EXEC=200` under the judge names `compact_nops_pre_slfwd` (the whole flat fusion phase).
