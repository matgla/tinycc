# The ARM SHL+ADD+LOAD fusion reads the index at the load, after a store or call changed it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (card of `ssa_gen_arm_fuse_shl_add_to_load_indexed`) · **Reported by:** MiniMax-M4

## Summary

`t1 = SHL(idx, #scale); t2 = ADD(base, t1); t3 = LOAD(t2)` becomes `t3 = LOAD_INDEXED(base, idx, #scale)`.  The
index is now read at the LOAD instead of at the SHL, but nothing asks whether `idx` reads memory: a global read
(`GlobalSym***DEREF***`, no vreg) or a deref of a single-definition pointer temp is taken for a value that cannot
change.  A store or a call between the SHL and the LOAD that writes the location the index names then gives a
different address.  Wrong code at -O1, -O2 and -Os.

## Reproducer

`out/x4_minimal.c` (in the review directory):

```c
#include <stdio.h>
int g[8];
int gi;
__attribute__((noinline)) int f(int c)
{
  int *q = g + gi;
  if (c) gi = 7;
  return *q;
}
int main(void)
{
  int k;
  for (k = 0; k < 8; k++) g[k] = k * 5 + 1;
  gi = 2;
  printf("%d\n", f(1));
  return 0;
}
```

| level | output |
|---|---|
| clang -O0 with ASan and UBSan, clang -O2, gcc -O2 | `11` |
| tcc -O0 | `11` |
| tcc -O1, -O2, -Os | `36` |

Judged `hit` by `DIR/judge`; `irexec` names the pass `ssa:target_gens`.  The IR of `f` around it:

```
=== AFTER ssa:dce ===                     === AFTER ssa:target_gens ===
0000: T0 <-- GlobalSym(1589)***DEREF*** SHL #2      0000: NOP
0001: T3 <-- GlobalSym(1588) ADD T0                 0001: NOP
0002: TEST_ZERO P0                                  0002: TEST_ZERO P0
0003: JMP to 5  if "=="                             0003: JMP to 5  if "=="
0004: GlobalSym(1589)***DEREF*** <-- #7 [STORE]     0004: GlobalSym(1589)***DEREF*** <-- #7 [STORE]
0005: NOP                                           0005: NOP
0006: T2 <-- T3***DEREF*** [LOAD]                   0006: T2 <-- GlobalSym(1588) LOAD_INDEXED GlobalSym(1589)***DEREF***
```

Three more programs, each judged `hit` at -O1, -O2 and -Os:

| file | shape | want | got |
|---|---|---|---|
| `out/r1_gsym_base_gsym_idx.c` | global base, global index, store in the other arm | `11\n11\n` | `11\n36\n` |
| `out/w3_gsym_idx_call.c` | the index global is written by a **call** in between | `11\n` | `36\n` |
| `out/w4_ptr_temp_idx.c` | the index is `*ip`, a deref of a single-def temp; `*ip = 7` in the other arm | `11\n11\n` | `11\n36\n` |
| `out/r4_gsym_idx_nobranch.c` | no branch at all: the store is between the SHL and the LOAD | `11\n` | `36\n` |

## Root cause

`source/backend/arch/arm/ssa_opt_arm.c`, `ssa_gen_arm_fuse_shl_add_to_load_indexed`: the index operand is taken
at line 400 (`shl_src1 = tcc_ir_op_get_src1(ir, shl_q)`) and put into the new instruction at line 435 without any
test that it names no memory.  Line 401 asks `arm_indexed_operands_hold` (286-309), which asks
`arm_operand_single_def` (256-269):

```c
int32_t vr = irop_get_vreg(op);
if (vr < 0)
  return 1;                     /* no vreg: a global read or a symbol address */
if (arm_operand_addrtaken(ctx->ir, op))
  return 0;
```

`vr < 0` answers "read-stable" for `GlobalSym(gi)***DEREF***`; and for `T5***DEREF***` the test looks at the
*pointer* `T5` (one definition, address not taken) and never at the memory it names.  The range check that
follows (303-307) only looks for instruction definitions of those vregs, and
`ir_xform_range_preserves_memory` (300) is reached only when a vreg is address-taken.  So the store
`gi = 7` and the call in `w3` are invisible.

The base is guarded against the same thing at line 365 (`if (base.is_lval) return 0;`); the index is not.

