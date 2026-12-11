# source/opt/flat/memory/slot_const_store_fold.c

## `tcc_ir_opt_slot_const_store_fold`

- hash: add33af18b
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Within a basic block, a constant byte/halfword store into a frame word that an earlier constant word store fully set is merged into that store's immediate and turned into a NOP.

**Needs.**
1. The narrow store and the word store are in one straight-line region (no jump target, no branch between).
2. Nothing reads the word between the two stores: no direct slot read, no address-of, no wider read overlapping it.
3. Nothing reads it indirectly between the stores: no read through a pointer, no call, asm, setjmp, block copy.
4. Nothing writes the word between the stores except constant stores tracked by value (non-constant, wider, or pointer stores must end the entry).
5. Both stores address the same frame object at the same offset base (slot identity: local, not param, not llocal, no vreg).
6. The stores are not volatile and the narrow store is aligned inside the word; value bytes (mask, shift) are computed right.
7. The tracked word store still exists unchanged when patched (not rewritten/NOPed by an earlier fold).

**Checked by.**
1. 106-107 (is_jump_target resets), 152-157 and 172 (jumps/returns reset). Relies on is_jump_target being set for every entry.
2. 190-201 (operand scan forgets by overlap, address-of and struct operands forget all), 115-116 volatile check.
3. NOTHING for loads through a pointer (calls, asm, setjmp, block copy: 158-171; stores through pointers: 169-170, 177-184).
4. 190-201 and 180-183 (non-slot STORE forgets all).
5. 59-66 scsf_slot, 131 (off & ~3 lookup).
6. 115-116, 120 (aligned INT32), 129, 134-136.
7. 137-140 (store index kept per entry; the entry is replaced on a new word store, 126).

**Tried.**
- 3. Hit: word store, read through pointer to the slot's address taken earlier, direct byte store: c2.c, c1.c (new report slot-const-fold-ignores-load-through-pointer.md). Pointer reads of an address-taken slot only meet narrow direct STOREs for the byte at offset 0 (other bytes become STORE_INDEXED, which forgets).
- 1. a4.c (loop, goto into the region): same; the narrow-fold lines were not reached there (missed those lines), so only attacked, not guarded.
- 2/4. a3.c f, f2 (call and indexed loads/stores between stores): same.
- 6/7. Not attacked beyond the above.

**Open.**  The jump-target flag completeness (computed goto / asm goto labels) was not attacked; the fold path (133-143) ran only in a3.c and c1/c2, so loop and goto shapes are weak. Unaligned/packed cases and 64-bit stores covering the word were not tried.
- 2026-12-04 (Claude Opus 5.5): body changed (aaef7be667 -> add33af18b) by 28faa531c1: once a local's address is taken, a LOAD / LOAD_INDEXED / LOAD_POSTINC through a vreg pointer forgets every tracked word (Needs 3); 6f4542713b: a `T <-- V [LOAD]` of a non-lvalue V is a move, not a read through a pointer (slot-const-fold-ignores-load-through-pointer, closed).
- 2026-12-04 (Claude Opus 5.5): `slot-const-fold-ignores-load-through-pointer.md` closed: fixed by 28faa531c1 + 6f4542713b; its test bug_slot_const_fold_load_through_ptr.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `scsf_width`

- hash: d501a1e457
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte extent of a scalar btype (1/2/4/8), -1 for struct and anything else.

**Needs.**
1. none beyond the types (the default -1 is the conservative answer: callers forget everything).

**Checked by.**
1. slot_const_store_fold.c:53 default returns -1; callers at 137/237 treat <0 as unknown.

**Tried.**  none (trivial).

**Open.**  nothing.

## `scsf_slot`

- hash: 53d3ed0b85
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True and sets *off when op is a direct own-frame stack slot (not param, llocal, vreg-backed, none).

**Needs.**
1. none beyond the types; "no" is only safe if the caller treats a non-slot operand as possibly aliasing (store through pointer -> forget all).

**Checked by.**
1. lines 61-62 reject every other form; tcc_ir_opt_slot_const_store_fold:199 resets on a non-slot store dest.

**Tried.**  none (trivial); probes a1-a3 ran all 6 lines.

**Open.**  A local operand with vreg>=0 that still names stack memory was not looked for.

## `scsf_nops`

- hash: 75544f19ed
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Number of operand-pool entries an op uses: dest/src1/src2 flags plus the slot-3 operand, except UMAAL.

**Needs.**
1. Must match the real operand count, or an operand is skipped (an address-taken slot or a read of a tracked word missed).

**Checked by.**
1. NOTHING locally; same idiom as sra.c:792, param_copy_alias.c:49, struct_arg_split.c:102 (shared convention, not rechecked per op).

**Tried.**  Probes a1-a3 (no MAC/SLOT3 op seen: line 72 never ran, so the UMAAL exception and slot-3 path are untested).

**Open.**  Ops whose slot operands live beyond these flags (call args, asm) are covered only because the caller forgets everything on them; scsf_addr_taken still relies on this count for them.

## `scsf_forget`

- hash: 8a1f8b11a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Drops every tracked word whose 4 bytes overlap [lo,hi), swap-removing from the array.

**Needs.**
1. Overlap test exact for any lo/hi, negative offsets included.
2. Swap-remove must not skip the element moved into slot k.

**Checked by.**
1. line 80: w.off < hi && w.off+4 > lo, correct for half-open ranges.
2. line 81 does not advance k after the swap, so the moved entry is rechecked.

**Tried.**  a2.c (word, halfword, 64-bit stores around tracked words): same, 6 of 6 lines. (Verifier: a3.c does not run scsf_forget, per the judge.)

**Open.**  nothing.

## `scsf_find`

- hash: 91db51edc6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the tracked word with exactly this offset, else -1.

**Needs.**
1. none beyond the types (entries are unique per offset: the only inserter, line 141-145, reuses a found entry).

**Checked by.**
1. lines 141-145 keep offsets unique; -1 means untracked, which only disables the fold.

**Tried.**  none (trivial).

**Open.**  nothing.

## `scsf_addr_taken`

- hash: 3799ae77ff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  1 when any instruction mentions a direct own-frame slot as a non-lvalue operand (its address is taken), so a vreg may point into the frame.

**Needs.**
1. Every way a local's address enters a vreg appears as a non-lval slot operand.
2. Operand count per op (scsf_nops) covers that operand.
3. A returned 0 means no vreg pointer can read a tracked word.

**Checked by.**
1. line 106 !is_lval && scsf_slot; address-of produces such an operand in the IR (a1/a3: array/struct decay, a2: &s.d all detected, folding still correct).
2. NOTHING beyond scsf_nops.
3. NOTHING beyond 1: a pointer made from a vreg-backed or param slot is not considered.

**Tried.**  a1.c/a3.c (pointer read through byte index of struct and array after folded byte stores), a2.c (&s.d then store through pointer): all same at every level.

**Open.**  Address taken through a slot with vreg>=0 or through ops with slot3 not exercised; no program found.
