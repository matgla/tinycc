# ssa:loop_bottom_test leaves a `&&label` that names the back-edge JUMP on the tail JUMPIF, behind the tail CMP

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `lbt_try_backedge`) · **Reported by:** MiniMax-M4

## Summary

`ssa:loop_bottom_test` inserts a copy of the header CMP in front of the back-edge JUMP and turns that JUMP into a JUMPIF on the
inverted condition, aimed at the first body instruction. The slot the old JUMP occupied is rewritten with `write_instr_at_nop`,
which gives it a **fresh `orig_index`** (`source/opt/flat/loop/loop_ir_mutate.c:106`). A label whose address is taken (`&&again`) is
anchored on the `orig_index` of the instruction it stands on (`label_resolve`, `source/ir/frame.c:327`); with the anchor gone it
falls back to the index it was carried to, which is the new tail JUMPIF — one instruction **behind** the tail CMP. A `goto *p` to
that label therefore branches on whatever flags the last compare left and never runs the tail test, so the body is entered or
skipped on stale flags.

`ssa_opt_loop_header_dup` refuses a function that takes a label address (`loop_bottom_test.c:1204`); `ssa_opt_loop_bottom_test`
(`loop_bottom_test.c:591`) has no such bail, and `lbt_try_backedge` asks only `jmp_q->is_jump_target` (line 480), which a
`&&label` label does not set. Same family as [lhd-asm-goto-label-on-backedge](lhd-asm-goto-label-on-backedge.md), which covers
the `asm goto` label of `lhd_try_backedge`; an `asm goto` label on the back-edge *is* refused here, because
`tcc_ir_asm_mark_targets` sets `is_jump_target` on it (`out/j3_asmgoto_eq.c`, judged same).

## Reproducer

`/home/mateusz/.cache/tinycc-review/m4c/grp_loop_bottom_test__lbt_skip_nops_15/out/j1b_cgoto_eq.c` — wrong at -O1, -O2 and -Os;
tcc -O0 and the hosts (clang with ASan and UBSan, clang -O2, gcc -O2) print the right answer.

```c
#include <stdio.h>

__attribute__((noinline)) int f(int *q, int *end, int v, int k)
{
  void *tab[2];
  tab[0] = &&again;
  tab[1] = &&out;
  if (k == 2)
    goto *tab[1];
  if (k == 1)
    goto *tab[0];
  while (q != end)
  {
    *q = v;
    q += 1;
  again:;
  }
  return 0;
out:
  return -1;
}

int main(void)
{
  int a[4] = {0, 0, 0, 0};
  printf("%d\n", f(a, a + 4, 7, 0));
  printf("%d\n", a[3]);
  printf("%d\n", f(a, a + 4, 9, 1));
  printf("%d\n", a[3]);
  return 0;
}
```

want `0 7 0 9`, got `0 7 0 7`. With `k == 1` the `goto *tab[0]` lands on the tail JUMPIF: `CMP k,#1` has left the equal flag
set, the tail branch (`if "!="`, the inverted header test) is not taken, and the loop exits without running its body once, so
`a[3]` keeps the 7 of the first call.

## Root cause

`source/opt/ssa/loop/loop_bottom_test.c: lbt_try_backedge`, lines 573-575: `ir->compact_instructions[jmp_pos].op = TCCIR_OP_NOP;
write_instr_at_nop (ir, jmp_pos, TCCIR_OP_JUMPIF, ...)` reuses the back-edge JUMP's slot, so `write_instr_at_nop` replaces its
`orig_index` with a fresh one and the label's anchor disappears; `label_resolve` then returns the carried index `jmp_pos` (the
tail JUMPIF) instead of `cmp_pos` (the tail CMP).

**Missing condition:** a function that takes a label address (`ir->func_has_label_addr`) must not be bottom-tested, or a label
anchored on the back-edge JUMP must be re-anchored on the tail CMP (`cmp_pos`) with `is_jump_target` set there.

## Likely fix

Refuse in `ssa_opt_loop_bottom_test` when `ir->func_has_label_addr`, as `ssa_opt_loop_header_dup` does at
`loop_bottom_test.c:1204`: a computed-goto target is not renumbered by `insert_instr_at`, so no label of such a function can be
trusted to survive the insertion. Alternatively re-anchor labels whose anchor is `jmp_q->orig_index` onto `cmp_pos`
(`tcc_ir_keep_label_ahead`-style) and set `is_jump_target` on it, as `lhd_try_backedge` does for its `onto` branches.

**Fix complexity:** S

## Verified

With `TCC_DISABLE_PASS=ssa:loop_bottom_test` the pass leaves the IR untouched (`out/j1b_cgoto_eq.c` dump: the block
`AFTER ssa:loop_bottom_test` is identical to `AFTER ssa:loop_unroll_partial`), so the wrong answer comes from this pass. The
judge was run twice on the program and reported `hit` both times. `out/j2_cgoto_nz.c` and `out/p3_extra_trip.c` take the same
label with flags that make the stale branch harmless (`TEST_ZERO` is lowered to `cbz`, which sets no flag) and print the right
answer; `out/p4_label_bump.c` (label on the bump, not on the JUMP) and `out/p1_label_copy.c` (label on the forwarded copy) are
also right, so the defect needs the label exactly on the back-edge JUMP.
