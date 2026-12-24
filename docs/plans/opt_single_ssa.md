# Plan: one SSA form per function, kept instead of rebuilt

**Status (`2026-12-21`):** step 0 done ("ssa: the order of the blocks is free while the code is in SSA form"); steps 1-7 open. Part of
[opt_ssa_first_redesign.md](opt_ssa_first_redesign.md) (Phases 2.2 to 4): that file keeps the results, this one says what to do next.
Each step has one or more tasks in [docs/tasks](../tasks/README.md), with exact interfaces and tests; where the two differ, the task is right.

**Goal:** one SSA construction and one deconstruction per compile of a function at `-O1` and up. Today there are two to eight: one to seven
early rounds (`run_early_ssa_round`: the unroller leaves SSA after every level) and one for the late stage (`tcc_ir_opt_run_ssa_stage`).

**Scope:** one function. Its SSA form is freed before the next function starts; between functions only summaries pass, as now. A function
compiled a second time at the end of the file (`gen_late_reopt_functions`) starts from its tokens and builds its own SSA. `-O0` stays without SSA.

---

## 1. Why

- **The layout forces the rebuilds.** A block is a range of indices in `ir->compact_instructions`, and the use-def chains (`IRSSAVregInfo`)
  name instructions by index. `insert_instr_at` in the middle moves everything behind it. So every pass that adds a block works out of SSA.
- **Cost** (`callgrind`, 80 files, `-O2`, share of the whole compile): construction `2.5%`, deconstruction `1.0%`, optimizing in early SSA `16.7%`,
  in the late stage `9.5%`. The rebuilding itself is worth at most `3.5%`; the larger prize is not optimizing twice, and loop passes that see
  SSA. How much of the `9.5%` goes is unknown until step 6: the late stage also runs passes the early one does not (`SM_MAIN` without `SM_EARLY`).

## 2. The design

**While the code is in SSA form a block may stand anywhere.** A pass that needs a block appends it to the array and jumps to it. No
instruction moves, so the chains stay good. `ssa_opt_lay_out_blocks` (`ssa/engine/block_layout.c`) restores an order once, when SSA ends;
code generation needs it: a call finds its arguments by scanning back (`ir/codegen.c`), a frame object lives for a range of indices.

Rules every pass keeps:

1. "Before" means dominance, or a lower index **within one block**. Never a lower index across blocks.
2. An instruction is removed by `ssa_opt_nop_instr`, never by compaction. `tcc_ir_opt_compact_nops` runs only out of SSA.
3. A block appended ends in an explicit jump, return or trap. It never falls through.
4. A path that falls through has no room for a jump at its end. So an edit keeps the block that is fallen into where it is and appends the
   **other** copy (see rotation in 4). Where that is not enough (a preheader above a header that is fallen into), a `NOP` left at the end of the
   block before SSA is built becomes the jump.
5. A copied instruction gets a fresh `orig_index` and its annotations (`tcc_ir_copy_orig_annotations`): the side tables are keyed by it.
6. A block stays a block, with its number, until SSA ends, even when nothing jumps to it any more. A rotated loop's old header is such a
   block: merged with the one above, its phis had no place left (found with a model of step 1 when its tests were written).
7. A function with a computed goto or an `asm goto` is not edited until step 7. Its labels are entries no jump names.

## 3. Step 0: is the order free? (done)

`TCC_SHUFFLE_BLOCKS=<seed>` puts a random third of the blocks at the end before each round of early SSA and lays them out again behind it.
Four seeds, 13,012 test runs each at `-O1`/`-O2`/`-Os`: one pass relied on the order, `ssa:var_to_param_forward`, now fixed.
`test_ssa_block_order*` in `test_qemu.py` keep it so.

**Not covered yet:** functions with a computed goto or an `asm goto`; the passes only the late stage runs; how good the restored layout is.
`ssa:var_forward` still looks for calls between a definition and its use by index. No program failed on it; step 1 settles it.

## 4. The steps

Each step is one or more commits that pass section 5 on their own. A step that does not pay is reverted and written down here.

### Step 1: edit the CFG in SSA form

New `source/opt/ssa/engine/cfg_edit.c`, declared in `ssa_opt.h`:

