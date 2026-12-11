# source/frontend/gen/core/unused.c

## `uu_add`

- hash: 453c7c1c11
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Appends one declaration record, growing the record array geometrically when full.

**Needs.** None beyond the types.

**Checked by.** None beyond the types; lines 120-129 implement the append.

**Tried.** No program; trivial.

**Open.** Nothing.

## `uu_reset`

- hash: 6acb9aae46
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Frees a record array and restores the empty vector state.

**Needs.** None beyond the types.

**Checked by.** None beyond the types; lines 134-136 clear all three fields.

**Tried.** No program; trivial.

**Open.** Nothing.

## `uu_file`

- hash: 782f3d88de
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Returns the innermost non-pseudo source file, or null when no file is active.

**Needs.** None beyond the types.

**Checked by.** None beyond the types; lines 142-145 perform the walk and null checks.

**Tried.** No program; trivial.

**Open.** Nothing.

## `uu_in_sys`

- hash: 6204601f67
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Returns the parser's current system-header predicate, including replayed bodies.

**Needs.** None beyond the types.

**Checked by.** None beyond the types; line 152 delegates to `tcc_in_sys_header`.

**Tried.** No program; trivial.

**Open.** Nothing.

## `uu_cur_file`

- hash: 88081ae08d
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Returns the interned name of `uu_file`, or null without an active file.

**Needs.** None beyond the types.

**Checked by.** None beyond the types; lines 157-158 handle null and intern the name.

**Tried.** No program; trivial.

**Open.** Nothing.

## `uu_replay`

- hash: 23b08cb604
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Says whether the current parse is an inline expansion or speculative evaluation.

**Needs.** None beyond the types.

**Checked by.** None beyond the types; line 165 tests both state flags.

**Tried.** No program; trivial.

**Open.** Nothing.

## `uu_first_report`

- hash: 50fa1f42ba
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Suppresses diagnostics while warnings are off, otherwise admits and records the first report for a declaration key.

**Needs.** 1. A warnings-off parse must neither report nor poison later report-once state.
2. The key must remain stable across reparses of one declaration.
3. Distinct declarations must not share a key.

**Checked by.** 1. Lines 175-176 return before insertion.
2. Line 179 uses kind, token name, interned file, and source line rather than a per-parse `Sym` pointer.
3. NOTHING: line 179 has no scope, column, or declaration-sequence component.

**Tried.** For 3, `probe03.c` put two unused `x` declarations in nested scopes on one line and two `y` declarations on separate lines. Every tcc level reported one `x` but two `y`; the judge said `same` and supplied no coverage lines.

**Open.** The same-line shadowing diagnostic loss is confirmed, but is not a judged `hit`; 32-bit hash collisions beyond that direct key collision were not explored.

## `uu_name`

- hash: 889a026052
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Returns a symbol's source name with any field marker removed.

**Needs.** None beyond the types.

**Checked by.** None beyond the types; line 184 masks and converts the token.

**Tried.** No program; trivial.

**Open.** Nothing.

## `uu_any_on`

- hash: f6804cd707
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Returns nonzero when any supported unused-warning category is enabled.

**Needs.** 1. Every unused-warning category that requires parser tracking must participate.
2. Only flags carrying `WARN_ON` may enable tracking.

**Checked by.** 1. Lines 191-194 include variable, const variable, function, set-but-unused variable/parameter, value, label, typedef, and parameter warnings.
2. Line 195 masks the disjunction with `WARN_ON`.

**Tried.** `probe01.c` through `probe08.c` enabled the categories individually through pragmas; diagnostics were stable at all four levels and all judge verdicts were `same` (coverage unavailable).

**Open.** Nothing.

## `unused_options_changed`

- hash: e2f71ccbe9
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Latches parser tracking on after any unused-warning option becomes enabled.

**Needs.** 1. Any enabled category must set `unused_on`.
2. Option changes must not accidentally clear state needed by already tracked declarations.
3. A new compilation unit must start from its own options.

**Checked by.** 1. Lines 200-201 call `uu_any_on` and set the flag.
2. The function only sets the flag; `unused_unit_begin` performs the reset at line 225.
3. Lines 225-226 clear then recompute the flag for each unit.

**Tried.** `probe01.c` through `probe08.c` used source option pragmas and replayed bodies; all judge verdicts were `same`, with stable direct diagnostics and no coverage data.

**Open.** Nothing.

## `unused_unit_free`

