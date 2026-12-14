# flat deref_indexed_fusion moves the load up to the ADD, above a store or call that writes the location

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (card of `ir_gen_deref_indexed_fusion`) · **Reported by:** GLM-5.4

## Summary

`ir_gen_deref_indexed_fusion` (the flat pass, phase 2) rewrites the ADD that forms the address of a dereferenced operand
into the LOAD_INDEXED that feeds the consumer. The read therefore happens at the ADD, not at the consumer. Nothing checks
that the memory in between is left alone: `ir_xform_same_block` only looks at control flow, and calls, stores and volatile
accesses are explicitly not control flow. A store or a call between the ADD and the consumer that writes the location is
read too early. Wrong code at -O1, -O2 and -Os.

Related, but a different function and a different gap: `deref-indexed-load-moves-above-local-write.md` (`ssa:deref_indexed`,
`di_try`, which does test for memory writes and misses a write to a VAR). Here the write is an ordinary `STORE` or a call,
and this function has no test for writes at all.

## Reproducer

Programs from the review (2026-12-03), each judged `hit` and re-run 2026-12-04:

| file | want | -O1 / -O2 / -Os |
|---|---|---|
| `c2_store_between_scaled.c` | `7` | `1` |
| `c1_store_between_disp.c` | `7` | `1` |
| `c7_call_between.c` | `7` | `1` |
| `c12_call_between_scaled_arg.c` | `23` | `2` |

```c
#include <stdio.h>
int g[16];
__attribute__((noinline)) int sink(int a, int b) { return a * 3 + b; }
__attribute__((noinline)) int h(int *q) { *q = 7; return 0; }
__attribute__((noinline)) int f(int *p, int i) {
  return sink(*(p + (i << 2) + h(p + 4) * 0), 2);
}
int main(void) { g[1] = 3; int r = f(g, 1); printf("%d\n", r); return 0; }
```

`23` with clang (-O0 with UBSan and ASan, -O2) and gcc -O2, and with tcc -O0; `2` at -O1, -O2 and -Os. `23` at every level
with `-fno-indexed-memory`. `TCC_IR_EXEC=200` under the judge names `compact_nops_pre_slfwd`, the first dump stage after
phase 2, where the IR of `f` is:

```
before (after propagation_group)         after phase 2
0000: T0 <-- P1 SHL #2                   0000: T0 <-- P1 SHL #2
0001: T1 <-- P0 ADD T0                   0001: T6 <-- P0 LOAD_INDEXED T0      reads g[4] before h writes it
0003: PARAM0[call_1] T3    (h's p + 4)   0003: CALL h
0004: CALL h                             0005: PARAM0[call_0] T6
0005: PARAM0[call_0] T1***DEREF***       ...
```

The displacement form (`c1`): `return (*(int *)((char *)p + 4 + 0 * (*q = 7))) & 15;` with `q == p + 1`: the IR goes from
`T0 <-- P0 ADD #4; T1***DEREF*** <-- #7 [STORE]; T2 <-- T0***DEREF*** AND #15` to `T3 <-- P0 LOAD_INDEXED #4` in front of the store.

All four shapes are valid C: the write is to `*q` / through the call, sequenced before the dereference, and the address
operands (`p`, `i`) are not written. `TCC_DISABLE_PASS=gen:deref_indexed_fusion` does not switch this generator off
(`tcc_ir_opt_run_gens` has no such check); the flag above does.

## Root cause

`source/opt/flat/fusion/gens_fusion.c`, `ir_gen_deref_indexed_fusion`: line 779 turns `add_q` (the ADD) into the load, line
784-789 hand its result to the consumer at index `i`. The only conditions on what lies between `add_idx` and `i` are
`ir_xform_same_block` (695, 729), whose `not_control` list leaves `IR_HZ_CALL`, `IR_HZ_MEM_WRITE`, `IR_HZ_MEM_READ`,
`IR_HZ_VOLATILE` and `IR_HZ_UPDATES_SRC` out of the test, and the redefinition loop at 737-745 (register only, displacement
form only).

Missing condition: **no store, call or volatile access between the ADD and the consumer may write or read the loaded location.**

## Regression lock

None.

## Likely fix

Before the rewrite, run the range `add_idx..i` through `ir_xform_range_preserves_memory` (`source/opt/util/xform.c`) and
decline when it does not; the SHL form must cover `shl_idx..i`, and additionally refuse a redefinition of the base or index
vreg in that range as `ir_gen_indexed_memory_fusion` does (gens_fusion.c, the two loops after "neither may be redefined in
between"). `TCC_IR_EXEC=200` on `c12_call_between_scaled_arg.c` is the check.

**Fix complexity:** S