| Function | Does |
|---|---|
| `ssa_edit_begin(ctx)` | ends the last block with a jump if it falls off the end; from here on the array may grow |
| `ssa_edit_new_block(ctx, after)` | starts a block at the end; `after` is the block it wants to stand behind when SSA ends |
| `ssa_edit_append(ctx, op, dest, src1, src2)` | adds an instruction to the block being built and records its uses |
| `ssa_edit_copy_block(ctx, b, map)` | appends a copy of `b` with fresh names; `map` takes old names to new ones |
| `ssa_edit_redirect(ctx, from, old_to, new_to)` | moves an edge: jump, both ways of a `JUMPIF`, switch entries; drops the phi operands of the old edge |
| `ssa_edit_split_edge(ctx, from, to)` | a block on the edge, with the phi operands moved to it |
| `ssa_edit_preheader(ctx, loop)` | the single block that enters the loop, made when there is none |
| `ssa_edit_repair(ctx, defs, n)` | several definitions of one value: finds or makes the phi each use needs, on demand, walking predecessors |
| `ssa_edit_commit(ctx)` | builds the CFG again, carries the phi lists over by block, invalidates dominators and loop info |

- `ssa_edit_commit` calls `tcc_ir_cfg_build`, which gets the starts of all blocks so that none is merged away: linear, and no second bookkeeping of
  edges. All `cfg_build` calls together are `2.0%` of the compile today, so passes batch their edits: one commit per pass, not per loop.