- hash: 6ec892ce30
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Releases all unit-owned unused-diagnostic arrays and clears pointers, counters, and active part-tracking state.

**Needs.** None beyond the types.

**Checked by.** None beyond the types; lines 207-219 release and clear each global collection.

**Tried.** No program; trivial.

**Open.** Nothing.

## `unused_unit_begin`

- hash: 5758c6e323
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Resets per-unit diagnostic storage, recomputes whether tracking is enabled, and zeroes expression-effect state.

**Needs.** None beyond the types.

**Checked by.** None beyond the types; lines 224-227 perform the complete unit initialization.

**Tried.** No program; trivial.

**Open.** Nothing.

## `unused_locals_wanted`

- hash: e3237e2ed8
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Says whether otherwise uncompiled inline bodies must still be parsed for local unused diagnostics.

**Needs.** 1. Tracking must be enabled.
2. Global warning suppression must disable the extra parse.

**Checked by.** 1. Line 234 tests `unused_on`.
2. Line 234 tests `!warn_none`.

**Tried.** `probe08.c` compiled a called inline body containing a set-but-unused local at O0/O1/O2/Os; exactly one warning appeared at each level. Judge: `same`, no coverage data.

**Open.** Nothing.

## `unused_mention`

- hash: 78034185b1
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Records an identifier as referenced and read, remembers whether this was its first read, and marks matching subscript watches.

**Needs.** 1. A function's recursive self-reference must not count as an external use.
2. Other resolved mentions must set both reference and read bits and preserve first-read information.
3. A mention in a subscript index must hit every active watch for that symbol.

**Checked by.** 1. Lines 244-247 recognize the current function and clear stale `uu_last_sym`.
2. Lines 249-251 save the symbol and old read state before setting both bits.
3. Lines 252-254 scan and mark all active watches.

**Tried.** `probe05.c` and `probe07.c` covered recursion and base names in indices; `probe07.c` also checked that member names are not mentions of like-named file statics. All levels agreed and judge verdicts were `same` (coverage unavailable).

**Open.** Nothing.

## `unused_scan_tokens`

- hash: 972f00fa0c
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Marks symbols named by a saved token stream as referenced and read, excluding members, the saved function itself, and assembler symbols.

**Needs.** 1. Null and spilled token strings must be handled without losing their storage state.
2. Every relevant identifier must resolve in the caller's saved scope and set both use bits.
3. Names after `.`/`->`, `self`, and assembler symbols must be excluded.
4. `any` must select all resolved symbols, while non-`any` selects only tracked statics.

**Checked by.** 1. Lines 263-266 and 284-285 handle null, load the buffer, and release a spilled string.
2. Lines 268-280 walk tokens and set `SYM_UNUSED_REF | SYM_UNUSED_READ`.
3. Lines 275 and 278 implement all exclusions; line 281 preserves a preceding dot/arrow across line-number tokens.
4. Line 278 tests `any || SYM_UNUSED_TRACK`.

**Tried.** `probe07.c` covered a saved inline body, member exclusion, self-recursion, and aliases; `probe08.c` covered selected and unselected `_Generic` associations. Direct warnings were stable at all levels; judge: `same`, coverage unavailable.

**Open.** Nothing.

## `unused_alias_target`

- hash: ab1731dc52
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Saves an alias target token when tracking is enabled so unit end can mark the target used.

**Needs.** 1. Disabled tracking must not record tokens.
2. Growth must preserve prior targets and append the new one.

**Checked by.** 1. Lines 290-291 return when disabled.
2. Lines 292-297 double the array as needed and append at `uu_nb_alias`.

**Tried.** `probe07.c` defined an alias to an otherwise unreferenced static and emitted no unused warning for its target at any level. Judge: `same`, coverage unavailable.

**Open.** Nothing.

## `uu_part_is_vtop`

- hash: f7d1d27f94
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Says whether the current value-stack top is still exactly the saved member or element of a tracked local.

**Needs.** 1. A saved part must exist and occupy the current stack entry.
2. The value's location, virtual register, offset, type, and symbol must all be unchanged.

**Checked by.** 1. Line 305 tests `uu_part.s` and `uu_part.at == vtop`.
2. Lines 305-307 compare `r`, `vr`, `c.i`, both type fields, and `sym` with the saved `SValue`.

**Tried.** `probe05.c`, `probe06.c`, and `probe09.c` through `probe14.c` exercised matching and nonmatching member, array, and pointer paths; all judged `same`, without coverage data.

