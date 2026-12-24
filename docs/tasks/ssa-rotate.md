# ssa-rotate: one pass that rotates loops, in SSA

**Status:** open · **Fix complexity:** L · **Depends on:** ssa-cfg-edit · **Board:** required
**Plan:** [step 2a](../plans/opt_single_ssa.md)
**Hidden tests:** 8 files, sha256 9455bd4c75b10fe8

## Goal

`ssa:rotate` turns the loops that `ssa:loop_rotate`, `ssa:loop_bottom_test`, `ssa:loop_header_dup` and `loop_relayout` turn today, inside early SSA, and
those four go (about 2,600 lines). The later loop passes then see rotated loops in SSA form. This task decides whether the design holds: if it
cannot match the flat passes, stop and say so in the plan.

## Interface

`int ssa_opt_rotate(IRSSAOptCtx *ctx)` in `source/opt/ssa/loop/rotate.c`; pass name `ssa:rotate` (dump, `TCC_DISABLE_PASS`), run once at the end of the
last round of early SSA, before `ssa:early` is dumped.

## Steps

1. The header `H` stays where it is and becomes the guard. `ssa_edit_copy_block` appends `H2` behind the latch, with the latch's operands for the phis of `H`;
   the latch goes to `H2`; after the commit `ssa_edit_repair` joins each value of `H` that is read outside it.
2. Refuse: a call, `asm`, a volatile access or a second definition in the header; more than one latch; a header above the flat pass's size limit; and, as
   today, a body that reads through a pointer where `loop_rotate` refuses it.
3. Compare object by object with the flat passes still on behind it. When they find nothing any more, delete them.
4. `ssa:reroll`, x86_64's `sum_idiom` and `ssa:loop_guard_elim` run later on the new shape: check them first.

## Done when

- `flat/loop/loop_rotate.c`, `flat/loop/loop_relayout.c`, `ssa/loop/loop_rotate.c` and `ssa/loop/loop_bottom_test.c` are gone; their pass names too.
- With `ssa:rotate` disabled a simple counting loop is tested at the top again (two jumps per trip).
- No loop of `LOOP_LIMITS` in `test_ssa_ratchet.py` is longer, no function has more SSA forms.
- Cycles on the RP2350 no worse than before over the benchmark set of the plan's gate 2.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `loop_shapes_*.c` at every level, `test_ssa_block_order*`, `test_ssa_ratchet.py`.
- `180_loop_rotation_condbody.c`, `186_fuzz_nested_loop_rotation.c`, `373_loop_rotate_global_call.c`, `463_rotate_switch_in_body.c`. In `FIRES` the three old names become one.

## Hidden tests

- Where the pass runs, what is gone, jumps per trip with and without it, loop length of eight loops; programs made of loops.

## Not in this task

- Loops that stay tested at the top today ([ssa-rotate-rest](ssa-rotate-rest.md)). Merging several latches.
