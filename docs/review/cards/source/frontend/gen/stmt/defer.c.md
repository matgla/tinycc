# source/frontend/gen/stmt/defer.c

## `defer_settle_return_value`

- hash: 2f7859ac23
- status: draft
- report: defer-return-assignment-value-reads-variable-after-defers.md, cleanup-attribute-runs-before-return-value-is-read.md, vla-complex-return-loses-imaginary-part.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** When a defer is pending, rewrites the return operand on `vtop` into a value the deferred code cannot change.

**Needs.**

1. Every pending entry that runs user code (defer, errdefer, cleanup attribute) makes `pending` true.
2. The walk covers every scope that `leave_scope(root_scope)` will leave, also inside an inline expansion.
3. A scalar lvalue operand is read before the defers.
4. A non-lvalue operand does not name storage (a variable's vreg) that a defer can write.
5. Pending compare flags or jump chains are turned into 0/1 before the defers emit code.
6. A struct or `_Complex` lvalue is copied whole into a slot nothing in the defer bodies reuses.
7. A struct or `_Complex` non-lvalue cannot be changed by a defer.
8. The early LOAD gets the right width and value for bitfield, packed, volatile and 64-bit operands.

**Checked by.**

1. defer.c:241 for defer and errdefer; cleanup attribute: NOTHING (report).
2. defer.c:240; call.c:3183 and cleanup.c:210 set `root_scope`.
3. defer.c:266-276.
4. NOTHING (new report).
5. defer.c:265.
6. defer.c:254-261; `get_temp_local_var` skips slots named on the vstack (load.c:68-75).
7. NOTHING.
8. defer.c:274; bitfields are extracted earlier by `gen_assign_cast` (block.c), an observation from the runs.

**Tried.**

- 4: broken: `return v = y;`, `return v += 1;`, and an inlined parameter. Right: `++v`, `v++`, `+v`, `v + 0`, `v * 1`,
  `?:`, comma, statement expression, global target, non-inlined `int` parameter target. Programs: `defer-return-assign-min.c`, `r.c`, `v.c` (o0), `defer-return-assign.c`, `s4.c` `u1` (hit), all in defer-return-assignment-value-reads-variable-after-defers.md.
- 7: `return z = w;` for struct and `_Complex float` parameters, struct call results with struct calls in the defer: same.
- 2: nested loop scope with two defer levels, `static inline` with defers: only the item 4 hit.
- 6: struct and `_Complex` lvalues, `k ? s : gs`, defers making struct temps: same.
- 8: signed, unsigned, 40-bit and `_Bool` bitfields, packed `int` and `long long`, `volatile int`: same.
- 5: `x > y`, `x && y`: same.
- errdefer / error union with `int` payload: same (lines 269-276 did not run there).

**Open.** `-b` (`CLEANUP_BCHECK`) and `-fsanitize` builds were not run. Running out of the 8 temp slots was not tried.
`_Complex` assignment to a local (not a parameter) as the return operand was not tried.

## `defer_body_active`

- hash: a8c1486a8b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True while the code being parsed is a defer body at the current inline-expansion level.

**Needs.**  none beyond the types.

**Checked by.**  trivial: false means no check, so errors are only missed (it guards try/errdefer-in-defer errors).

**Tried.**  -

**Open.**  a2.c/e1.c: try inside an inlined callee of a defer body is not rejected, as intended.

## `defer_capture`

- hash: 2124a799ef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Saves the tokens of the statement after `defer` (a braced block or one expression statement to its `;`) and drops the lookahead token.

**Needs.**  1. nesting is tracked so the end is the matching `}` or a top-level `;`
2. the lookahead is not part of the body and its #pragma pack replays are applied live
3. pp_pragma_capture is restored on every exit
4. control-statement keywords without braces are refused

**Checked by.**  1. lines 75-83 (level on ( [ {)
2. lines 86-92
3. lines 64, 69, 85; tcc_error longjmps after the restore
4. line 54

**Tried.**  Ran a1.c, a2.c, e1.c (braced, expression, statement-expression, nested loops in bodies): a1.c, e1.c same; a2.c o0 only through its `static int cnt` in a body (defer-static-local-per-copy.md), every other line correct. Lines 55, 64-65, 69-70, 83, 89-91 not reached.

**Open.**  pack-in-lookahead (89-91) and EOF paths not run.

## `defer_stmt`

- hash: 158c0cfcf9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Registers a defer/errdefer entry in the current scope with its captured body, after refusing a defer directly in a switch body and an errdefer in a defer body.

**Needs.**  1. defer directly in a switch body is refused
2. errdefer inside a defer body is refused
3. the entry is linked to the scope with prev_tok = local_stack so the body binds names visible at the defer

**Checked by.**  1. line 104
2. line 106 (defer_body_active)
3. lines 114-117

**Tried.**  a1/a2/e1 run the normal path; lines 105-107, 113 not reached.

**Open.**  The body is compiled per exit, so a `static` in it is duplicated: new bug defer-static-local-per-copy.md (cause is in defer_replay).

## `defer_hide_later_names`

- hash: 9208f2ffe8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rebinds every named symbol (and struct tag) declared after SINCE to what it shadowed, returning the saved bindings.

**Needs.**  1. only symbols newer than SINCE are hidden
2. anonymous and field symbols are skipped
3. each hidden name goes back to its prior binding (s->prev_tok)
4. the saved list lets restore undo in the right order

**Checked by.**  1. line 133
2. line 136
3. lines 147, 152
4. lines 143-154 with defer_restore_names

**Tried.**  a1.c: later local shadowing a global, later struct tag and typedef shadowing in an inner scope: the body saw the outer bindings.

**Open.**  Repeated later redeclarations of one name in nested blocks, and labels/enums, not run.

## `defer_restore_names`

- hash: 6a4527c5f2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Puts the saved bindings back, newest saved last, and frees the list.

**Needs.**  1. restore in reverse order of hiding
2. h is freed exactly once

**Checked by.**  1. line 163
2. line 170; caller defer_replay line 207

**Tried.**  a1.c exercises it (tag and ident branches; line 166 missed).

**Open.**  nothing

## `defer_replay`

- hash: d2856bf2fa
- status: draft
- report: defer-static-local-per-copy.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Compiles one copy of a defer body at the current point with names declared after the defer hidden, break/continue disabled and state saved/restored.

**Needs.**  1. names, tok/tokc, nocode_wanted, bsym/csym, warn_none, defer_body_level, cleanup_error_exit are restored after the body
2. later names are hidden
3. an error in the body ends only this copy
4. each copy of a body is independent of the others

**Checked by.**  1. lines 199-207
2. line 178
3. line 197 (replay_body_recovering)
4. NOTHING for statics

**Tried.**  a1/a2/e1: return paths, nested defers, loops with break/continue in the body, inlined callees with defers/errdefers: correct (a1.c, e1.c same). Static in body: out/s1.c and out/a2.c (o0) show one object per copy (defer-static-local-per-copy.md).

**Open.**  errors in the body not run.

## `defer_free_entries`

- hash: 03df41a9c2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the body strings of entries FROM..TO, compiling an errdefer that no error exit replayed once with nocode_wanted so its errors still show.

**Needs.**  1. only defer entries (type.t != 0, defer_str set) are touched
2. unreplayed errdefers are checked once
3. strings freed once

**Checked by.**  1. line 216
2. line 218
3. line 225 sets defer_str NULL

**Tried.**  e1.c: errdefer replayed (error path) and not replayed (success path) both correct; lines 220-222 not reached by the judge counts.

**Open.**  nothing