**Open.** `probe09.c` alone produced optimization-dependent diagnostic multiplicity; see `unused_part_begin`.

## `uu_vtop_in_local`

- hash: 5ee6bc60ba
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Says whether the current local lvalue or array lies within a tracked local's frame range.

**Needs.** 1. Both values must be non-symbol stack locals, with an lvalue or array on top.
2. The top offset must lie in the tracked object's positive-size frame interval.

**Checked by.** 1. Lines 314-316 test storage, symbol, lvalue, and array flags.
2. Lines 317-320 obtain the type size, normalize nonpositive sizes, and perform both signed 64-bit bounds tests.

**Tried.** `probe05.c` exercised scalar members, nested arrays, and indices naming the base; `probe13.c` checked pointer subscripts. All judge verdicts were `same` (coverage unavailable).

**Open.** Nothing.

## `unused_part_begin`

- hash: 62d4f7a687
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Begins tracking a local member or array subscript and, for subscripts, pushes a watch for reads of the base in its index.

**Needs.** 1. Tracking must be active and this must not be a replay.
2. The base must be the saved part or a newly mentioned tracked local containing `vtop`.
3. Pointer subscripts must be left to ordinary read tracking.
4. Watch depth must be bounded and every successful push paired with one end.

**Checked by.** 1. Lines 328-329 enforce both gates.
2. Lines 330-335 select the saved or newly mentioned base and propagate `newly_read`.
3. Lines 336-337 reject non-array subscript bases.
4. Lines 338-344 enforce `UU_WATCH_MAX` and push; `unary.c: unary_subscript` calls end only for a nonnull returned base.

**Tried.** `probe05.c` covered member/array reads in indices; `probe09.c` through `probe14.c` varied depth and a following pointer-subscript function. All judged `same`, but coverage was unavailable.

**Open.** In `probe09.c` only (ten-dimensional set-only array followed by `pointer_subscript`), O0 omitted the expected set-but-unused warning and O1/O2/Os each emitted it twice. Ten dimensions alone, eight/nine dimensions with or without that follower, and one dimension with it each warned once at every level; the state interaction remains unexplained and is not a judged `hit`.

## `unused_part_end`

- hash: 95e81b9dbd
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Saves the completed local part unless a subscript's index already read its base, and pops that subscript's watch.

**Needs.** 1. A successful subscript begin must have pushed the watch that end pops.
2. An index hit must leave the base read rather than turning a later store into its first use.
3. Otherwise the saved identity must describe the completed top value.

**Checked by.** 1. Line 351 decrements only for `subscript` with a positive watch count; `unary.c: unary_subscript` pairs calls with nonnull begin results.
2. Lines 351-352 return immediately on a hit.
3. Lines 353-356 save the symbol, stack address, full `SValue`, and first-read flag.

**Tried.** `probe05.c` distinguished plain set-only arrays from bases read in an index; `probe09.c` through `probe14.c` stressed nesting. All judged `same`, without coverage data.

**Open.** Shares the unresolved `probe09.c` cross-function diagnostic anomaly described in `unused_part_begin`.

## `unused_lhs_assign`

- hash: fb1521c584
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Takes a saved local part as assigned when it is still the LHS, otherwise delegates to scalar LHS recognition.

**Needs.** 1. Disabled/replayed or nonmatching parts must use the scalar path.
2. A consumed saved part must not leak into a later assignment.
3. Only a tracked local whose first read was the LHS mention may have its read bit taken back.

**Checked by.** 1. Lines 363-364 implement the fallback.
2. Lines 365-366 save and clear `uu_part.s` before returning.
3. Lines 367-370 check both flags, clear stale `uu_last_sym`, and clear `SYM_UNUSED_READ`.

**Tried.** `probe01.c`, `probe05.c`, and `probe06.c` covered scalar/member assignments, comma assignments, void casts, and nested statement expressions; `probe09.c` through `probe14.c` covered subscripts. All judged `same` (coverage unavailable).

**Open.** The diagnostic-only `probe09.c` anomaly remains open as described above.

## `unused_lhs`

- hash: a31040098f
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Recognizes a just-named, previously unread tracked local being assigned, and temporarily takes back its read mark.

**Needs.** 1. Tracking, first-read state, and a genuine lvalue are required.
2. The exact variable, a symbol-based member, or an in-range stack-local member must match the named symbol.
3. A successful recognition must consume `uu_last_sym` and clear the read bit.

