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

- hash: 5cf02bea58
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Allocates and returns an `n`-bit bitmap whose bit `j` is set when instruction `j` has more than one incoming edge, is a backward branch target, or is a label in a function with `&&label`.

**Needs.**
1. `ir != NULL` and `n == ir->next_instruction_index` (valid `compact_instructions[0..n)`).
2. Every `JUMP`/`JUMPIF` edge (including self-jumps `i == target` and backward jumps `i > target`) is counted in `pred_count` and backward/self targets set `is_merge`.
3. Every `SWITCH_TABLE` edge (`targets[j]` and `default_target`) is counted in `pred_count` and any backward/self target (`i >= target`) sets `is_merge`.
4. Every `INLINE_ASM` (`asm goto`) target edge is counted in `pred_count` and any backward/self target (`i >= target`) sets `is_merge`.
5. Every fall-through edge `i -> i + 1` from an instruction that can fall through is counted in `pred_count`, and non-local re-entries (`SETJMP`/`NL_SETJMP` fall-through after `longjmp`) or function entry at `0` do not undercount `pred_count`.
6. Every computed-goto target (`&&label`) has `ir->func_has_label_addr` set and `ir->label_pos` accurate.

**Checked by.**
1. Callers: `source/opt/flat/scalar/add_reassoc.c:42,48`, `source/opt/ssa/cfg/branch.c:1736,1740,1840,1843`, `source/opt/engine/ctx.c:98`.
2. Lines 69-78 check `JUMP`/`JUMPIF` and `i > target` (self-jump `i == target` omits `>=`: NOTHING for `i == target`).
3. Lines 79-94 count `SWITCH_TABLE` `targets[j]` and `default_target`, but NEVER check `i >= target` for backward `SWITCH_TABLE` jumps (NOTHING).
4. Lines 95-105 check `tcc_ir_asm_goto_target` and `i >= target`.
5. Lines 107-111 count `pred_count[i + 1]++` for all ops except `JUMP`, `RETURNVALUE`, `RETURNVOID`, `SWITCH_TABLE` (conservative for `IJUMP`/`LONGJMP`). `pred_count[0]` omits function entry (`0` starts at `0`, NOTHING), and `SETJMP`/`NL_SETJMP` re-entry at `i + 1` is not marked (NOTHING; `branch.c` callers stop on `SETJMP` via `ir_opt_is_pure_fallthrough_instruction`, `add_reassoc.c:188` checks `FUNCCALLVAL`/`FUNCCALLVOID` only).
6. Lines 120-128 mark all `ir->label_pos[IR_LABEL_WORDS * k + 1]` when `ir->func_has_label_addr`; `primary.c:2030` sets `func_has_label_addr`.

**Tried.**
- `t03_merge_switch_backedge.c`, `t06_merge_asm_goto_cgoto.c`, `t13_merge_switch_backward.c`, `t18_sw_table_merge_reassoc.c`: `same` (all 41 lines of `ir_opt_build_merge_bitmap` ran in `t06`); in `t18`, `switch_head` left `SWITCH_TABLE` jumping backwards (`i > target`), but `add_reassoc.c:112` stopped at `prev_op == JUMP` before reaching the backward target, and `branch.c` scans forward from `JUMPIF` fall-through (`pred_count >= 2`).

**Open.**  Nothing; backward `SWITCH_TABLE` targets lack `i >= target` in `ir_opt_build_merge_bitmap` (latent unless a caller skips `prev_op == JUMP` checks, e.g. `add_reassoc` past a `SWITCH_TABLE` right before a backward-targeted case).
