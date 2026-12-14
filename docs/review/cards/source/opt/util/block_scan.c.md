# source/opt/util/block_scan.c

## `fn_features_scan`

- hash: 898f215bb6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the OR of feature bits for the ops present in the IR body (setjmp, ijump, asm, switch, calls, jumps, asm goto, a jump target after instruction 0).

**Needs.**
1. Every op that a consumer gates on has its bit.
2. IR_FN_INNER_TARGET covers every instruction control can enter other than by fall-through.

**Checked by.**
1. lines 23-45 cover the listed ops.
2. line 46: is_jump_target for i>0; i==0 excluded (an entry at 0 from a back edge needs a JUMP/IJUMP/asm goto, whose own bits are set; consumers addrof_const_fold test JUMP|IJUMP|SWITCH but not MAY_BRANCH).

**Tried.**  asm goto back to instruction 0 with a param whose address is stored/loaded (out/g1.c): same, no miscompile.

**Open.**  Whether a pass gating only on JUMP|IJUMP|SWITCH|INNER_TARGET (addrof_const_fold) can be wrong for asm goto to index 0 or setjmp re-entry; the one program ran fine.

## `ir_opt_fn_features`

- hash: 1dadaad2c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the cached feature mask for the current opt generation, else rescans.

**Needs.**
1. The cache is not stale: generation advances on every IR mutation.
2. A zero opt_generation never caches.

**Checked by.**
1. pipeline_run.c: pipeline_call sets opt_generation per plain pass, ctx passes rescan (comment there); line 54.
2. line 54 `ir->opt_generation &&`.

**Tried.**  g1.c, g2.c: 6 of 6 lines ran, same (generation discipline of every mutating pass not audited).

**Open.**  Passes that mutate without bumping the generation.

## `ir_opt_mark_block_starts`

- hash: b2e7a221ed
- status: draft
- report: known-bits-ignores-computed-goto-label.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets block_start_seen[t]=gen for 0 and every JUMP/JUMPIF/SWITCH_TABLE/asm goto target in range.

**Needs.**
1. Every entry into a block is marked, including address-taken labels (IJUMP) and the instruction after a branch.
2. Targets in range.

**Checked by.**
1. NOTHING for IJUMP-only labels (is_jump_target not consulted) and for fall-through after a jump; callers (known_bits, const_prop_tmp, symref_const_prop, sra) must cope.
2. lines 133,139,145,148,155.

**Tried.**  No new program: known-bits-ignores-computed-goto-label.md is this missing IJUMP-label condition (known_bits.c:846 calls this function). g1.c 11/24, g2.c 12/24 lines, same. (Verifier: the card named jumpif-invert-ignores-label-address.md here, which is about tcc_ir_opt_jumpif_invert and does not use this function.)

**Open.**  Whether fall-through starts after jumps are handled by each of the four callers.

## `ir_opt_build_block_starts_bitmap`

- hash: 04a18d449a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds a bitmap of block leaders: 0, jump/switch/asm goto targets, and the instruction after JUMP/JUMPIF/asm goto.

**Needs.**
1. Every entry is a leader: address-taken labels (IJUMP), setjmp return points, instruction after SWITCH_TABLE.
2. Indices in range; bitmap size (n+7)/8 with n>=1.

**Checked by.**
1. NOTHING for address-taken labels and setjmp return points (is_jump_target not consulted); after SWITCH_TABLE the next op is only reachable by a target, which is marked.
2. lines 171,185,188,195,173,197; n==0 would write bs[0] of a zero-size alloc (callers do not call with n==0 -- not verified).

**Tried.**  No program can run it: its only caller, tcc_ir_opt_ctx_require_block_starts (engine/ctx.c:104), is reached only from pipeline_ensure_requirements for IR_PASS_REQUIRES_BLOCKS (pipeline_run.c:43), and no pass declares that flag: dead code today. (Verifier: the card put known-bits-ignores-computed-goto-label.md here; that report is about ir_opt_mark_block_starts.)

**Open.**  n==0 caller; users of ctx block_starts.

## `ir_opt_next_non_nop`

- hash: af5007e4c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the first non-NOP at or after start, or -1.

**Needs.**
1. start >= 0.
2. A NOP is never a real instruction.

**Checked by.**
1. callers pass set_idx+1 or i+1.
2. line 209.

**Tried.**  g2.c: 5 of 6 lines, same.

**Open.**  nothing

## `ir_skip_nops_forward`

- hash: 91012233da
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  First non-NOP index at or after start below n, else n; n for start<0.

**Needs.**
1. n is the body length.

**Checked by.**
1. callers pass next_instruction_index.

**Tried.**  g2.c (if-convert diamonds): 5 of 6 lines, same.

**Open.**  nothing

## `ir_opt_flag_consumer`

- hash: f94df90dfe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the single SETIF/SELECT/JUMPIF reading the flags set at set_idx, or -1 if the reader is a jump target or a second reader follows.

**Needs.**
1. The reader is the next non-NOP.
2. The reader is not a jump target.
3. No second flag reader follows.
4. Between set and reader nothing else touches flags or defines the compare's operands (NOPs only).
5. The reader is not the target of a hidden entry (it is_jump_target covers labels incl. address-taken ones).

**Checked by.**
1. line 235.
2. line 239.
3. lines 244-250.
4. by construction: only NOPs skipped.
5. line 239 provided is_jump_target is set for IJUMP labels (other reports show this holds for labels).

