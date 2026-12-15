# source/ir/regaccess.c

## `tcc_ir_w1c_check`

- hash: 64e2a59e3c
- status: draft
- report: w1c-store-through-local-pointer-false-error.md, w1c-loc-table-overflow-misses-error.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Walks the CFG tracking which bits of locals/temps still hold a volatile register read, and errors on a noted store that writes a w1c field back as read; then frees the notes.

**Needs.**
1. Every frame word/variable the walk reads or writes has a location slot (table not full).
2. Any write to a local's word (also through a pointer to it) updates or invalidates that word's state.
3. Temps' state is complete after the fixpoint (round cap 8).
4. Operators propagate "holds a read" bits conservatively (shifts by variable amount, etc.).
5. Frame-address resolution (ra_def window 32, depth 6) either succeeds or falls back conservatively.
6. State merges at joins are a union over all predecessors, incl. back edges.
7. Memory freed once on every path; early returns free notes.

**Checked by.**
1. NOTHING (ra_loc line 102 returns -1; callers treat as 0)
2. ra_instr 390-396 only for resolved frame words; NOTHING for pointer stores
3. 480-503 (loop to fixpoint, 8 rounds; cap silently ends)
4. NOTHING for SHL/SHR/SAR by a variable (ra_result 260-263 returns 0)
5. 136-137 returns -1 (silently no tracking: false negative only)
6. 494-496, 504-506
7. 423, 428, 519-521