- A jump to the old end of the array (the function's return) follows the new end.
- Dominators are computed when asked for after a commit, not in it.
- **Checker** (debug builds, after each commit, `TCC_IR_VERIFY`): each phi has one operand per predecessor and no other; each use is dominated
  by its definition; no name has two; the chains equal freshly built ones. `ir/irexec.c` already runs code in SSA form and compares results.
- `ssa_opt_lay_out_blocks` gets its real order: original blocks as they stood, each appended block behind its `after`.

**Done when:** unit tests in `tests/unit/arm/armv8m/` cover each function (loop with two latches, critical edge, switch, unreachable
predecessor); the shuffle covers the late stage too; objects are identical, since no pass uses the module yet.

### Step 2: rotate loops in SSA

New `source/opt/ssa/loop/rotate.c`, to replace `flat/loop/loop_rotate.c` (1,004 lines), `ssa/loop/loop_bottom_test.c` (1,278),
`ssa:loop_header_dup` and `flat/loop/loop_relayout.c` (338). For a loop with header `H`, whose test leaves to `E` or enters the body `B`:

1. `H` stays where it is and becomes the guard: whatever fell into it still does.
2. A copy `H2` is appended, `after` the latch. In it each phi of `H` is replaced by its operand from the latch.
3. The latch jumps to `H2`; `H` loses that predecessor, and its phis with one operand left go.
4. `B` and `E` now have two predecessors. `ssa_edit_repair` joins every value `H` defines that is read outside it.
5. A guard decided by constants folds in the next `ssa:sccp`; the late `ssa:loop_guard_elim` should then find nothing.

**Refused at first:** a header with a call, `asm`, a volatile access or a value defined twice; more than one latch (merge them first, later);
a header above the size limit of the flat pass.

**Where:** after the last round of the early unroller. It and `const_sim` read the unrotated shape, and a layout changed earlier costs the
`memcpy`/`memset` idioms (`+8-16 KB` in single files, measured in Phase 2.2). `reroll` and x86_64's `sum_idiom` run later: check them first.

**The gate is the board, not QEMU.** `loop_rotate` refuses a body that reads through a pointer because it was a loss on the RP2350 although it
executes fewer instructions: `mibench_dijkstra` `+5.1%`, `mibench_stringsearch` `+8.7%`, `bench_memcpy` `+13.7%` cycles. The rotated form
leans on scaled-index addresses, which cost the Cortex-M33 one cycle more. So:

- **2a:** the same loops as today, the refusal kept. Objects must be as good as with the flat passes; those are then deleted.
- **2b:** loops that read through a pointer, admitted only if the board agrees. `443` (`+4.3%`) and `277` (`+2.5%`) wait for this; their loss is
  counted in instructions, so measure their cycles before calling it one.

### Step 3: move invariants out in SSA

New `source/opt/ssa/loop/licm.c` for `ssa:licm`, `ssa:licm_global_load`, `ssa:licm_field_ptr` (`flat/loop/licm.c`, 3,243 lines).

- An operand is invariant when its definition is outside the loop: one look at the chains, no scan of the body.
- The value is appended to the preheader; a load also needs no store in the loop that may alias it, and a guard that runs it anyway or an
  address that cannot fault.
- Keep the register limits of the flat pass, and rerun `ra:parked_split`'s tests: hoisting too much is what cost `mibench_sha` its registers.

### Step 4: counters in SSA

In this order: `iv_strength_reduction` (1,570 lines, with `iv_analysis.c`, 1,472), `loop_guard_elim`, `bounds_iv`, `first_iter_exit`,
`ptr_iv_exit_subst`, `reroll`, `loop_unroll_partial`. Two of them may only need deleting: switched off, `bounds_iv` and `ptr_iv_exit_subst` change
no program of `tests/ir_tests`, and `test_sanitize.py` passes. A counter is a phi in the header with one step: `iv_analysis` becomes a walk of the phis,
and its rules about hidden entries (`tcc_ir_hidden_entry`) go, because the CFG has those edges. x86_64's `sum_idiom` and `vectorize` follow.

### Step 5: unroll without leaving SSA

`ssa:early_unroll` on `ssa_edit_copy_block`: up to seven early rounds become one construction. `swap_blocks` and its undo go. `const_sim`, `sra`,
`dse` and `dead_local_slot_elim`, which run between the levels, must work in SSA first or run once behind the last level.

### Step 6: empty the middle

66 flat passes run between the two constructions (`function_pipeline.c`, `engine/pipeline_table.c`), counted on `2026-12-21`:

| Group | Entries | Goes |
|---|---:|---|
| calls and symbol addresses | 3 | before SSA (`const_call_replace`, `switch_call_replace`); `symaddr_cse` into `ssa:gvn` |
| `propagation` | 12 | into `ssa:fold`, `ssa:vrp` (`known_bits`), `ssa:slot_const`; `global_init` (39 KB, the one that matters) first |
| fusion and addressing | 11 | behind SSA, unchanged; first check which SSA passes read their result |
| memory forwarding | 6 | into `ssa:load_cse` and `ssa:slot_const` |
| dead stores and cleanup | 19 | one dead-store pass in SSA; `byte_store_merge` and other target shapes behind SSA |
| 64-bit shapes and `select` | 15 | behind SSA, unchanged |

About 20 are target fusions that only move behind SSA; about 45 move into it or go. For each: switch it off with `scripts/pass_ablation.py`; one
that costs nothing is deleted, not ported. Six more passes run just before the second construction and three of them are the hard ones: `sra`
(3,309 lines), `sret_nrvo` (2,555), `param_home_fwd`. Moving `sra` ahead of early SSA alone was tried and made code larger (Phase 2.1), because
later passes expose aggregates; it is retried here, when those passes run in SSA.

### Step 7: drop the second construction

`run_early_ssa_stage` hands its `cfg` and `ssa` to `tcc_ir_opt_run_ssa_pipeline`; the two schedules (`SM_EARLY`, `SM_MAIN`) become one. The fallback in
`regalloc_entry.c`, which builds SSA itself, stays for `-O0` with inline `asm` and for debugging. Functions with a computed goto or an
`asm goto` join here, or keep today's path for good if they do not pay.

## 5. What every step must pass

1. **Correct:** `make test-ir` at all levels with `TCC_TEST_FULL=1`, unit, golden, asm, frontend, `make test-selfhost`, the x86_64 gate,
   `diff_olevels.py` over 3,000 seeds; the shuffle with four seeds over `test_qemu.py` and `test_gcc_torture_ir.py`.
2. **Fast code:** instructions executed (QEMU) over every program whose object differs. Steps 2 to 4 also need cycles on the RP2350, through
   `scripts/rig/boards.py run`: the three programs named in step 2, `mibench_sha`, bubble sort, `443` and `277`.
3. **Size:** allocated bytes at `-O1`/`-O2`/`-Os` (`pass_ablation.py --against`); every file that grows by more than 100 B is explained.
4. **Compile time:** instructions over the whole corpus, measured alone. `-O0` unchanged; `-O1` and up may cost more within a step, not at step 7.
5. **Memory:** peak of the native `tcc` on the largest functions of the self-host. SSA lives longer than now, and the device has little; this has
   not been measured yet, so step 1 records the baseline.

## 6. Risks

| Risk | Answer |
|---|---|
| A pass counts on the order of the blocks | the shuffle, extended to the late stage in step 1 |
| Later loop passes miss a loop because its shape changed | steps 2 to 4 replace a whole family each; the flat pass is deleted only when it finds nothing |
| More copies at the end of SSA (a rotated loop has phis at `B` and `E`) | executed instructions and `test_codegen_asm.py`; coalescing in `ssa_deconstruct_coalesce_copies` |
| Fewer instructions but more cycles | the board gate of step 2 |
| Names and operands grow without compaction | `tcc_ir_compact_temps` once before register allocation; peak memory in 5.5 |
| Wrong code the old order was hiding | it happened in every phase so far: one pass at a time, a regression test for each |

## 7. Order and stopping points

Steps 1 and 2a prove or refute the design: if 2a cannot match the flat passes, stop there and keep the flat loop passes. Steps 3 and 4 depend
on 2 only for the shape of the loop; step 5 depends on 1 alone and may come earlier. Step 7 needs all of 2 to 6. The compiler can be delivered after
every step.