**Checked by.** 1. Lines 381-385 test all gates.
2. Lines 386-402 implement exact identity, symbol identity, and local frame-range checks respectively.
3. Lines 404-405 perform both state changes.

**Tried.** `probe01.c`, `probe05.c`, and `probe06.c` exercised direct, member, constant and variable element assignments and reads on the RHS; warnings were stable and all judge verdicts were `same` (coverage unavailable).

**Open.** Nothing.

## `unused_assigned_to`

- hash: 28f71ed826
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Records an assignment effect and makes a previously unread recognized LHS pending until its value is used or discarded.

**Needs.** 1. Every completed assignment must count as an effect and replace prior pending state.
2. Only an LHS still unread after its RHS may become pending.
3. A pending LHS must be marked read until `unused_discard` proves its value unused.

**Checked by.** 1. Lines 414-416 increment the count, set `UV_ASSIGN`, and clear old pending state.
2. Lines 417-418 test both `lhs` and the read bit, which an RHS mention sets at line 251.
3. Lines 419-420 set the bit and save the pending symbol.

**Tried.** `probe06.c` covered discarded assignments, assignments on a comma RHS, RHS reads, void casts, and statement expressions. All levels agreed; judge: `same`, coverage unavailable.

**Open.** Nothing.

## `unused_assigned`

- hash: a8df7124bd
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Records an assignment for which no tracked LHS was recognized.

**Needs.** None beyond the types.

**Checked by.** None beyond the types; line 426 delegates with null.

**Tried.** No program; trivial.

**Open.** Nothing.

## `unused_void_cast`

- hash: 77c8b70830
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Makes a void cast consume pending assignment state and classify the resulting expression as a value.

**Needs.** 1. The cast must count as a use of an assigned variable rather than leave it pending.
2. Only an actual cast to void may invoke this transition.

**Checked by.** 1. Lines 433-434 clear pending state and set `UV_VALUE`; `unused_discard` later rejects void values at lines 480-481.
2. `unary.c: unary` calls it only under `VT_VOID` at lines 361-364.

**Tried.** `probe06.c` used `(void)(x = 4)` and emitted no set-but-unused or unused-value warning for that statement at any level. Judge: `same`, coverage unavailable.

**Open.** Nothing.

## `unused_comma_end`

- hash: 4deb6e9b8a
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Classifies the final comma RHS and makes the comma expression the most recently completed operation.

**Needs.** 1. Void and volatile-read RHS values must count as effects, not warnable no-effect values.
2. Other RHS values must compare effects against their own starting count and retain their last operation.
3. The enclosing expression must become `UV_COMMA`.

**Checked by.** 1. Lines 441-446 recognize both cases and store `UV_EFFECT`.
2. Lines 447-451 store the effect comparison and `rhs_last`.
3. Line 452 sets `UV_COMMA`.

**Tried.** `probe04.c` covered no-effect left and right operands; `probe06.c` covered assignments and volatile RHS values. Direct warnings were stable at all levels and both judged `same` (coverage unavailable).

**Open.** Nothing.

## `uv_warn`

- hash: 335704df54
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: reports

**Says.** Emits one report-once unused-value warning at the current file and supplied line, keyed by message category.

**Needs.** 1. Repeated parses of one expression must report once.
2. Distinct expression sites with the same category must remain distinguishable.
3. The emitted category must match the message.

**Checked by.** 1. Lines 460-462 route through `uu_first_report` before `tcc_warning_c`.
2. NOTHING: the null-symbol key at line 461 contains only message category, file, and line, with no column or expression identity.
3. Line 461 maps initial `v`, `s`, and `l` to separate kinds and all others (including `r`) to a fourth.

**Tried.** For 2, `probe04.c` put two no-effect statements on one line and two on separate lines, plus two no-effect comma expressions on one line. Every level emitted one warning for the same-line pair and two for the separate-line pair; judge: `same`, no coverage data.

**Open.** The same-line expression-warning collision is confirmed but is not a judged `hit`.

## `unused_discard`

- hash: 756fa781a9
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Handles a discarded expression by retracting an unused pending assignment read and selecting any applicable unused-value diagnostic.

**Needs.** 1. Inactive and replayed parses must not alter state.
2. Only a pending assignment/incdec whose value is actually discarded may lose its read bit.
3. Void, volatile-read, system-header, and warning-disabled expressions must not diagnose.
4. Comma RHS diagnostics must use the saved RHS classification; other diagnostics must use the expression's effect count and last operation.

