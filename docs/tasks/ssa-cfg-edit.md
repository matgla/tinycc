# ssa-cfg-edit: edit the control flow in SSA form

**Status:** open · **Fix complexity:** L · **Depends on:** none · **Board:** no
**Plan:** [step 1](../plans/opt_single_ssa.md)
**Hidden tests:** 7 files, sha256 87f24acaa7cfffd5

## Goal

A pass can add, copy and re-link blocks while the function is in SSA form, and nothing that exists moves: no instruction, no block number.
Every later step is written on this. No pass uses it yet, so the generated code does not change.

## Interface

`source/opt/ssa/engine/cfg_edit.c`, declared in `source/opt/ssa/include/ssa_opt.h`:

```c
void ssa_edit_begin(IRSSAOptCtx *ctx);
int  ssa_edit_new_block(IRSSAOptCtx *ctx, int after);                 /* its number: the next free one */
int  ssa_edit_append(IRSSAOptCtx *ctx, TccIrOp op, IROperand dest, IROperand src1, IROperand src2);  /* its index */
int  ssa_edit_jump(IRSSAOptCtx *ctx, int to);
int  ssa_edit_copy_block(IRSSAOptCtx *ctx, int b, int after, int32_t *map, int map_n);
int  ssa_edit_redirect(IRSSAOptCtx *ctx, int from, int old_to, int new_to);   /* 1 done, 0 refused */
int  ssa_edit_split_edge(IRSSAOptCtx *ctx, int from, int to);                 /* the new block, -1 refused */
int  ssa_edit_preheader(IRSSAOptCtx *ctx, int header);
void ssa_edit_commit(IRSSAOptCtx *ctx);
void ssa_edit_repair(IRSSAOptCtx *ctx, const int32_t *defs, int n);
int  ssa_edit_check(IRSSAOptCtx *ctx);                                        /* the number of faults */
```

- **Numbers.** New blocks get `cfg->num_blocks`, `+1`, ... Numbers hold after the commit too: `commit` keeps every block a block, even one that
  nothing jumps to any more, because its phis live there. (`tcc_ir_cfg_build` merges such a block with the one above, so it has to be told
  where blocks start.) The instructions of a new block are at the end of the array, in the order they were appended.
- **`append`, `jump`** add to the block made last. `to` may be a block that is made later in the same edit. `to` has no phis, or the block comes
  from `copy_block` or `split_edge`: only those know the values the phis need.
- **`copy_block`**: every `TEMP` the block defines gets a new name, written to `map` (indexed by position, `-1` for "as it is"); a name that
  `map` holds already is replaced, so a caller gives the values that stand for the phis of `b`. Phis are not copied. Each copy has an
  `orig_index` of its own. The copy goes on to the same successors, whose phis get an operand for it. A block that ends in `JUMPIF` becomes
  two: the copy, and the next number with the jump to where the original falls through.
- **`redirect`** moves the edge in the `JUMP`, `JUMPIF` or every matching entry of the switch, the default included, and drops the phi operands
  `old_to` had for `from`. An edge that falls through moves only if `from` ends in a `NOP`: the `NOP` becomes the jump. Else, and
  if there is no such edge, it returns 0 and changes nothing.
- **`split_edge`**: a block with one jump on the edge; the phi operands of `to` are kept, now for the new block. Same refusals.
- **`preheader`** returns the only block that enters the loop when it leads nowhere else, or makes one: values that differ between the ways in
  meet in phis there.
- **`commit`** ends the edit: CFG, phi lists, `ssa->cfg`, `ssa->next_ssa_vreg` and the chains are right again, the arrays grow as they need to.
- **`repair`** (after a commit): `defs[0]` is a name in use, the others are further definitions of the same value. Each read of
  `defs[0]` gets the definition that reaches it, through new phis where several do and only there. The read that a definition is made from keeps its own.
- **`check`**: one phi operand for each predecessor and no other, one definition per name, definitions dominate their reads, chains equal to
  freshly built ones. Runs after each commit under `TCC_IR_VERIFY`.

## Steps

1. `cfg_edit.c` with unit tests, added to `UT11_MODULE_SRCS` in `tests/unit/arm/armv8m/Makefile` and to the unity groups.
2. `tcc_ir_ssa_prepare` leaves a `NOP` at the end of each block that falls into a block with several predecessors, so that `redirect` never has to refuse a loop
   header's entry. `ssa_opt_lay_out_blocks` and the next `compact_nops` remove what was not used.
3. `ssa_opt_lay_out_blocks` gets its real order: the old blocks as they stood, each new one behind its `after`.
4. The shuffle runs before the late stage too (`tcc_ir_opt_run_ssa_stage`), and leaves `shuffle_blocks` in the dump once per SSA form.
5. Look at what `ssa:var_forward` finds by index between a definition and its use; make it ask for dominance.
6. Record the peak memory of the native `tcc` on the largest functions of the self-host: the baseline of gate 5.

## Done when

- The unit tests cover each function: two latches, a critical edge, a switch, an unreachable predecessor, more blocks than the arrays had room for.
- With `TCC_SHUFFLE_BLOCKS` set, `shuffle_blocks` is dumped as often as `ssa_rename`; the shuffle passes with four seeds.
- Objects of the corpus are identical at every level without it.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `loop_shapes_*.c` at every level, `test_ssa_block_order*`, `test_ssa_ratchet.py`.
- `test_ssa_opt_*.c` (`make -C tests/unit/arm/armv8m run-ssaopt`) for the fixtures: `ssa_build.h`. New: `test_ssa_cfg_edit.c`.

## Hidden tests

- A unit test of the interface above. It checks the SSA form with a checker of its own and runs the function before and after each edit.
- The shuffle in the late stage; programs made of loops.

## Not in this task

- Any pass that uses it. Functions with a computed goto or an `asm goto` (`begin` is not called for them).
