# source/opt/flat/memory/global_deref_cse.c

## `gdcse_apply`

- hash: 8492e9bcef
- status: draft
- report: gdcse-computed-goto-label.md, bitfield64-deref-shift-high-half.md
- by: MiniMax-M4, 2026-12-03
- kind: rewrites

**Says.**  It materialises one entry of the global deref-operand table: it inserts `Tv <- <read>` (an ASSIGN) right
before the entry's first use and rewrites every recorded use to that new temp vreg, and returns 1 when it did, 0 when it
declined (the first use is a jump target, or no temp could be allocated).

**Needs.**
1. Nothing between the first use and the last use writes memory that the read global's object aliases, so one read serves every use.
2. The instruction of the first use is reached only by falling into it — no branch, switch entry, label or computed jump
   lands on it — so the inserted ASSIGN runs on every path that reaches a rewritten use.
3. No path reaches a later rewritten use without passing the inserted ASSIGN: the region between the first and the last use
   has no entry point in it.
4. The temp operand stands for the read in every consumer: same btype, same signedness, and for an INT64 read a temp the
   register allocator gives a register pair.
5. The read is not volatile and is not otherwise required to happen once per use.
6. The inserted ASSIGN carries every operand its op reads (dest and src1, no src2).
7. After the insert every recorded use index is exactly one higher, and the still-pending entries' indices are shifted for
   every index at or after the insert position.
8. The inserted ASSIGN is not a jump target and does not disturb jump targets, switch tables, labels or frame scopes.
9. The new temp vreg is fresh and its live interval starts empty.
10. Exactly the recorded uses are rewritten: a read the table dropped (16 uses, 16 entries) stays a direct read.

**Checked by.**
1. global_deref_cse.c:122-156 (gdcse_clobbers) with the flush at global_deref_cse.c:303-307.
2. NOTHING — global_deref_cse.c:218 tests `is_jump_target`, which a label that only `goto *p` reaches never has
   (frontend/gen/stmt/block.c:1542-1547 marks only asm-goto labels; compact_nops.c:181-205 re-derives the flags from JUMP and
   JUMPIF targets and switch tables). Report gdcse-computed-goto-label.md, program out/t1.c.
3. NOTHING — the scan's region end at global_deref_cse.c:293 tests the same flag. Report gdcse-computed-goto-label.md,
   program out/t5.c.
4. global_deref_cse.c:227-228 for btype and signedness; regalloc_entry.c:3088-3148 sets the 64-bit interval flag from the
   dest btype.
5. global_deref_cse.c:115-116.
6. ir/gen/config.c:57 (`[TCCIR_OP_ASSIGN] = {1,1,0}`) with the two pool adds at global_deref_cse.c:232-233.
7. ir_insert.c:25-28 (exactly one instruction at before_idx), global_deref_cse.c:239 (+1), global_deref_cse.c:262-265
   (pending entries).
8. ir_insert.c:30-55 for jump targets, switch tables and frame scopes; labels resolve by orig_index, frame.c:327-336.
9. vreg.c:118-131 and vreg.c:83-93.
10. global_deref_cse.c:191-195 and global_deref_cse.c:198-199.

**Tried.**
- out/t4.c — two globals read twice each, interleaved, plus one instruction that reads both in src1 and src2: "same", 20 of 23 lines.
- out/t9.c — two INT64 reads of one global and two INT64 bit-field reads: "same", 19 of 23 lines.
- out/t2.c, out/t7.c, out/t8.c — a computed goto, a switch table and an asm goto whose label is the first use: "missed",
  the pass declined at line 219 in all three (in t2 the first read is the JUMP target of the `if`; switch and asm-goto
  targets are marked).
- out/probe4.c — 14 write forms (global RMW, ++/--, 64-bit, float, struct copy, union, _Bool, bit-field, packed, complex,
  store through a pointer, inline asm): every write to a global is STORE or STORE_INDEXED, both named in gdcse_clobbers.
- TCC_DISABLE_PASS=global_deref_cse turns out/t1.c from "hit" into the right output, so the fault is in this pass.
- Narrow global reads: INT8 and INT16 reads leave the frontend as LOAD, not as deref operands, so the INT8/INT16 branch of
  gdcse_is_global_read never ran.

**Open.**
- Condition 5 was read, not attacked: two reads of a volatile global that must both happen cannot be told apart in the harness.
- Condition 8: the inserted ASSIGN carries orig_index 0 (global_deref_cse.c:230), so a label anchored at orig_index 0 would
  resolve to it; not attacked.
- A pass that runs after global_deref_cse and creates a new branch to the first-use instruction would skip the inserted
  ASSIGN; not looked for.
- gdcse_clobbers has no catch-all for an op with a non-local lvalue dest (deref_operand_cse.c:168-173 has one); the
  frontend's output has no such op today.
- The INT8 and INT16 btypes of gdcse_is_global_read were not exercised.
- gdcse_record, gdcse_flush and the scan loop were read only as far as the conditions above need.
- out/t3.c is a "hit" whose fault is not in this pass (a 64-bit deref-operand shift pair emitted in 32 bits); it is the
  second report.

## `gdcse_is_global_read`

- hash: ff4b057707
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Accepts a non-volatile integer lvalue SYMREF (not local, not complex) and returns its symref.

**Needs.**  1. SYMREF, lvalue, not stack local.
2. Integer btype only (no float, no struct).
3. Not complex.
4. Symref resolves to a Sym.
5. Not volatile, by Sym type or by the access mark.

**Checked by.**  1. line 96.
2. lines 104-106.
3. line 107.
4. line 110.
5. line 115 (func_has_volatile_access gate inside tcc_ir_access_is_volatile).

**Tried.**  p4.c: volatile int, volatile array element, volatile struct member, double, float, _Complex float: same. p3.c: narrow, 64-bit and bitfield reads: same.

**Open.**  Lines 105-108 were not reached by any program (INT64 or float never failing the first test?), so the INT64/FLOAT split is exercised only by results. Weak/TLS symbols not tried.

## `gdcse_clobbers`

- hash: 6bdfb66c11
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for an instruction that may write memory a global read aliases.

**Needs.**  1. Every op that can write global memory is listed (calls, indexed/postinc stores, block copy, asm, setjmp/longjmp, VLA, store).
2. A STORE only escapes the flush if its dest is a plain stack local.
3. Aliased symbols (alias attribute) are covered because every non-local STORE flushes.

**Checked by.**  1. switch at lines 126-142.
2. line 151.
3. line 151 (no symbol comparison, so aliases are covered).

**Tried.**  p1.c: store through pointer, struct assign to global, memset, RMW `+=`, 64-bit store, a[i]= via &g: same. p5.c: __atomic_fetch_add/store/cmpxchg with -minline-atomics: same. Alias store not tried (alias form rejected by tcc).

**Open.**  Direct dest writes by non-STORE ops (e.g. an ADD with a global lvalue dest) not shown to exist in IR; not verified.

## `gdcse_ends_region`

- hash: 495022bb9a
- status: draft
- report: gdcse-computed-goto-label.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for ops after which control does not fall through (JUMP, IJUMP, SWITCH_TABLE, returns).

**Needs.**  1. Every op that leaves the block for good is listed.
2. Entries by other edges are handled elsewhere (is_jump_target flush).

**Checked by.**  1. lines 168-172.
2. NOTHING here: caller tcc_ir_opt_global_deref_cse:293 relies on is_jump_target, which the open report gdcse-computed-goto-label.md shows is not set for a computed-goto label.

**Tried.**  asm goto target (p6.c), switch table (p2.c), loops, short-circuit chains (p2.c): same. Computed goto: known report, not reproduced.

**Open.**  Nothing else.

## `gdcse_record`

- hash: 1a482147f4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds a global read as a use of a (sym, addend, btype, signedness) entry, or opens a new entry.

**Needs.**  1. Uses of one entry denote the same object and width.
2. Table overflow only drops uses safely (num_uses capped, entries capped).
3. Use index stays valid until flush.

**Checked by.**  1. line 188 compares sym, addend, btype, is_unsigned.
2. lines 191 and 198 (a dropped use keeps its original load, unchanged).
3. gdcse_flush bumps indices.

**Tried.**  p3.c (mixed-signed narrow reads of the same width, 64-bit, bitfields): same. Overflow lines 190/199 not reached.

**Open.**  Table overflow (GDCSE_MAX_ENTRIES / MAX_USES) never reached.

## `gdcse_flush`

- hash: 3dc59a8679
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Materialises every entry with >=2 uses and fixes the pending entries' use indices and the scan cursor.

**Needs.**  1. Each successful insert shifts later indices by one, for every still-pending use at or after the insert point.
2. Cursor and n are bumped once per insert.
3. A refused apply changes nothing.

**Checked by.**  1. lines 262-265.
2. lines 266-267.
3. line 259-260 (apply returns before mutating at its early exits; after insert it cannot fail).

**Tried.**  p2.c, p3.c, p1.c: flushes with several entries, jump-target, switch, loops: same. Lines 263-265 (two pending entries shifting) reached only in p3.

**Open.**  The first-use-is-jump-target case (gdcse_apply declines, whole entry lost) costs only an optimisation.

## `tcc_ir_opt_global_deref_cse`

- hash: fcb2ce4a91
- status: draft
- report: gdcse-computed-goto-label.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Materializes repeated non-volatile global `SYMREF` integer reads within straight-line clobber-free regions into a shared `TEMP` `ASSIGN`.

**Needs.**
1. Bails if `n < 2` or pass disabled; flushes before `NOP` skip on any control-flow entry (`is_jump_target`, `JUMP`/`JUMPIF`/`SWITCH_TABLE`/`IJUMP`/`asm goto`).
2. Flushes on any instruction that may clobber global memory (`gdcse_clobbers`).
3. Only records non-volatile integer `SYMREF` lvalue reads in value-read positions (`gdcse_op_reads_values`).
4. Flushes after recording on `gdcse_ends_region` and shifts indices in `gdcse_flush`.

**Checked by.**
1. `global_deref_cse.c:276-277, 293-297` (checks `q->is_jump_target` only; NOTHING for computed-goto labels — `gdcse-computed-goto-label.md`, or stale `is_jump_target`)
2. `global_deref_cse.c:303-307`
3. `global_deref_cse.c:309-315`
4. `global_deref_cse.c:317-321, 251-271`

**Tried.**  `out/test_docse_gdcse.c`, `out/test_docse_gdcse2.c` (`switch`, `asm goto`, `int64_t`, narrow signed/unsigned, bitfield RMW — 24/25 lines, `same`).

**Open.**  `gdcse-computed-goto-label.md` already tracks computed-goto label entries.