**Checked by.** 1. Lines 471-472 enforce both gates.
2. Lines 474-477 accept only the three matching top-level shapes and then clear pending state.
3. Lines 478-485 implement all exclusions, including diagnostic snapshots.
4. Lines 486-497 implement the comma and ordinary branches.

**Tried.** `probe01.c`, `probe04.c`, and `probe06.c` covered assignments, commas, volatile reads, void expressions, and nested statement expressions at every level. All judged `same`; coverage was unavailable.

**Open.** Diagnostic multiplicity at distinct same-line sites is limited by `uv_warn`, as recorded there.

## `unused_stmt_expr_end`

- hash: 98a57f1e82
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Saves the parser state of a statement-expression statement whose value may need to be discarded when another statement follows.

**Needs.** 1. Any earlier saved entry must be invalidated even when tracking is disabled or replayed.
2. An active entry must identify the exact value-stack entry and preserve effect, pending-assignment, and comma state.

**Checked by.** 1. Lines 514-516 clear `at` before both early-return gates.
2. Lines 517-524 save `vtop`, the starting and ending effect counts, line, last operation, pending symbol, and both comma fields.

**Tried.** `probe06.c` nested statement expressions and mixed assignments and value computations; it emitted the same warnings at all levels and judged `same` (coverage unavailable).

**Open.** Nothing.

## `unused_stmt_expr_drop`

- hash: 181bc9d594
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.** Replays the saved state for a nonfinal statement-expression statement, diagnoses its discarded value, then restores the surrounding expression state.

**Needs.** 1. Only the exact saved stack entry may be dropped.
2. The saved state must be installed before `unused_discard` and the surrounding effect/last/comma state restored afterward.
3. Read-bit and pending-assignment changes made by the discard must survive.

**Checked by.** 1. Lines 532-534 test identity and invalidate the entry.
2. Lines 530-531 save the surrounding state, lines 535-540 install the saved state and discard, and lines 541-542 restore it.
3. `uu_pending` is deliberately not restored after line 540, and `unused_discard` updates symbol bits directly.

**Tried.** `probe06.c` exercised nested statement expressions, a discarded computed value, and pending assignments. Direct diagnostics agreed at O0/O1/O2/Os; judge: `same`, coverage unavailable.

**Open.** Nothing.

## `unused_declare_local`

- hash: 3a8375c38e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Registers a block-scope variable for the unused/set-but-unused report, or marks it exempt when attribute unused/used/cleanup is present.

**Needs.**
1. Replays, system headers, anonymous syms are skipped (L551, L558).
2. A sym is tracked once (L558 TRACK flag).
3. Exempt attribute sets OK before TRACK test (L553-556).

**Checked by.**
1. L551, L558
2. L558
3. L553

**Tried.**  Programs a.c, d.c (diag, same): unused locals and attribute unused behave.

**Open.**  Open: none known.

## `uu_pline_add`

- hash: 07cd6d6128
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends one (func, token, line, sys) record to a growable array.

**Needs.**
1. none beyond the types

**Checked by.**
1. -

**Tried.**  a.c, c.c, d.c, e.c ran 10 of 10 lines (same).

**Open.**  nothing

## `unused_param_line`

- hash: ae019fad89
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a parameter's line into the pending list, restarting it when FIRST.

**Needs.**
1. The pending list is that of the declarator whose body follows.

**Checked by.**
1. NOTHING beyond the caller's depth test (declarator.c: func_param_decl_depth == 1)

**Tried.**  c.c: a function-pointer parameter with its own parameter list (nested list at depth 2) does not disturb the lines of the outer unused parameters (same).

**Open.**  Open: K&R and nested-declarator forms not run.

## `unused_params_bind`

- hash: 5b904152b0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Moves the pending parameter lines onto the permanent list tagged with FUNC and clears the pending list.

**Needs.**
1. Pending list belongs to FUNC's declarator.

**Checked by.**
1. decl.c: caller, right after the declarator

**Tried.**  c.c, a.c (same).

**Open.**  Open: none.

## `unused_param_decl_line`

- hash: 4d165bedbc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the line of parameter V of FUNC, newest record first, or 0.

**Needs.**
1. none beyond the types

**Checked by.**
1. -

**Tried.**  e.c (verifier; -Wshadow on parameters hiding globals, check_shadow_params in symtab.c:1380 is the caller): 4 of 5 lines, warnings on the right lines (same).

