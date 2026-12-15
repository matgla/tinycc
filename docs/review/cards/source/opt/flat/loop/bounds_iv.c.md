# source/opt/flat/loop/bounds_iv.c

## `biv_loop`

- hash: c539e1e7ce
- status: draft
- report: bounds-iv-entry-copy-counter-redefined.md
- by: Kimi K3.1 Pro, 2026-12-04
- kind: rewrites

**Says.**  For a bottom-tested `V += 1` loop whose entry proves `V < Y`, folds compares before the increment that this invariant decides, forwards their temporary copies, and removes a newly unreachable trap run; returns the number of folded compares.

**Needs.**
1. The detected loop starts at its header and ends in a conditional back edge to that header, preceded by a CMP.
2. The back edge is an unshifted, nonvolatile, signed or unsigned `V < Y`, with `V` a plain non-TEMP 32-bit register.
3. `V` is not address-taken and has exactly one in-loop definition, immediately before the back-edge CMP: unshifted `V = old_V + 1`.
4. `Y` is a 32-bit constant or a plain, non-address-taken register with no definition in the loop.
5. No entry other than the proven fall-through path can enter the loop, including through direct, indirect, switch-table, or `asm goto` edges.
6. Every fall-through entry establishes current `V < Y`: the preceding guard's taken edge leaves the loop and its negation is the back-edge relation on the same values, or known constants establish the relation.
7. If the entry guard reads `V` through a temporary copy, no definition of `V` between the copy and guard may make that copy stale.
8. Signed compare folding requires a known nonnegative initial `V`; unsigned and signed relations must not be interchanged without that fact.
9. Each candidate is before the increment and reads the current `V`, directly or through valid single-definition copies made in the trip.
10. The other operand equals the stable `Y`, or is a constant at least `Y` in both signed and unsigned 32-bit order when needed by the folded predicates.
11. Each predicate's true/false verdict follows from `V < Y` and the relation of its other operand to `Y`.
12. Removing the CMP leaves no other consumer of its flags.
13. Forwarding a temporary copy is valid for every read and cannot cross a redefinition or an unsupported operand use.
14. A true branch may delete only an otherwise unreachable run of NOP/TRAP instructions, and jump-target metadata must remain correct.

**Checked by.**
1. 346-355; `loop_detect.c:tcc_ir_detect_loops` supplies the header/back-edge indices.
2. 356-363, with `biv_cmp_of` at 307-323.
3. 365-373, with `biv_count_defs`, `biv_defines`, and `biv_through_copy`.
4. 375-379.
5. 380 and `biv_entered_from_outside` at 243-260 for direct, indirect, and switch-table edges; NOTHING for `asm goto` (known `bounds-iv-ignores-asm-goto-entry.md`).
6. 383-412.
7. NOTHING; `biv_cmp_of` follows the copy without checking source stability (new report).
8. 413-415 and 440-445; the unsigned predicates are selected separately at 434-439.
9. 418-426 and `biv_through_copy` at 152-166; 3 excludes intervening definitions of `V` in the loop.
10. 428-430 and `biv_holds` at 278-297.
11. 432-450.
12. 451-457; `codegen.c:7287-7294` consumes/kills pending flags at branches.
13. 464-467 and `biv_forward_copy` at 173-222; the possible sources are the stable `V` or the `Y` proved stable by 10.
14. 469-490 and `biv_jumped_to` at 225-239; the latter also lacks an `asm goto` case, not separately attacked here.

