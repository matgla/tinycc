# rmw_byte_clear merges a run of byte clears across a jump target: the path that enters the run half-way clears the whole byte

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of tcc_ir_opt_rmw_byte_clear) · **Reported by:** MiniMax-M4

## Summary
`rmw_byte_clear_runs` joins consecutive load-AND-store pairs on one address when the bits they clear cover
byte 0, keeps only the last store and makes it a byte store of 0. Between one pair's store and the next
pair's AND it accepts anything `ir_xform_same_block` accepts
(`source/opt/flat/memory/rmw_byte_clear.c:298`). That helper removes `IR_HZ_JOIN` from its hazard mask
(`source/opt/util/xform.c:27`: `IR_LEGACY_GAP_HZ(IR_HZ_JOIN | IR_HZ_JOIN_END | ...)`), so a label -- a NOP
with `is_jump_target` set -- is not a boundary. A `goto` that lands between the two pairs then executes the
merged byte store, which clears the bits the first pair would have cleared on the other path only.

## Reproducer
`out/a11.c` and `out/a11b.c` (judged "hit", `irexec` names `ssa:rmw_byte_clear`), built with
`armv8m-tcc -fno-pic -mno-sb-relative-got -O1|-O2|-Os`; hosts and tcc -O0 agree.

a11.c:
```c
__attribute__((noinline)) unsigned f(unsigned *p, int c) {
  if (c)
    goto L;
  *p &= 0xFFFFFFF0u;
L:
  *p &= 0xFFFFFF0Fu;
  return *p;
}
```
with `buf[i] = 0x11111111 * (i+1)`, `f(buf + 5, 0)` and `f(buf + 6, 1)`:

- hosts, tcc -O0: `66666600` / `77777707` / `66666600 77777707`
- tcc -O1, -O2, -Os: `66666600` / `77777700` / `66666600 77777700`

a11b.c (the `goto` comes out of a loop, same two masks): hosts/-O0 `66666606` / `77777707` /
`66666606 77777707`; -O1..-Os `66666600` / `77777700` / `66666600 77777700`.

IR (a11.c) before the pass: `TEST_ZERO P1`, `JMP to 5 if "!="`, `T1 <-- P0***DEREF*** AND #-16`,
`P0***DEREF*** <-- T1 [STORE]`, the label at 5, `T3 <-- P0***DEREF*** AND #-241`,
`P0***DEREF*** <-- T3 [STORE]`. After it: only `P0***DEREF*** <-- #0 [STORE]` at 7 survives, so the
`c != 0` path clears bits 0-3 too.

## Root cause
source/opt/flat/memory/rmw_byte_clear.c: `rmw_byte_clear_runs` line 298, together with the
`IR_LEGACY_GAP_HZ(IR_HZ_JOIN | IR_HZ_JOIN_END ...)` exclusion in `ir_xform_same_block`
(source/opt/util/xform.c:26-29). The other `ir_xform_same_block` calls of the pass (lines 240, 403, 480,
and `rmw_byte_clear_find_foldable_add` line 128, `rmw_byte_clear_resolve_addr` line 95) do not depend on a
jump target being a boundary: a path that enters between an AND and its own store, or between the ADD and
the store, was already reading a temp that path never defined.

**Missing condition:** no instruction in (previous store, next AND] may be a jump target, so that every path
reaching the merged store executes all the pairs it replaces.

## Regression lock
none

## Likely fix
In `rmw_byte_clear_runs` replace the check at line 298 with one that keeps `IR_HZ_JOIN` (and
`IR_HZ_JOIN_END`) in the mask, e.g.
`ir_range_safe(ir, run[count-1].store_idx, scan, IR_HZ_ALL & ~(not_control without JOIN))`, or walk the NOPs
between the two pairs and refuse the run when any has `is_jump_target`. Closing the gap in
`ir_xform_same_block` itself is the better place, but it is shared by many passes.

**Fix complexity:** S