**Open.**  nothing

## `unused_param_decl_sys`

- hash: 53fca5f656
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the system-header flag of parameter V of FUNC, newest record first, or 0.

**Needs.**
1. none beyond the types

**Checked by.**
1. -

**Tried.**  e.c (verifier, -Wshadow, symtab.c:1385): 4 of 5 lines (same); the system-header case (614) not run.

**Open.**  nothing

## `unused_params_begin`

- hash: 3955958c60
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Registers the parameters pushed between local_stack and PARAMS_END for unused/set-but-unused reports, with the line of their declaration.

**Needs.**
1. Only names that are parameters of FUNC's type are tracked (L633-636).
2. Exempt params are skipped (L637).
3. Line comes from the record of the same FUNC (L639-644), else the current line.

**Checked by.**
1. L633-636
2. L637
3. L639-644

**Tried.**  c.c: multi-line parameter list with function-pointer parameter gives right lines; a.c unused parameter (same).

**Open.**  Open: records are searched by (func, v) only, so two definitions of the same Sym func are not distinguished; not run.

## `unused_sym_popped`

- hash: 6b337e8b1e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  On scope end, removes the tracked local from the list and warns about unused, unused-typedef or set-but-unused ones once.

**Needs.**
1. The record is found by Sym (L660-664).
2. Exempt and referenced syms are not reported (L670, L678, L687).
3. Each declaration is reported once (uu_first_report).

**Checked by.**
1. L660-664
2. L670, L678, L687
3. L674, L680, L689

**Tried.**  a.c, b.c, d.c. Observation: uu_first_report keys on kind+name+file+line, so two unused same-named variables on one line (macro D(x) D(x), or '{int x;} {int x;}') give ONE warning where gcc gives two (a false negative, run with armv8m-tcc -Wunused-variable on b.c). The judge cannot count warnings, so no hit was available and no NAME.md was written. Verifier: b.c is judged o0 only because b.c has no `// expect-warning` on line 5 (gcc and clang also warn there); b2.c, the same program with the comment, is same: the judge cannot count two warnings on one line.

**Open.**  Open: the dedup collision above; deliberate (once per declaration) so not filed.

## `unused_declare_typedef`

- hash: 8a2bf81e98
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Registers a block-scope typedef for -Wunused-local-typedefs, or marks it exempt on attribute unused.

**Needs.**
1. Skipped in replays, system headers, anonymous names (L701-702).

**Checked by.**
1. L701-702

**Tried.**  d.c: unused local typedef warned (same).

**Open.**  Open: none.

## `unused_declare_static`

- hash: 29a9f2b775
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Registers a file-scope static (function or variable) for the end-of-unit unused report.

**Needs.**
1. Tracked once and not in system headers (L716).

**Checked by.**
1. L716

**Tried.**  c.c ran 4 of 5 lines (static callbacks cbf/cb1, used, so no warning; same); line 717 and an unused static were not run.

**Open.**  Open: no program with an unused file-scope static run.

## `unused_label_defined`

- hash: 05b65f5ea2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Registers a defined label for -Wunused-label, or marks it exempt on attribute unused.

**Needs.**
1. Replays and system headers skipped (L725, L732).
2. Tracked once (L732).

**Checked by.**
1. L725, L732
2. L732

**Tried.**  a.c unused label, d.c address-taken label (same).

**Open.**  Open: none.

## `unused_label_popped`

- hash: 4aa1aad65e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  On label scope end, removes the record and warns when the label was never referenced, used, address-taken or marked -3.

**Needs.**
1. Record found by Sym (L742-746).
2. Referenced/OK/addrtaken labels are silent (L750).

**Checked by.**
1. L742-746
2. L750

**Tried.**  d.c: label whose address is taken by && is silent (same).

**Open.**  Open: s->c == -3 meaning not checked.

## `unused_unit_end`

- hash: d71e94730b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  At unit end, warns about unreferenced file-scope statics, after marking alias targets as referenced.

**Needs.**
1. Alias tokens mark both the named sym and static asm labels referenced (L762-771).
2. Inline, ctor/dtor, volatile, non-main-file const are exempt (L778-791).
3. Each reported once (L798).

**Checked by.**
1. L762-771
2. L778-791
3. L798

**Tried.**  The judge reached only 6 of 37 lines; the static report path was not exercised.

**Open.**  Open: lines 761-805 not run by any program of mine.