**Tried.**  g2.c (constant compares feeding SETIF/JUMPIF, soft-float compares of constants): 13 of 15 lines, same. The comment documents the j && a*0 shape that motivated 3.

**Open.**  Whether a later reader beyond a non-flag op (e.g. ASSIGN between SETIFs) can read the flags: line 247 only looks at the next non-NOP.

## `ir_has_other_jump_to_fast`

- hash: ca131f699b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether another JUMP/JUMPIF besides exclude_idx targets `target`, from a precomputed count.

**Needs.**
1. jt_cnt matches live jumps (callers decrement on NOP).
2. Switch-table, IJUMP and asm goto entries are not counted: caller must exclude them.
3. exclude_idx's own jump targets `target` only once.

**Checked by.**
1. if_convert.c JT_NOP_JUMP.
2. NOTHING here; caller if_convert.c not read.
3. line 264.

**Tried.**  g2.c: 10 of 10 lines, same.

**Open.**  Whether if_convert counts switch/asm goto/IJUMP entries in jt_cnt.

## `ir_opt_reach_mark`

- hash: 182fb10a50
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks idx reachable and queues it if in range and unseen.

**Needs.**
1. worklist has room for n entries.
2. idx in range.

**Checked by.**
1. each index queued once via bits; capacity n.
2. line 272.

**Tried.**  g1.c, g2.c: 5 of 5 lines, same.

**Open.**  nothing

## `ir_opt_reach_push`

- hash: 557e10324b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes idx on the list if in range and unseen.

**Needs.**
1. list capacity n.
2. range.

**Checked by.**
1. seen[] guards duplicates.
2. line 281.

**Tried.**  g1.c, g2.c: 5 of 5 lines, same.

**Open.**  nothing

## `ir_opt_nop_body`

- hash: e133aefb0f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  NOPs the first n instructions and clears is_jump_target.

**Needs.**
1. No operand/pool state needs freeing.
2. The caller proves the body has no observable effect.

**Checked by.**
1. NOPs leave pool entries unused.
2. callers' own conditions (not audited).

**Tried.**  g2.c (spin: self recursion; die: noreturn body): 5 of 5 lines, same.

**Open.**  Callers' effect checks (noreturn_collapse, uninit_ub, etc.) not read.

## `ir_opt_set_self_jump0`

- hash: f13ccdf54e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Turns instruction 0 into an infinite self-jump (target -1).

**Needs.**
1. Instruction 0 is NOP/overwritable.
2. imm -1 is resolved as a self target by codegen.

**Checked by.**
1. caller does ir_opt_nop_body first.
2. not checked here; resolution of -1 in codegen not read.

**Tried.**  g2.c: 8 of 8 lines, same.

**Open.**  How -1 is resolved; tcc_ir_set_dest ignores a non-has_dest op, JUMP has dest.

## `ir_opt_reset_body_regs`

- hash: 0372262756
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears dirty-register masks and live-reg sets and marks the function a leaf.

**Needs.**
1. The body has no calls or register uses left.
2. live_regs array size matches.

**Checked by.**
1. callers collapse the body first.
2. line 311.

**Tried.**  g2.c: 8 of 8 lines, same.

**Open.**  leaffunc=1 only valid if the body has no calls: callers trap_only_body_suppress was not checked for remaining calls.

## `ir_opt_build_merge_bitmap`

- hash: a8b91b78aa
- status: draft
- report: add-reassoc-across-computed-goto-join.md, const-prop-tmp-ignores-computed-goto-label.md, known-bits-ignores-computed-goto-label.md, sl-forward-computed-goto-label.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns a bitmap marking each instruction that is a merge point: a back-edge jump/asm-goto target, or one with more than one counted predecessor (jump, switch entry, asm-goto label, fall-through).

**Needs.**
1. Every jump/JUMPIF target is counted as a predecessor, and a backward one is marked at once.
2. Every switch-table entry and the default are counted.
3. Every asm-goto label is counted, and the asm's fall-through too.
4. Fall-through is counted from every op that can fall through, and not from JUMP, returns or SWITCH_TABLE.
5. Every entry through `goto *p` (IJUMP to a label whose address is taken) is counted.
6. Allocation sizes and bit indices are in range (n bytes/8, target < n).
7. Redefined-between class: not applicable, the function joins no instructions.

**Checked by.**
1. 71-76
2. 85-92
3. 98-104 (fall-through by 107)
4. 107-108
5. NOTHING (no IJUMP or label-address handling; the four open reports name it)
6. 63, 72, 88, 91, 99 (target >= 0 is the loop condition)
7. n/a

**Tried.**
5. Reported, not retried (out/a1-a4 do not use it).
2. out/a1.c, a2.c: dense switch with fallthrough, goto out of a case, switch inside a loop, facts consumed after the join: same.
3. out/a3.c forward asm goto and a4.c backward asm goto (stated output): same.
4. Fall-through over NOP padding: not tried separately.

**Open.**  The switch-table lines 81-92 ran in out/a1.c and a2.c (verifier's rerun of the judge: only 98-103 not run there); they did not run in a3/a4. Line 103 ran only in a4 as a negative of 76. The IJUMP gap is known and covered by the reports. Does a SETJMP/NL_SETJMP re-entry or an exception-like entry need counting? Not examined.