**Tried.**
- `out/intended_unsigned.c` and `out/intended_signed.c`: same; the intended entry guard and false-compare rewrite ran (65/113 lines).
- `out/compare_verdicts.c`: same; all signed/unsigned predicate verdict groups ran (83/113).
- `out/constant_bounds.c` and `out/constant_entry.c`: same; constant other operands and guardless known-constant entry.
- `out/bound_copy.c`: same; a stable pre-loop bound copy and a copy across a join.
- `out/sanitized_vla_loop.c`: same after removing invalid zero-length VLA calls; sanitizer copy forwarding and trap deletion ran (76/113).
- `out/postincrement_entry_guard.c`: hit; `f(1)` is `100` for hosts/`-O0` but `7` at `-O1`, `-O2`, and `-Os`, attributed to `ssa:bounds_iv`; reported.
- `out/known_asm_goto_entry.c`: hit; `f(3,1)` is `100` for hosts/`-O0` but `1` at optimized levels, the known `asm goto` entry bug.
- Early layout probes `control*.c`, `canonical_*.c`, and `shifted_entry_guard*.c`: missed or stopped before the rewrite; dumps showed the wrong branch/back-edge shape or a separate SHL rather than a shifted CMP.
- `out/redefined_entry_counter*.c`: no rewrite because the explicit old-value local is a VAR, not a TEMP; the post-increment program above supplied the actual TEMP case.
- `out/address_taken_bailouts.c`: weak/missed (16/113), but it reached the address-taken counter rejection as intended.

**Open.**  The previously reported `asm goto` entry hole remains open. No line range of `biv_loop` was left unreviewed; no other unresolved condition was found.

## `biv_forward_copy`

- hash: 4108972b10
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: rewrites

**Says.**  For a single-def TEMP `T <- S` (ASSIGN/LOAD of a plain INT32 vreg) made in [from, def), it replaces every read of T in (copy, def) by S, turns the copy into a NOP and, if S is a TEMP, does the same for S; returns 1 if it rewrote, 0 if it refused.

**Needs.**
1. T is a TEMP with exactly one definition in the whole function.
2. That definition is in [from, def), so inside the loop and before the counter's increment.
3. The definition is a plain copy (ASSIGN/LOAD) of an INT32 vreg that is not a memory access through it.
4. S holds the same value at every rewritten read as at the copy: nothing writes S between the copy and the read, on any path (loop-carried or inner-loop paths included).
5. Every read of T is a plain src1/src2 inside (copy, def); no read as dest, as the 4th operand, before the copy, after def, or through lval/local/llocal.
6. Every read of T executes only after the copy has executed in the same trip (the copy dominates the reads); otherwise the read saw an earlier trip's T.
7. A rewritten read carries no property that S's operand lacks (width, signedness, shift/extension flags): the whole operand is overwritten with S's.
8. The copy's own dest keeps no semantics that the plain forward would lose (a dest narrower than S would truncate).
9. The recursion into S meets conditions 1-8 for S, with `from`/`def` unchanged.