**Tried.**
- a1/a5: store through `p = &v` clears irq -> false error (bug 1).
- a2 vs c100/c240: 300 words overflow loses the error (bug 2); 100/240 fine.
- a3: loop with irq cleared after the store: error reported correctly at line 14. Judge `o0` only because tcc also gives the correct `8: warning: 'f' defined but not used` (the program's own unused static f has no expect line): not a bug.
- a4: `(s >> k) | 1` with variable k (line 12) not reported: by design (file comment, regaccess.c:23-25: only a shift by constant 0 keeps the read bits; ra_result 260-263), k may be anything; this is the judge's `o0` on a4, not a bug. `s * 1` (g, line 18) IS reported (the multiply by 1 is gone before the check), as the program expects.

**Open.**  The check runs on the raw IR before any pass (regaccess.c:17-18, file comment), so -O0 verdicts cover every level (checked by hand: a5 at -O1/-O2/-Os, a2/c100/c240 at -O1: same as -O0). Round cap 8, ra_def 32-instruction window, depth 6 and the IR_W1C_WORDS=16 limit (line 469) not attacked. FUNCPARAMVAL memmove paths only lightly covered.

## `tcc_ir_note_w1c`

- hash: 87ad2f1851
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Appends `*note` to `ir->w1c_notes` when `note->from < note->to` (ignoring empty instruction ranges).

**Needs.**
1. `ir != NULL` and `note != NULL`.
2. `note->nw <= IR_W1C_WORDS` and `note->nf <= IR_W1C_WORDS` so downstream `ra_say` / `tcc_ir_w1c_check` stay within `wmask`/`fword`/`fbits`/`ftok`.

**Checked by.**
1. Caller (`vstore.c:115`) passes `tcc_state->ir` and heap-allocated `w`.
2. `vstore_w1c_begin` (`vstore.c:81, 87, 97`) clamps `w->nw` and `w->nf` to `IR_W1C_WORDS`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 5 lines of tcc_ir_note_w1c ran; not: 40.

**Open.**  nothing

## `tcc_ir_w1c_free`

- hash: 7fea6d6238
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Frees `ir->w1c_notes` and `ir->w1c_vcalls` and resets both pointers and counts (`nb_w1c_notes`, `nb_w1c_vcalls`) to `NULL` / `0`.

**Needs.**
1. `ir != NULL`.

**Checked by.**
1. Callers (`tcc_ir_w1c_check` L423, L428, L520; `lifetime.c` / `tcc_ir_tag_check` on error bailout) pass valid `ir`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 8 of 8 lines of tcc_ir_w1c_free ran.

**Open.**  nothing

## `tcc_ir_note_vcall`

- hash: 6aa477e2b9
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Records `call_id` in `ir->w1c_vcalls` unless the most recently recorded entry is already `call_id`.

**Needs.**
1. `ir != NULL`.
2. Every call that may read volatile memory into a caller-reachable local passes a `volatile`-typed pointer argument to `FUNCPARAMVAL`.

**Checked by.**
1. Caller (`put.c:180`) passes `ir` when `op == TCCIR_OP_FUNCPARAMVAL && tcc_state->yasc && yasc_nreg`.
2. `put.c:178-179` checks `(src1->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && src1->type.ref && (src1->type.ref->type.t & VT_VOLATILE)`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 5 lines of tcc_ir_note_vcall ran; not: 58.

**Open.**  nothing

## `ra_vcall`

- hash: 84c6446354
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if `call_id` appears in `ir->w1c_vcalls`, else 0.

**Needs.**
1. `ir != NULL` and `ir->w1c_vcalls` has at least `ir->nb_w1c_vcalls` entries.

**Checked by.**
1. Callers (`ra_result` L246, `ra_instr` L347) pass `c->ir` (and `ra_instr` guards on `ir->nb_w1c_vcalls`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 5 lines of ra_vcall ran; not: 70.

**Open.**  nothing

## `ra_frame_obj`

- hash: 344c47c0c6
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Searches `ir->frame_objs` for the frame object covering `off` (`[o[0], o[0] + max(o[1], 1))`), writing its bounds into `*lo` and `*hi` and returning 1, or 0 if not found.

**Needs.**
1. `ir != NULL`, `lo != NULL`, `hi != NULL`, and `ir->frame_objs` has `FRAME_OBJ_WORDS * ir->frame_obj_count` entries.

**Checked by.**
1. Callers (`ra_instr` L331, L357; `tcc_ir_w1c_check` L467) pass `c->ir` and valid `&lo, &hi`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 6 lines of ra_frame_obj ran; not: 82.

**Open.**  nothing

## `ra_loc`

- hash: e98f6fe76b
- status: draft
- report: w1c-loc-table-overflow-misses-error.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Looks up `(kind, id)` in `c->lkind` / `c->loc`, or adds it if `add` is non-zero and `c->nloc < RA_MAX_LOCS` (256), returning its slot index or `-1`.

**Needs.**
1. `c != NULL` and `0 <= c->nloc <= RA_MAX_LOCS`.
2. Either fewer than `RA_MAX_LOCS` frame words/variables exist in a function, or overflow is handled conservatively rather than silently returning `-1` (`w1c-loc-table-overflow-misses-error.md`).

**Checked by.**
1. L102 checks `c->nloc == RA_MAX_LOCS`.
2. NOTHING: overflow silently returns `-1` (`w1c-loc-table-overflow-misses-error.md`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 7 of 8 lines of ra_loc ran; not: 103.

**Open.**  See `w1c-loc-table-overflow-misses-error.md`.

## `ra_def`

- hash: c264f80202
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Scans backwards in `[max(from, at - 32), at)` for the last instruction defining vreg `vr`, returning its instruction index or `-1`.

**Needs.**
1. `ir != NULL`, `0 <= from <= at <= ir->next_instruction_index`.

**Checked by.**
1. Callers (`ra_frame_word` L135, `ra_addr` L176) pass block `start_idx` as `from` and instruction `at` within `[from, n)`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 8 of 9 lines of ra_def ran; not: 120.

**Open.**  nothing

## `ra_frame_word`

- hash: 3c781f0fcd
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Resolves a memory lvalue operand `op` at instruction `i` to its 4-byte-aligned local frame offset (`& ~3`) through up to 6 intra-block `ASSIGN`/`LEA`/`ADD` steps, or returns `-1`.

**Needs.**
1. `c != NULL`, `c->ir != NULL`, `c->cfg != NULL`, and `0 <= i < c->ir->next_instruction_index`.
2. Address arithmetic for locals uses `ASSIGN`, `LEA`, or `ADD` with an immediate `src2` (not `SUB`, `ADD(imm, vreg)`, or cross-block temps).

**Checked by.**
1. L127 checks `irop_is_none(op) || !op.is_lval`; L133–149 stops and returns `-1` on any unsupported op or depth `>= 6`.
2. NOTHING for `SUB`, `ADD(imm, s2)`, or cross-block temp pointers (e.g., `w1c-store-through-local-pointer-false-error.md` when stored through a pointer variable `p = &v`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 24 of 25 lines of ra_frame_word ran; not: 128.

**Open.**  See `w1c-store-through-local-pointer-false-error.md` for writes through a `VAR` pointer to a local.

## `ra_addr`

- hash: cc010c167c
- status: draft
- report: w1c-indexed-struct-store-misclassifies-words.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Resolves a non-lvalue address operand `op` at instruction `i` through up to 8 intra-block `ASSIGN`/`ADD(s1, imm)` definitions into a base token (`(intptr_t)r->sym`, `1` for immediate, or `2 + vr * 4` for a non-temp vreg) plus `*off`, returning `0` if unresolved.

**Needs.**
1. `c != NULL`, `off != NULL`, `0 <= i < c->ir->next_instruction_index`.
2. Non-temp vreg encoding `2 + (intptr_t)(uint32_t)vr * 4` does not collide with `0`, `1`, or a `Sym *` pointer (assuming `Sym *` is 4-byte aligned and not `0x2 + 4*k`).
3. Variable-indexed addresses (e.g. `p[i]` where `t = p + i * sizeof(*p)`) are either resolved relative to a common sub-base or handled without defaulting word index to `0` in `ra_word`.

**Checked by.**
1. L162–189 bounds loop depth to 8 and validates `r && r->sym`, `vr >= 0`, `!op.is_lval`, and `ra_def >= 0`.
2. `Sym *` is heap-allocated and aligned (so `(intptr_t)sym % 4 == 0`, whereas `2 + 4*k` is `2 mod 4`).
3. NOTHING: on `p[i]` (`ADD` with non-immediate `src2`), L187 returns `0`, causing `ra_word` to return `0` for every word of a multi-word struct store (see `findings.md`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 20 of 28 lines of ra_addr ran; not: 166, 170, 173, 178, 184-187, 190.

**Open.**  Concrete bug found with `p[i] = v`: `ra_addr` returns `0` on `p + i * size`, making `ra_word` treat every stored word as word `0` (see `/tmp/pack_reviews/grp_regaccess__tcc_ir_note_w1c_14.findings.md`).

## `ra_value`

- hash: 45192e4b45
- status: draft
- report: w1c-loc-table-overflow-misses-error.md, w1c-vcall-misses-scalar-and-untracked-struct-locals.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the 32-bit mask of bits in operand `op` (at instruction `i`) that may still hold what a volatile read produced (`~0u` for a volatile non-frame lvalue, stored bitmask for tracked locals/temps/frame words, `0` otherwise).

**Needs.**
1. `c != NULL`, `st != NULL`, and `0 <= i < c->ir->next_instruction_index`.
2. Locals written via `vcall` (e.g., `read_into(r, &v)` or `read_u32(g, &v)`) must have their location slot in `c->loc` (`lkind == 0` or `1`) match what `ra_value` queries.
3. Table `c->loc` does not drop locations at `RA_MAX_LOCS` (`w1c-loc-table-overflow-misses-error.md`).

**Checked by.**
1. L196–228 checks `irop_is_none`, `op.is_lval`, `p < c->ntemp`, and `l >= 0`.
2. NOTHING: `ra_instr` L357–360 only sets `lkind == 0` (`fw`), missing scalar locals (`lkind == 1` at L202/L225) and struct locals without prior non-memmove stores to `fw` (see `findings.md`).
3. NOTHING: `l < 0` silently returns `0` (`w1c-loc-table-overflow-misses-error.md`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 21 of 23 lines of ra_value ran; not: 225-226.

**Open.**  Concrete `vcall` tracking gap when `v` has no `lkind == 0` entry (e.g., `ctrl_t v = undefined; read_into(r, &v); *r = v;` or scalar `uint32_t v; read_u32(g, &v); g->status = v;`); see `/tmp/pack_reviews/grp_regaccess__tcc_ir_note_w1c_14.findings.md` and `w1c-loc-table-overflow-misses-error.md`.

## `ra_result`

- hash: 22ba8b1976
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Computes the bitmask of volatile-read-derived bits produced by instruction `q` at `i` from its source operands (`ASSIGN`/`LOAD`/`ZEXT`, `FUNCCALLVAL` of a `vcall`, bitwise `AND`/`OR`/`XOR` with constants or two values, and `0`-count shifts).

**Needs.**
1. `c != NULL`, `st != NULL`, `q != NULL`, and `0 <= i < c->ir->next_instruction_index`.
2. For `FUNCCALLVAL`, `s2` encodes the call ID via `TCCIR_DECODE_CALL_ID`.

**Checked by.**
1. Caller `ra_instr` (`L371`) passes valid `c`, `st`, `i`, and `q` with `rc->has_dest`.
2. L246 checks `k2` (`!irop_is_none(s2) && irop_is_immediate(s2) && !s2.is_lval`) before calling `ra_vcall`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 23 of 31 lines of ra_result ran; not: 250-252, 257-259, 264-265.

**Open.**  `SAR` and `ZEXT` cases were not specifically forced in `probe.yc`.

## `ra_word`

- hash: 6766d7fafc
- status: draft
- report: w1c-indexed-struct-store-misclassifies-words.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Determines the 0-based 32-bit word index within `IRW1cNote *n` for the store at `i` (`d`) by finding the lowest offset among all stores sharing `ra_addr`'s base in `[n->from, n->to)` and returning `(off - lowest) / 4`.

**Needs.**
1. `c != NULL`, `n != NULL`, `0 <= i < c->ir->next_instruction_index`, and `n->to <= c->ir->next_instruction_index`.
2. When `ra_addr` fails (`base == 0`, e.g., variable-indexed array element `p[idx] = v`), returning `0` must not misclassify word `k >= 1` as word `0`.

**Checked by.**
1. `n->from < n->to` is enforced by `tcc_ir_note_w1c` and `ra_instr` (`L403`).
2. NOTHING: L280–281 returns `0` whenever `!base`, causing both false negatives (when `w1c` is in word `>= 1` of `p[idx]`) and false positives (when `w1c` is in word `0` and word `>= 1` holds read-back bits).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 18 of 19 lines of ra_word ran; not: 281.

**Open.**  Concrete bug on `p[idx] = v` (`base == 0` falls back to word `0`); see `/tmp/pack_reviews/grp_regaccess__tcc_ir_note_w1c_14.findings.md`.

## `ra_say`

- hash: c5cec109c5
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Emits a `-Wregister-access` diagnostic for each `w1c` field in `n` belonging to word `w` whose `fbits` overlap `v`, provided `0 <= w < n->nw` and `v & n->wmask[w]`.

**Needs.**
1. `n != NULL`, `0 <= w < IR_W1C_WORDS` when `w < n->nw`, and `n->ftok[f]` are valid token IDs.
2. Callers pass the true word index `w` within `n` (otherwise `n->wmask[w]` checks the wrong field).

**Checked by.**
1. L300 checks `w < 0 || w >= n->nw || !(v & n->wmask[w])`.
2. NOTHING when `ra_word` returns `0` for `base == 0` on `p[idx] = v` (see `ra_word` and `findings.md`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 3 of 7 lines of ra_say ran; not: 302-306.

**Open.**  The warning-emission loop (`L302-306`) is not triggered by the clean `probe.yc`; see `findings.md` for `ra_word` passing wrong `w = 0` on `p[idx] = v`.

## `ra_in_inline`

- hash: a5962edaeb
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if instruction index `i` lies within any inlined-callee interval `[lt_inl[2*k], lt_inl[2*k+1])`, else 0.

**Needs.**
1. `ir != NULL` and `ir->lt_inl` has at least `2 * ir->lt_nb_inl` entries.

**Checked by.**
1. Caller `tcc_ir_w1c_check` (`L516`) passes `ir`; `ir->lt_inl` is maintained by the inliner alongside `ir->lt_nb_inl`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 5 lines of ra_in_inline ran.

**Open.**  nothing
