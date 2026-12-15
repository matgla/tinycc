# source/opt/ssa/dce/dead_phi_cycles.c

## `dce_dead_phi_cycles`

- hash: 1d26749fbf
- status: draft
- report: none
- by: claude-sonnet-5-5 and claude-opus-5-5 (second reading), 2026-12-03
- kind: rewrites

**Says.**  Removes SSA phis whose TEMP dest no instruction or live phi reads (also copy cycles of ASSIGNs and phis), then recounts uses and runs dce_temp_worklist.

**Needs.**
1. Every instruction that reads a TEMP vreg marks it live: src1, src2, the accumulator of every MAC op, the dest wherever it is an address (STORE*, ASM_OUTPUT, BLOCK_COPY).
2. An ASSIGN to a TEMP dest reads its src1 only when the dest is live: the dest of an ASSIGN is never an address.
3. A phi or ASSIGN with a live dest keeps all its TEMP operands live (fixed point).
4. A phi outside every loop whose dest is graph-dead has no reader left.
5. A phi in a loop is removed only if a direct scan finds dest and operands unread; the region test must contain every block of every cycle, irreducible ones too.
6. A TEMP at or above vinfo_cap (made by a pass without growing vinfo) is no ASSIGN or phi dest: such a dest counts as dead (170, 187) and its sources would not be marked.
7. After a removal, use counts and phi-use lists are rebuilt before dce_temp_worklist.

**Checked by.**
1. 148-156. The gaps: line 152 takes MLA only; the other MAC ops (FMA, SMLA*, UMAAL) are made after SSA (`opt/ra/*_fusion.c`), MLA itself in gens_fusion.c. ASM_OUTPUT
   with a TEMP address (`T1***DEREF*** <--`) is not in line 154, but the operand's address is also the src1 of an ASM_INPUT, which marks it. BLOCK_COPY is made only by
   block_copy_init.c:299 on a frame slot.
2. NOTHING here. No ASSIGN with a TEMP address as its dest in the IR of 1685 c-torture files after ssa:sccp at -O2 (only ASM_OUTPUT has one).
3. 159-200.
4. Follows from 1-3.
5. 20-41: every cycle contains edges that go back in the layout, and the spans [header, latch] of those edges together cover it from its first block to its last, so no block of a cycle is
   missed. (The first reading had this as unguarded.) `goto *p` and `asm goto` edges are in the CFG.
6. NOTHING here. The passes that allocate temps without growing vinfo (deref_indexed, addr_reassoc, copy_fwd) define them by LOAD_INDEXED, ADD and shifts, whose sources lines 148-151 mark in any case.
7. 246-262.

**Tried.**
- 4, 5, removal code: out/s2_phi.c runs 225, 231, 235-236 and 245-263 (dead webs outside loops, irreducible loop, loop laid out before its test): same. The removal also ran for 123 of 4058 corpus files.
- 1, asm output through a phi of pointers, outside and in a loop: out/s2_asmout.c: same.
- 1, struct copy, memset, VLA, switch, indirect call, 64-bit phi: out/s2_copy.c: same.
- 1, 3: swaps, fib cycles, calls (a1-a3, b1, b2, d1, d2): same. 2: volatile reads (c1.c, c2.c): a dropped read is not visible in the output.

**Open.**  Nothing known. Items 2 and 6 hold by what the other passes do, not by a test here.

## `ssa_dce_block_in_backedge_region`

- hash: af0b160be6
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if `block` falls within the instruction index range `[header->start_idx, latch->start_idx]` of any loop backedge `(pred -> h)` in `cfg`, or 0 otherwise.

**Needs.**
1. `cfg` is non-NULL and `0 <= block < cfg->num_blocks`.
2. Backedges are conservatively covered by `latch->start_idx >= header->start_idx` (or `pred == h`).
3. A block falling within `[header->start_idx, latch->start_idx]` in IR order is treated as part of the backedge region (overapproximation is sound because returning 1 keeps the phi only if unread).

**Checked by.**
1. L22 (`if (!cfg || block < 0 || block >= cfg->num_blocks) return 0;`).
2. L33 (`if (pred != h && latch->start_idx < header->start_idx) continue;`).
3. L35–37 (`bb->start_idx >= header->start_idx && bb->start_idx <= latch->start_idx`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  Hidden CFG entries (`&&label`, `asm goto`) do not appear in `header->preds`; if a backedge goes through `IJUMP` whose target is not in `preds`, `ssa_dce_block_in_backedge_region` could return 0 for that cycle.

## `ssa_dce_vreg_unread`

- hash: 55c4f48174
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Directly scans all compact instructions and all other phi nodes in `ctx` and returns 1 if `v` has no remaining read (or, when `reject_redef` or STORE-class dest, no remaining def).

**Needs.**
1. Every instruction operand that reads `v` is exposed via `has_src1`, `has_src2`, or `TCCIR_OP_MLA` accum.
2. Auxiliary/pool-only operand slots (such as `FUNCPARAMVAL` deferred args, `SWITCH_TABLE`, `IJUMP`, or `INLINE_ASM` operands) do not read `v` unless `has_src1`/`has_src2` visits them.
3. No `STORE`/`STORE_INDEXED`/`STORE_POSTINC` (or redef when `reject_redef`) writes `v`.
4. No other phi node in `ctx->ssa->block_phis` uses `v` as an operand.

**Checked by.**
1. L53–61 (`has_src1`, `has_src2`, `TCCIR_OP_MLA` accum).
2. NOTHING explicit for `FUNCPARAMVAL` / `INLINE_ASM` if not encoded as `src1`/`src2` (relies on `tcc_ir_op_src1_vreg`/`src2_vreg` or non-backedge-deadness).
3. L62–66 (`has_dest` + `reject_redef || STORE*`).
4. L70–78 (`block_phis` scan skipping `self`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  Other `tcc_ir_op_is_mac` ops (if any exist besides `TCCIR_OP_MLA`) are not checked at L59 (`q->op == TCCIR_OP_MLA` only); `FUNCPARAMVAL`/pool-only operands rely on `irop_config` `has_src1`/`has_src2`.

## `ssa_dce_phi_dest_unread`

- hash: 64eea9fc01
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if `self->dest_vreg` has no remaining instruction uses/defs and no other phi uses (`reject_redef = 1`).

**Needs.**
1. `ctx` and `self` are valid, and `ssa_dce_vreg_unread` accurately checks all uses and redefs of `self->dest_vreg`.

**Checked by.**
1. L84 (`ssa_dce_vreg_unread(ctx, self, self->dest_vreg, 1)`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `ssa_dce_phi_operands_unread`

- hash: 2594446269
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if every distinct non-self operand vreg of `self` has no remaining uses outside `self` (`reject_redef = 0`).

**Needs.**
1. `self` is a valid phi node and `ov < 0 || ov == self->dest_vreg` operands do not glue external live ranges.
2. Each distinct `ov` is checked via `ssa_dce_vreg_unread(ctx, self, ov, 0)`.

**Checked by.**
1. L92 (`if (ov < 0 || ov == self->dest_vreg) continue;`).
2. L94–101 (dedup loop + `ssa_dce_vreg_unread`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing
