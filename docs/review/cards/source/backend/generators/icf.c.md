# source/backend/generators/icf.c

## `tcc_icf_section_changed`

- hash: 9f1d127197
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forgets every recorded body whose section is `sec` by nulling its sec (fold lookup skips sec==NULL).

**Needs.**  1. Called before any code in sec moves (erase/reopt).
2. Only the recorded section's entries are stale.

**Checked by.**  1. emit.c: the caller, before shifting the tail (line 81).
2. Line 79 compares sec.

**Tried.**  Not run by p1-p3 (no late reopt triggered). v2.c (verifier: functions reading never-written non-const statics, so gen_late_reopt_functions erases and re-emits them, plus an identical pair): ran 5 of 5 lines, same at every level.

**Open.**  Entries stay in the table with sec NULL (no reuse, harmless).

## `tcc_icf_reset`

- hash: 5bcd424f04
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees all ICF tables and zeroes every counter and flag, including icf_value_tok_done.

**Needs.**  1. Every static pointer is freed and nulled, sizes zeroed, so the next TU starts clean.

**Checked by.**  1. Lines 85-100 cover icf_table, icf_entries, icf_value_sym, icf_scanned, icf_value_tok and their sizes/flags.

**Tried.**  Covered all 18 lines in every program.

**Open.**  nothing

## `icf_reloc_is_call`

- hash: b80c9069c2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for the branch/call relocation types (ARM and Thumb call/jump, PLT32), false for everything else.

**Needs.**  1. A false answer is the safe one for address-taking (it marks a symbol as value-used); a false for a real branch only blocks folding, but true for a non-branch would hide an address take.

**Checked by.**  1. The listed types are all branch encodings; no data or movw/movt type is listed.

**Tried.**  Not needed.

**Open.**  R_ARM_THM_JUMP11 / THM_JUMP8 return 0 (safe side, but then their bytes are compared including the displacement in same_body/hash: only blocks folds).

## `icf_scan_new_relocs`

- hash: 5ff4f0e930
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Marks in icf_value_sym every symbol that a relocation not of call type refers to, scanning only the relocs added since the last scan.

**Needs.**  1. Every non-call reloc ever emitted for symbol S is seen before S is judged for folding.
2. icf_scanned[sn] is an offset at or below the reloc data_offset at the time of the next scan, otherwise new relocs are skipped.
3. Arrays are big enough: icf_value_sym is uint8_t so nsyms bytes is right.
4. Symbol indices do not change meaning between scans.

**Checked by.**  1. try_fold calls it from icf_address_may_be_taken before each judgement; data initializers are emitted before function bodies (p2, p3 showed G taken by `gp = G` is kept).
2. NOTHING: try_fold rolls sec->reloc->data_offset back to reloc_mark on a fold (icf.c:444) while icf_scanned[sn] keeps the larger offset, so relocs appended afterwards below that offset are not scanned.
3. Line 133/134 sizes in bytes of uint8_t.
4. NOTHING (symtab not renumbered before link).

**Tried.**  2: p1 (fold of a body with 4 call relocs, then a global function taking &G through ABS32, then folding G into identical H) judged same: G was kept because icf_scan_pending_bodies saw the token G in the deferred body of getG, which masks the hole. A reloc not backed by a token in a deferred/inline body would be needed; I found no such source (data initializers are emitted first and sit in another section, eager bodies come before tu_parsed).

**Open.**  Whether some reloc producer outside tokens (yasc, builtins, late reopt re-emission) exists after a fold; unproven.

## `icf_scan_pending_bodies`

- hash: 20e87008b8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Once per TU, marks every identifier that a still-pending deferred or inline body uses other than directly followed by '('.

**Needs.**  1. Every use of a name as a value, in any body not yet generated, is marked.
2. A name used before a '(' of a different construct (cast, `f (x)` as macro result) is judged by the next token only.
3. Spilled bodies are loaded and released correctly.
4. Bodies already generated stay in the list, so their mentions stay marked.