**Checked by.**
1. 176 (biv_tdefs[pos] != 1, counted over the function by biv_scan_temps).
2. 179.
3. 183 with biv_plain_vreg (60-70): btype INT32, no sym/imm/llocal, lval only for a local VAR.
4. NOTHING in this function. The callers keep it true: bounds_iv.c: biv_loop reaches `xa` only via biv_through_copy == V, V's single def is `def` (biv_count_defs), and `xb` must be Y or a copy of Y made before the loop (biv_holds), so its copy fails 179. The recursion (221) does not test that S is V or loop-invariant.
5. 186-206 (all instructions, 4 slots, lines 195-198 and 203).
6. NOTHING: only textual order (`i <= copy`, 203). No dominance test, no jump check.
7. NOTHING: btype/sign flags of the read operand are not compared (213/215 replace the operand wholesale).
8. NOTHING: the dest type of the copy is not read; 183 only looks at src.
9. 220-221 recursion re-enters the checks of 176-206 for S; hop count is unbounded (the caller's biv_through_copy has 4).

**Tried.**
- 4: read-after-copy in an inner loop with a call, plus xor of the same element in the inner loop (m2.c, c2.c): same.
- 6: copy inside `if (m) continue;` and in a `?:` branch (m1.c, m3.c): same; the front end never gave a temp read after a join.
- 7: pointer forms (`q[i].b`, short, unsigned char, char[3] arrays; SHL/MUL src1 reads, line 213 ran) and `(int)(unsigned)i`, `(i,i)`, `+i` indexes (h1-h4, k1-k4): same.
- 5, 9: reads from compound assign, ternary, switch, `a[i]++` (c1.c, c4.c): same; lines 177, 180, 184, 204, 221 never ran, so the refusals and the copy-of-copy recursion are untested.
- 8: `(unsigned char)` casts and char arrays (d2.c, c3.c): missed, the loops were not rotated, so never reached.

**Open.**
- Lines 177, 180, 184, 204, 221 never ran in any program; the copy-of-copy recursion was not reached (no source shape gave T2 <- T1 <- V).
- Loops with a deref store, or a body of more than a few instructions, are not rotated, so the pass never sees them; most shapes with several checks per trip were "missed".
- Condition 4 for S in the recursion (a copy of a non-V VAR) and 6, 7, 8 are not shown false or true.
- VLA `int a[n]` got no check under -fsanitize=bounds, so the Y-copy path (biv_holds, xb) was not reached.

## `biv_next_real`

- hash: 60d5cf9b54
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the smallest index in `[i, limit)` whose instruction is not `TCCIR_OP_NOP`, or `-1` if none exists.

**Needs.**
1. `ir` is valid and `limit <= ir->next_instruction_index`, `i >= 0`.

**Checked by.**
1. Callers (`biv_loop` L402) pass `j + 1` and `ir->next_instruction_index`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 4 of 5 lines of biv_next_real ran; not: 49.

**Open.**  nothing

## `biv_prev_real`

- hash: 803f7f8089
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the largest index in `[limit, i]` whose instruction is not `TCCIR_OP_NOP`, or `-1` if none exists.

**Needs.**
1. `ir` is valid, `limit >= 0`, `i < ir->next_instruction_index`.

**Checked by.**
1. Callers (`biv_cmp_of` L304, `biv_loop` L349, L353, L366, L386) pass indices bounded by `start`/`end`/`0`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 4 of 5 lines of biv_prev_real ran; not: 57.

**Open.**  nothing

## `biv_plain_vreg`

- hash: 9b821dd134
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if `op` is a plain 32-bit integer register read (non-lval vreg, or local `VAR` home read), and 0 otherwise.

**Needs.**
1. A non-`IROP_BTYPE_INT32`, immediate, symbol, `llocal`, or pointer dereference operand is rejected.
2. When `op.is_lval` is set, only a local `VAR` (`TCCIR_VREG_TYPE_VAR && irop_is_local(op)`) is accepted.

**Checked by.**
1. L65–66.
2. L67–68.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 7 of 7 lines of biv_plain_vreg ran.

**Open.**  nothing

## `biv_plain_imm`

- hash: a432604ca8
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 and stores the sign-extended 32-bit constant into `*v` when `op` is a plain non-64-bit immediate, or 0 otherwise.

**Needs.**
1. `op` is a plain immediate (`!irop_is_sym && !op.is_lval`) and not `IROP_BTYPE_INT64`.
2. `*v` receives `(int64_t)(int32_t)imm` so signed and unsigned 32-bit comparisons see the canonical sign extension.

**Checked by.**
1. L74.
2. L76.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 4 of 5 lines of biv_plain_imm ran; not: 75.

**Open.**  nothing

## `biv_defines`

- hash: 26e484f0e1
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if `q` is a non-NOP instruction that defines register `vr` directly (excluding `FUNCPARAM*` and memory stores).

**Needs.**
1. `STORE_INDEXED`, `STORE_POSTINC`, `STORE` with `d.is_lval`, and `FUNCPARAMVAL`/`FUNCPARAMVOID` do not count as redefining `vr`.
2. `INLINE_ASM` outputs or indirect writes through `&vr` are outside `biv_defines` (checked separately via `biv_addrtaken`).

**Checked by.**
1. L84–89.
2. `biv_addrtaken` in `biv_loop`/`biv_holds` (note: non-addrtaken inline asm outputs appear as `INLINE_ASM` or `ASM_OUTPUT`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 8 of 8 lines of biv_defines ran.

**Open.**  nothing

## `biv_count_defs`

- hash: b6e35f184b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Counts plain definitions of `vr` in `[from, to]` and optionally records the last defining index in `*last`.

**Needs.**
1. `0 <= from` and `to < ir->next_instruction_index`.

**Checked by.**
1. Callers pass `[0, next_instruction_index - 1]`, `[start, end]`, `[d + 1, end]`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 8 of 8 lines of biv_count_defs ran.

**Open.**  nothing

## `biv_addrtaken`

- hash: e98b57fa8c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 0 for `TEMP` vregs, and returns 1 for `VAR`/`PARAM` vregs whose live interval is missing or marked `addrtaken`.

**Needs.**
1. No `TEMP` vreg ever has its address taken (`&t`).
2. `li->addrtaken` reflects address-taking and nested-function captures.

**Checked by.**
1. L108–109.
2. L110–111 (`tcc_ir_try_get_live_interval`, returns 1 conservatively if NULL).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 4 of 5 lines of biv_addrtaken ran; not: 109.

**Open.**  nothing

## `biv_scan_temps`

- hash: c029f04247
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Populates `biv_tdefs[pos]` and `biv_tlast[pos]` with the plain-definition count and last defining instruction index for every `TEMP` vreg in `ir`.

**Needs.**
1. Memory allocated (`biv_tdefs`, `biv_tlast`) is freed at the end of `tcc_ir_opt_bounds_iv`.
2. `biv_ntemps` covers `max(pos) + 1`.

**Checked by.**
1. `tcc_ir_opt_bounds_iv` L507–510.
2. L131–145.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 20 of 20 lines of biv_scan_temps ran.

**Open.**  nothing

## `biv_through_copy`

- hash: c234aa9f91
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Follows up to 4 single-def `ASSIGN`/`LOAD` copies of `TEMP` vregs defined in `[from, to)` back to their underlying source vreg.

**Needs.**
1. Each traversed `TEMP` has `biv_tdefs[pos] == 1` and was defined inside `[from, to)` (after loop start, before use).
2. The underlying source is not redefined between its read at the copy and the use at `to` (assumed for single-def `TEMP` or loop-body `v`).

**Checked by.**
1. L157–159.
2. L161–164 (`biv_plain_vreg(s)`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 10 of 12 lines of biv_through_copy ran; not: 163, 166.

**Open.**  If a `VAR` is copied to `T` and then `VAR` changes before `to`, `biv_through_copy` returns `VAR` (for the loop counter `v`, `biv_loop` checks `v` has only one def at `def` right before the latch compare).

## `biv_jumped_to`

- hash: 5218d10655
- status: draft
- report: bounds-iv-ignores-asm-goto-entry.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if any instruction other than `skip` jumps to instruction `t`, or if any `IJUMP`/`SWITCH_TABLE` exists.

**Needs.**
1. Every branch target is represented by `JUMP`, `JUMPIF`, `IJUMP`, or `SWITCH_TABLE` (or `asm goto` targets).

**Checked by.**
1. L234–237 checks `JUMP`, `JUMPIF`, `IJUMP`, `SWITCH_TABLE`; NOTHING for `INLINE_ASM` `asm goto` targets (open report `bounds-iv-ignores-asm-goto-entry.md`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 9 of 11 lines of biv_jumped_to ran; not: 235-237.

**Open.**  Does not check `tcc_ir_asm_goto_target` (open report `bounds-iv-ignores-asm-goto-entry.md`).

## `biv_entered_from_outside`

- hash: 0e84ca9ec8
- status: draft
- report: bounds-iv-ignores-asm-goto-entry.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if any instruction outside `[start, end]` jumps into `[start, end]`, or if any `IJUMP`/`SWITCH_TABLE` exists outside `[start, end]`.

**Needs.**
1. Every outside entry into the loop is a `JUMP`, `JUMPIF`, `IJUMP`, `SWITCH_TABLE`, or `asm goto`.

**Checked by.**
1. L251–258 checks `JUMP`, `JUMPIF`, `IJUMP`, `SWITCH_TABLE`; NOTHING for `asm goto` (`bounds-iv-ignores-asm-goto-entry.md`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 12 of 14 lines of biv_entered_from_outside ran; not: 255, 258.

**Open.**  Misses `asm goto` entries from outside the loop (open report `bounds-iv-ignores-asm-goto-entry.md`).

## `biv_same`

- hash: ba04ec7455
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if `a` and `b` represent the same plain 32-bit constant or the same plain 32-bit vreg.

**Needs.**
1. Both operands are plain 32-bit imms or plain 32-bit vregs.

**Checked by.**
1. L267–269 (`biv_plain_imm`, `biv_plain_vreg`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 3 of 4 lines of biv_same ran; not: 269.

**Open.**  nothing

## `biv_holds`

- hash: 11f5f58eef
- status: draft
- report: bounds-iv-entry-copy-counter-redefined.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if `k` equals `y` or is a single-def pre-loop straight-line copy of `y` (`k <- y`, not `addrtaken`) and `y` is not redefined from that copy through `end`.

**Needs.**
1. `k` and `y` are plain 32-bit vregs (`y` non-imm), `k` is not `addrtaken`.
2. `k` has exactly one def `d < start` (`ASSIGN`/`LOAD` from `y`), no join target in `(d, start)`, and `y` has 0 defs in `[d + 1, end]`.
3. `y` is not modified via `addrtaken`/alias in `[d + 1, end]`.

**Checked by.**
1. L280–286.
2. L288–297 (`biv_count_defs`, `is_jump_target`).
3. NOTHING explicit for `biv_addrtaken(ir, y)` inside `biv_holds` (caller `biv_loop` L377 checks `biv_addrtaken(ir, y)`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 3 of 19 lines of biv_holds ran; not: 282-297.

**Open.**  Note `bounds-iv-entry-copy-counter-redefined.md` covers the related entry-guard copy hazard in `biv_loop`.

## `biv_cmp_of`

- hash: dfa5f74ce5
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Checks that the real instruction before `JUMPIF` at `j` is a non-volatile, non-barrel-shifted `CMP` comparing counter `v` (via copy in `[from, c)`) against `*y`, returning the normalized condition token `*tok` and CMP index `*cmp_idx`.

**Needs.**
1. The `CMP` at `c` is the last real instruction before `j` and has no barrel shift or volatile flag.
2. Swapping sides swaps the comparison direction via `vrp_swap_cmp_tok`.
3. `JUMPIF` at `j` is adjacent to `c` with no intervening flag-modifying instruction or hidden jump target onto `j`.

**Checked by.**
1. L304–309.
2. L312–318 (`vrp_swap_cmp_tok`).
3. L304 (`biv_prev_real(ir, j - 1, from)`), NOTHING for `is_jump_target` on `j`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 12 of 18 lines of biv_cmp_of ran; not: 306, 309, 314-317, 320.

**Open.**  `is_jump_target` on `j` is not checked at L304 (though `biv_entered_from_outside` and loop structure limit hidden entries).

## `biv_entry_const`

- hash: e409c536c4
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Scans backwards up to `BIV_MAX_BACK` instructions along the straight-line fallthrough before `start` and returns 1 with `*c` if `v` is defined by a plain-imm `ASSIGN`/`STORE`.

**Needs.**
1. No jump target or unconditional/indirect branch (`is_jump_target`, `JUMP`, `IJUMP`, `SWITCH_TABLE`) lies between the defining instruction and `start`.
2. `v` is not modified through an alias before `start`.

**Checked by.**
1. L336–337.
2. Caller `biv_loop` L366 checks `biv_addrtaken(ir, v)`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 6 of 8 lines of biv_entry_const ran; not: 337-339.

**Open.**  nothing

## `tcc_ir_opt_bounds_iv`

- hash: c1522bd8cc
- status: draft
- report: bounds-iv-entry-copy-counter-redefined.md, bounds-iv-ignores-asm-goto-entry.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Detects flat IR loops (`tcc_ir_detect_loops`), scans TEMP defs, runs `biv_loop` on each loop to fold provably true/false induction-variable bounds checks, frees temporary tables, and returns total changes.

**Needs.**
1. `ir` is non-NULL, non-empty, and has a backedge.
2. Every loop folded by `biv_loop` satisfies entry-guard, non-aliasing, and single-step invariants (open reports cover `bounds-iv-entry-copy-counter-redefined.md` and `bounds-iv-ignores-asm-goto-entry.md`).
3. Temporary `biv_tdefs`, `biv_tlast`, and `loops` are freed before returning.

**Checked by.**
1. L498–502.
2. `biv_loop` L342–494.
3. L507–511.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 15 of 16 lines of tcc_ir_opt_bounds_iv ran; not: 502.

**Open.**  Open bugs `bounds-iv-entry-copy-counter-redefined.md` and `bounds-iv-ignores-asm-goto-entry.md` apply to `biv_loop`.