Missing condition: **the index operand must not read memory (it must be a plain value), because the fused access
reads it at the LOAD and a store or call in between can write the location it names — and a volatile read of it
must not be moved.**

## Regression lock

None.

## Likely fix

Refuse an index that names memory, next to the base test at line 365: `if (shl_src1.is_lval) return 0;` — or, in
`arm_operand_single_def`, answer 0 for any lvalue operand and for a `vr < 0` operand that is neither a plain
immediate nor a symbol address.  The store twin `ssa_gen_arm_fuse_shl_add_to_store_indexed` (472) needs the same
test: see `this report's store twin below`.  Test: `out/x4_minimal.c` at -O1.

**Fix complexity:** S

## Store twin (same helper, one fix)

### Summary

The store twin of `shl-add-load-indexed-moves-index-read.md`: `t1 = SHL(idx, #scale); t2 = ADD(base, t1);
STORE(t2, v)` becomes `STORE_INDEXED(base, v, idx, #scale)`, and the index is read at the STORE instead of at the
SHL.  `arm_indexed_operands_hold` takes a global read or a deref of a single-definition pointer temp for a value
that cannot change, so a store or a call in between that writes the location the index names sends the store to
another element.  Wrong code at -O1, -O2 and -Os.

### Reproducer

`out/w2_store_twin.c` (in the review directory):

```c
#include <stdio.h>
int g[8];
int gi;
__attribute__((noinline)) void f(int v, int c)
{
  int *q = g + gi;
  if (c) gi = 7;
  *q = v;
}
int main(void)
{
  int k;
  for (k = 0; k < 8; k++) g[k] = k * 5 + 1;
  gi = 2;
  f(99, 0);
  printf("%d\n", g[2]);
  printf("%d\n", g[7]);
  gi = 2;
  f(99, 1);
  printf("%d\n", g[2]);
  printf("%d\n", g[7]);
  return 0;
}
```

| level | output |
|---|---|
| clang -O0 with ASan and UBSan, clang -O2, gcc -O2 | `99\n36\n99\n36\n` |
| tcc -O0 | `99\n36\n99\n36\n` |
| tcc -O1, -O2, -Os | `99\n36\n99\n99\n` |

Judged `hit` by `DIR/judge`; `irexec` names the pass `ssa:target_gens`.  The second call must write `g[2]` and leave
`g[7]` alone; it writes `g[7]`.  The IR of `f`:

```
=== AFTER ssa:dce ===                     === AFTER ssa:target_gens ===
0000: T0 <-- GlobalSym(1589)***DEREF*** SHL #2      0000: NOP
0001: T3 <-- GlobalSym(1588) ADD T0                 0001: NOP
0002: TEST_ZERO P1                                  0002: TEST_ZERO P1
0003: JMP to 5  if "=="                             0003: JMP to 5  if "=="
0004: GlobalSym(1589)***DEREF*** <-- #7 [STORE]     0004: GlobalSym(1589)***DEREF*** <-- #7 [STORE]
0007: T3***DEREF*** <-- P0 [STORE]                  0007: GlobalSym(1588) <-- P0 STORE_INDEXED GlobalSym(1589)***DEREF***
```

### Root cause

`source/backend/arch/arm/ssa_opt_arm.c`, `ssa_gen_arm_fuse_shl_add_to_store_indexed` (472): the index operand is
taken at line 546 and stored at line 574 without a test that it names no memory; line 547 asks
`arm_indexed_operands_hold` (286-309), whose `arm_operand_single_def` (256-269) answers "read-stable" for an
operand with no vreg and for an lvalue whose pointer vreg has one definition.  The base has the test at line 514
(`if (base.is_lval) return 0;`); the index has none.

Missing condition: **the index operand must not read memory, because the fused store computes its address at the
STORE and a store or call in between can write the location the index names.**

### Regression lock

None.

### Likely fix

Next to line 514: `if (shl_src1.is_lval) return 0;` — or make `arm_operand_single_def` answer 0 for any lvalue
operand and for a `vr < 0` operand that is neither a plain immediate nor a symbol address, which fixes the load
twin `ssa_gen_arm_fuse_shl_add_to_load_indexed` (321) at the same time.  Test: `out/w2_store_twin.c` at -O1.

**Fix complexity:** S