**Checked by.**  1. Lines 183-197 test the token after each identifier; end-of-body handled at 192.
2. Line 183: only '(' counts as a call, so `(f)(x)` or `f` before ')' marks (safe).
3. Line 173/198 reload/release.
4. gen_deferred_function_bodies keeps the list until emit.c:897.

**Tried.**  p1-p3 ran; the hole in tcc_icf_scan_new_relocs is covered by this scan.

**Open.**  A `name (` that is not a call, e.g. `sizeof G (x)` or a local variable of the same name, is treated as call (unmarked): not constructed. Lines 161 and 194-196 never ran.

## `icf_address_may_be_taken`

- hash: 7cef3fa486
- status: draft
- report: icf-folds-static-function-with-alias.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Returns 1 if the & flag, any value-use relocation so far, or any pending-body value-use token names the function.

**Needs.**  1. The three sources together cover every way to obtain the address.
2. sym->c and the token index identify the same function as the relocs and tokens.

**Checked by.**  1. Lines 206, 209, 213; see the two scans above.
2. Line 212 masks SYM_FIELD. An alias of the function (a second symbol) is not covered: open report icf-folds-static-function-with-alias.md (that fault lives in tcc_icf_try_fold's caller check, not here).

**Tried.**  p1-p3 ran all the paths except line 207.

**Open.**  Alias path belongs to the open report.

## `icf_reloc_skips_bytes`

- hash: 1a98781e85
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Same as icf_reloc_is_call: the bytes of a branch reloc are masked in hash and comparison.

**Needs.**  1. Only a branch's displacement bytes differ between identical bodies.

**Checked by.**  1. Callers hash_body 250 and same_body 317 use it with the same width.

**Tried.**  Not needed.

**Open.**  nothing

## `icf_reloc_width`

- hash: 79d392f338
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 4 for every relocation type.

**Needs.**  1. Every reloc tcc emits covers 4 bytes at its offset or fewer in a body it can otherwise compare.

**Checked by.**  1. Over-wide for 2-byte relocs: the extra bytes are compared (not masked) only for non-skipping types, so only blocks folds.

**Tried.**  Not needed.

**Open.**  A masked 4 bytes for a branch reloc at the end of a body is clipped by `off + w <= size` (hash) and `end > size` (same).

## `icf_hash_body`

- hash: 6e295a0435
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  FNV-1a over the body bytes with branch-reloc bytes zeroed, then the count and (offset, type, symbol) of each relocation, self-references turned into -1.

**Needs.**  1. Equal bodies hash equal (so a missed fold is only a missed optimisation).
2. Collisions are resolved by icf_same_body.
3. rel[i].r_offset - start lies within [0,size), checked by caller.

**Checked by.**  1. Masks the same bytes and mixes the same reloc fields as same_body compares.
2. icf_same_body.
3. try_fold lines 420-426 reject out of range or unordered relocs.

**Tried.**  Covered all 25 lines in p1; a hash difference only blocks a fold.

**Open.**  nothing

## `icf_same_body`

- hash: 08e558a577
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Returns 1 when the new body and a recorded body have identical size, relocations (offset, type, symbol with self normalised), and bytes outside branch displacements.

**Needs.**  1. Every difference that changes behaviour is rejected: bytes, reloc type/symbol, addend (kept in the bytes for non-branch relocs).
2. b's section and bytes are still where the entry says (sec reset by tcc_icf_section_changed; spill read via text_window_bytes).
3. Branch displacements masked only when the target is given by the reloc.
4. Literal-pool/inline data between relocs compared.

**Checked by.**  1. Lines 280-298 and 304-322 compare gaps and non-branch reloc bytes.
2. Line 282 and e->sec check in try_fold; text_window_bytes at 302.
3. A branch to a local label inside the body carries no reloc, so its bytes are compared (position independent, equal).
4. The gap memcmp at 309.

**Tried.**  p1: h1/h2 folded, differing-callee not tried; no counter-example.

**Open.**  nothing

## `icf_record`

- hash: f180b09784
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends an entry for a kept body and links it into the hash chain, growing and rehashing the entry array and bucket table as needed.

**Needs.**  1. After realloc every chain pointer is rebuilt.
2. icf_nbuckets is nonzero before the final insert.

**Checked by.**  1. Rehash loop at 345-351 runs after the realloc, with table memset first.
2. First call: icf_entries_size 0 -> 32, nbuckets set at 340.

**Tried.**  Normal growth path ran; the rehash (347-350) did not (needs more than 32 recorded bodies): reading shows it correct (chains rebuilt in index order).

**Open.**  Comment 'holds indices' is stale (holds pointers), but they are rebuilt, so harmless.

## `icf_drop_range_symbols`

- hash: 532f544365
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Retargets every local symbol of sec at or after `start` (except keep_sym) to SHN_ABS, so $t/$d markers do not shadow the next function.

**Needs.**  1. Nothing relocates against the retargeted symbols.
2. Only symbols inside the dropped body lie at or above start.

**Checked by.**  1. NOTHING stated beyond the comment: relocs name functions and section symbols, not markers.
2. start+size == data_offset checked in try_fold line 394.

**Tried.**  1: a static function symbol of a body that is later placed above start is not possible (body is at section end).

**Open.**  Symbols other than markers at >= start in sec (a label or local data symbol the body defined) would also go ABS; not constructed.

## `tcc_icf_try_fold`

- hash: 1b3238267c
- status: draft
- report: icf-folds-static-function-with-alias.md, icf-skips-branch-opcode-and-cond-bytes.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Drops a static function's emitted body at the end of `sec` and redirects `elfsym(sym)` to an identical earlier body in the TU when no address of `sym` can be observed.

**Needs.**
1. Only runs after the full TU is parsed (`tu_parsed`), with optimization on, and without debug/coverage/backtrace or `icf` disabled.
2. `sym` occupies `[start, start+size)` at the tail of `sec`, is `VT_STATIC`, non-weak, not a nested function, has no `asm_label`, has `sym->c != 0`, and sits in `sec`.
3. No caller or external symbol observes `sym`'s distinct address (`addrtaken`, non-call relocations, pending token references, or aliases).
4. `sym` was not already promised a return-extension class (`func_ret_zext`) to earlier callers that a later recompile of the survivor might violate.
5. Relocation entries belong to `[start, start+size)` in non-decreasing offset order.
6. The survivor `e` has identical code bytes and relocations (including branch opcodes, condition codes, and self-references normalized via `self_sym -> -1`).
7. Rolling back `sec->reloc->data_offset = reloc_mark` leaves `icf_scan_new_relocs` consistent for subsequent functions, and mapping symbols (`$t`/`$d`) inside `[start, ...)` do not leak onto the next function.
8. Section placement (`sym` vs `e->sec`, e.g. `__attribute__((section(...)))`) is compatible.

**Checked by.**
1. `icf.c:392-395`.
2. `icf.c:396-400, 403-404, 409-411`.
3. `icf.c:401` (`icf_address_may_be_taken` at `204-216`); misses aliases (`icf-folds-static-function-with-alias.md`).
4. `icf.c:407-408` and `function.c:1808, 1819`.
5. `icf.c:415-427`.
6. `icf.c:430, 438` (`icf_hash_body` at `235-273`, `icf_same_body` at `277-325`); broken for branch/call relocs whose bytes encode condition codes or opcodes (`icf-skips-branch-opcode-and-cond-bytes.md`).
7. `icf.c:442` (`icf_drop_range_symbols` at `371-385`) handles mapping symbols; `NOTHING` rolls back or clamps `icf_scanned[sn]` after `444` (`sec->reloc->data_offset = reloc_mark`).
8. `NOTHING`.

**Tried.**  `out/icf_1.c` (38 of 49 lines ran, folded two identical static functions); `out/icf_2.c` hit `icf-skips-branch-opcode-and-cond-bytes.md` (`beq target_fn` folded with `bne target_fn`).

**Open.**  Whether stale `icf_scanned[sn]` after a fold rollback can miss a non-call relocation in a subsequent function that has no C-token address-of in `deferred_fns`/`inline_fns`, and whether folding across distinct explicit `section(...)` attributes can misplace code.
