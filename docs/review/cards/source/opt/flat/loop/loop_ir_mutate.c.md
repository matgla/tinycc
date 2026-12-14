# source/opt/flat/loop/loop_ir_mutate.c

## `insert_instr_at`

- hash: 5259e699fb
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Opens a slot at `pos` in `compact_instructions`, shifts the tail up by one, adds 1 to every JUMP/JUMPIF target >= pos, every switch-table target >= pos, label positions and frame/exec scope ends (via tcc_ir_frame_scope_insert), and fills the slot with a fresh instruction (new orig_index, is_jump_target 0, 3 pool operands); returns pos (-1 only when the pool cannot grow, before anything is changed).

**Needs.**
1. The instruction array has room for one more entry (grows once by doubling; size > 0).
2. The operand pool has room for 3 more operands, and the failure return happens before any mutation.
3. Every branch target (JUMP, JUMPIF) that pointed at or past pos is renumbered; none that pointed below pos is.
4. Every switch-table target (default and entries) is renumbered the same way.
5. Other absolute-index holders follow the shift: labels (`&&label`, asm goto), frame-object scope ends, exec scopes.
6. The slot's old content (a duplicate of the instruction now at pos+1) is not retargeted twice and is fully overwritten (op, orig_index, is_jump_target, no_unroll, line_num, operands).
7. The new orig_index lies inside every orig-index-keyed side table that is already allocated.
8. The shifted instructions keep their is_jump_target flag (they stay the landing of the retargeted edges); the new slot is never a branch target.
9. Index-holding state outside the IR that a caller keeps (loop records, switch_heads, self_exp, caller's cached CFG/DU) is the caller's to fix.

**Checked by.**
1. line 27-32 (n + 1 >= size; one doubling suffices when size > 0; unit tests that leave size 0 set it by hand).
2. lines 34-43 (tcc_ir_pool_ensure; return -1 precedes line 45; pool_ensure never fails, it exits on OOM, so -1 is dead).
3. lines 51-66 (loop over all slots except pos, `target >= pos` -> target + 1; pos itself is the stale duplicate).
4. lines 67-77 (default and every entry; the `targets` NULL case is safe only because num_entries is then 0).
5. line 78 tcc_ir_frame_scope_insert (frame.c:395: label_pos, frame_objs; irexec.c:2944 exec scopes).
6. lines 80-89 set every field of the slot; the duplicate is skipped at line 53.
7. line 83 tcc_ir_fresh_orig_index bumps max_orig_index; side tables are read bound by their own *_len (tccir.h: barrel_shifts_len etc.), so a larger index reads as 0, not out of bounds.
8. lines 45-47 copy the whole record, line 84 clears the flag of the new slot only; no edge can reach the new slot because target == pos was moved to pos+1 (line 60).
9. NOTHING in this function; callers: load_cse.c:123/262, global_addr_hoist.c:905, sret_nrvo.c:403 call tcc_ir_keep_label_ahead; sdiv_pow2.c:130-135 appends instead of inserting before; decrement_carry.c:332-352 repoints by hand; global_base_share.c:156 skips jump targets; stackoff_addr_cse and global_addr_hoist:436,1423 insert at entry, where a back edge skipping the ASSIGN is intended.

**Tried.**
- 9 (stale ir->switch_heads after tail_recursion's tre_insert, which runs before switch_head): out/a1.c-a3.c, switch with `return k + f(...)` arms, -O2: same. Reasoned: switch_head re-checks the shape (JUMP at b -> d, uncond before d, no outside edge into the dispatch), and a region that passes that check is a valid permutation for any e, so stale indices skip a switch or still permute correctly (a4.c "missed").
- 3/4/5 with switch in a loop, inserts before a switch table: out/b4.c same (35 of 41 lines ran, including the switch-table lines).
- 3 with a join before the insert position and global stores (global_base_share): out/b1.c same.
- 3 on loops with early exit and a counter used after the loop (decrement_carry, 3 inserts): out/b2.c, b3.c same.
- 1 (array growth): out/d0.c-d2.c, 20..200 divisions by powers of two (sdiv_pow2 appends 3-5 instructions each, more than the n/8+16 headroom of tcc_ir_settle): same, realloc lines 29-31 ran. out/c0-c3.c (global addr hoist, big functions) same, but did not reach the realloc.

**Open.**
- Switch-table lines 69-75 ran only through b4; no program tried a table whose `default_target` or an entry is exactly pos with an asm-goto label also at pos.
- asm goto / `&&label` / IJUMP at pos were not tried (the judge cannot compare on the host for ARM asm).
- Not a bug, an observation: stackoff_addr_cse.c:375 and global_addr_hoist.c:436 test `insert_instr_at(...) == 0` for success, but the function returns pos; from the second class on pos is 1, 2, ... so a successful insert counts as failure: `pos` is not advanced (all later ASSIGNs go in at index 1, order among them irrelevant) and `changes` not incremented for them (the rewrites already counted). No wrong code, but the change count and an advancing `pos` are lost.
- The slot `line_num = 0` drops debug line info for inserted instructions (not a correctness matter for code).
- Callers' loop/CFG caches after insert were not examined (the other 25 call sites), only the ones named above.

## `write_instr_at_nop`

- hash: fb459fbb55
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Overwrites the NOP slot at pos with op, a fresh orig_index, is_jump_target=0, and appends only the operands the op uses to the pool.

**Needs.**
1. The slot at pos is NOP and nothing else relies on it being a jump target (is_jump_target is cleared).
2. dest/src1/src2 are valid for the op; irop_config[op] says how many are pooled.
3. Orig-index side tables (barrel_shifts etc.) are not wanted for the new instruction, or the caller copies them.
4. line_num of the slot is correct for the new instruction (it is not written).
5. op is not one whose layout needs more than 3 pool entries (SELECT, see write_select_at_nop).

**Checked by.**
1. NOTHING in this function; callers (switch_to_data.c: jump_slot, which is the old switch JUMP slot, NOPed just before) are not shown to be label targets.
2. callers; irop_config bounds the pooling.
3. tcc_ir_fresh_orig_index; loop_rotate calls tcc_ir_copy_orig_annotations.
4. NOTHING (inherits old occupant's line_num, debug info only).
5. callers.

**Tried.**  1: read the switch_to_data caller; the slot is the switch dispatch JUMP, whose jump-target status would come from a label on the switch head. 4: only line info affected. o1.c (verifier: accumulate loops eliminated to a SELECT, a `i < (len >> 2)` loop, an 8-trip unrolled loop with `a[i] << 2`, a 6-case switch, tail-recursive gcd/sum): 14/14 lines, same at every level.

**Open.**  Whether a jump_slot can carry is_jump_target=1 that a still-live jump relies on. No program written.

## `orig_table_grow`

- hash: 62031d10f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns tab grown (zero-filled tail) so index idx is valid, updating *len.

**Needs.**
1. *len is the real allocated element count of tab.
2. idx >= 0 and idx+1 and 2*len do not overflow int.
3. tcc_realloc does not return NULL (it aborts on failure).

**Checked by.**
1. NOTHING here; the caller reads the same len field it was allocated with.
2. idx is bounded by TCC_IR_ORIG_INDEX_MAX via tcc_ir_fresh_orig_index; to>=0 checked by the caller.
3. tcc_realloc is the fatal-on-failure allocator.

**Tried.**  Read; o1.c (verifier, see write_instr_at_nop) ran 7 of 8 lines (the grow path, not the early return 123), same.

**Open.**  Whether other places allocate these tables with a length different from *len.

## `tcc_ir_copy_orig_annotations`

- hash: 5613a410c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Copies the barrel_shifts, shift64_dead_half, zero_half64 and bfi_params entries of orig index from to orig index to, growing the tables.

**Needs.**
1. All four side tables keyed by orig_index are copied (no other keyed table exists).
2. A copied annotation is still valid for the clone (same operands/op).
3. An existing nonzero annotation at `to` is not left stale when from has none.
4. The tables' elements are 1 byte (bfi_params uint16_t).

**Checked by.**
1. NOTHING (list is by comment; other tables not enumerated here).
2. caller (loop_rotate.c clones the header CMP).
3. NOTHING; `to` is fresh so its entry is zero (from write_instr_at_nop).
4. sizeof arguments in lines 142-157.

**Tried.**  Read. Fresh index makes 3 moot for the current caller. o1.c (verifier) ran 8 of 15 lines: the barrel_shifts copy; the shift64_dead_half, zero_half64 and bfi_params copies (147-158) did not run. Same at every level.

**Open.**  Other orig_index keyed tables (not looked for); only one caller seen.

## `write_select_at_nop`

- hash: 479ce5d33e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Writes SELECT dest = cond ? then : else into a NOP slot with four pool entries.

**Needs.**
1. Slot is NOP and not a needed jump target (is_jump_target cleared).
2. A CMP setting the flags for cond_tok directly precedes it with no flag write between.
3. cond_tok is a token the backend maps to an ARM condition.
4. line_num correct.

**Checked by.**
1. NOTHING here.
2. NOTHING here; caller loop_eliminate.c replaces the guard JUMPIF, which follows the CMP, so the CMP is adjacent.
3. caller passes TOK_GT.
4. NOTHING.

**Tried.**  o1.c (verifier: acc/acc2, `s += 3` / `s++` loops with n = 0, positive, negative): 12/12 lines, same at every level.

**Open.**  Whether the guard JUMPIF slot may be a jump target.
