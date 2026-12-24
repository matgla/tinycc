# source/frontend/gen/decl/plain_param.c

## `yasc_pp_arg`

- hash: bfd3d3f1ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records on the followed variable what passing it as argument IDX does: freed (drop param, free/realloc/reallocarray arg 0, dealloc_arg), owned param, or maybe param.

**Needs.**
1. The name test for free/realloc/reallocarray only applies to the real libc functions (agrees with the declared parameter).
2. A `view` parameter sets nothing; a `drop`/`owned` one sets the own flag.
3. sv is a followed variable (pp_find).

**Checked by.**  1. NOTHING.  2. lines 655-662.  3. pp_find (line 652).

**Tried.**  1: `void free(void *view p)` with a local passed to it gives the "owns what it points at" error (out/b1.c), control b2.c none; verification rejected the report: `free` is a reserved library name (C23 7.1.3), redeclaring it with a view parameter is the program's own UB, and the name test is the intended libc rule. Every program a1-b2 is `o0` only because none states its diagnostics (`// expect-...`); the messages are the right ones (a1-a3 real yasc errors, b2 only the redundant-`view` warnings).

**Open.**  Parameters themselves never got the "say owned or view" error in my programs (view by default); only locals exercised. `__builtin_` prefix and user `__builtin_free` not tried.

## `yasc_pp_store`

- hash: 23f34e6ed6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  On vstore, updates alias/const-source/own-source/maybe-source facts of a followed destination, or marks a followed value stored where it outlives the call.

**Needs.**
1. dst/val resolve to the right followed entries (pp_find, pp_find_dst).
2. A store into a place outliving the call marks STORED; a store into a local doesn't.
3. alias_of is reset when the variable gets a non-followed value.

**Checked by.**  1. pp_find/pp_find_dst. 2. lines 704-710 (VT_LVAL, LOCAL/LLOCAL, VT_SYM tests). 3. line 686.

**Tried.**  Store into global (a2.c f7), through out pointer (f9): reported by other checks as errors, the pp error itself not observable for params. Alias reassign `q = r; free(q)` not isolated (a1 stopped on other errors).

**Open.**  Store into a local struct member / array element of a followed value returned or kept (dst->sym NULL falls through silently); not exercised.

## `yasc_pp_return`

- hash: f3b8e31d06
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks the followed variable returned as owned.

**Needs.**  1. sv is a followed variable (pp_find). 2. The function's result is owned (caller block.c:1012).

**Checked by.**  1. pp_find. 2. block.c: the `type_yasc(&func_vt) & YASC_OWNED` test.

**Tried.**  out/c1.c (verification): `q = malloc(4); return q;` in an owned-result function; all 5 lines ran, the expected errors, same at every -O. Parameters are views by default now and are not followed, so only locals reach it.

**Open.**  `return c ? p : q` not followed (i<0), by design.

## `pp_null`

- hash: 8f4acdc967
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a plain constant zero value.

**Needs.**  none beyond the types.

**Checked by.**  line 735.

**Tried.**  a1, a2, b1, b2, c1 (both lines ran).

**Open.**  nothing.

## `yasc_pp_compare`

- hash: 009a4bba14
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For ==/!= of a followed variable against constant null, marks it NULLTEST (maybe).

**Needs.**  1. Exactly one operand is null constant, the other a followed variable. 2. Only EQ/NE (caller op.c:902).

**Checked by.**  1. pp_null and pp_find. 2. op.c: the `op == TOK_EQ || op == TOK_NE` test.

**Tried.**  a2.c f5 `p == nullptr` on a parameter does NOT reach it (parameters are not followed: yasc_pp_compare ran no line in a1/a2). out/c1.c (verification) `q == nullptr` and `nullptr != q` on a local: all 9 lines ran, same. `!p`/`if (p)` not checked.

**Open.**  `p < 0`-style comparisons ignored by design.

## `yasc_pp_declarator`

- hash: 1459efc461
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Matches each unreported HELD parameter entry to its idx-th parameter in DEF's list and attaches DEF; else reports it.

**Needs.**  1. def is the function type of a definition, NULL otherwise
2. idx-th parameter of def is the entry's parameter (name token agrees)
3. spilled parameter lists are read through sym_first

**Checked by.**  1. decl() callers (decl.c)
2. line 428 (p non-NULL, idx>=0, tok equal)
3. line 426 sym_first

**Tried.**  425-431 ran in no program (b1, q1 same; a1/c1 are o0, so no lines counted). a1, a2, c1 are o0 (not bugs): their expect-error texts follow plain_param.c's header comment (a parameter's plain pointer: "say owned or view"), stale since parameters are views by default; tcc gives the current rules' errors ("the parameter 'p' owns nothing", "'q' owns what it points at, say owned"), and a1's f5 (line 12) is not reached because of -fmax-errors=8 (alone it is reported).

**Open.**  Declarator forms with old-style (K&R) lists and variadics not tried.

## `yasc_pp_rekey`

- hash: 835362d934
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Moves entries held for the last declarator's type to the symbol's final function type TO.

**Needs.**  1. pp_last_def is the type the entries were attached to
2. TO is the type the body will be begun with (sym->type.ref)

**Checked by.**  1. line 445 compares with pp_last_def, cleared at 447
2. NOTHING (decl.c caller)

**Tried.**  b1 h1 (prototype then definition with other names): same, 445-446 not run. a1 f5 never reached (o0, -fmax-errors=8).

**Open.**  Redeclarations where decl() copies the type twice not tried.

## `yasc_pp_waiting`

- hash: f667865ba0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when a HELD entry waits for the body of function type DEF.

**Needs.**  1. entry.def is rekeyed to the type decl.c passes

**Checked by.**  1. line 454 (after yasc_pp_rekey)

**Tried.**  b1, q1: same, 454-455 not run; c1 is o0 (stale expectations, see yasc_pp_declarator).

**Open.**  nothing

## `yasc_pp_body_begin`

- hash: cb0296acb7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks the parameter symbols, turns the entries waiting for SYM's type into BODY entries (resolving the local Sym) and moves them last; returns the mark.

**Needs.**  1. entries of sym->type.ref are HELD with def set
2. entries of other state keep their order and sit before the mark
3. sym_find(tok) finds the parameter in scope
4. nested bodies: outer entries stay below the mark

**Checked by.**  1. line 475
2. lines 481-487 (stable memmove)
3. caller: function.c after params are in scope
4. lines 482, 488 (only non-TAKEN entries move; mark = j)

**Tried.**  b1, q1: same (474-478, 481-491 not run). a1, a2, c1 are o0 on stale expectations (see yasc_pp_declarator); their actual reports (a2 g1 shadowing `p`) are on the right lines and names.

**Open.**  Bodies parsed in a nested way (GNU nested functions, inline expansion) not tried.

## `yasc_pp_body_end`

- hash: cc2e3ca1ef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Ends the body and reports and drops every entry from the mark.

**Needs.**  1. mark is yasc_pp_body_begin's for this body

**Checked by.**  1. function.c passes pp_mark; line 499 guards a mark beyond pp_nb

**Tried.**  b1, q1: same.

**Open.**  nothing

## `yasc_pp_recover`

- hash: b836c406ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  After an error, drops local-declarator entries (body) or reports entries of no definition (file scope).

**Needs.**  1. body flag tells where the error happened
2. entries of a body left by the error are not kept

**Checked by.**  1. recover.c r->body
2. NOTHING at body!=0: entries in BODY state stay for the end

**Tried.**  q1 d3 (`int x = ;` in a body): same, body path 515-518 not run (no unnamed held local).

**Open.**  Error inside a body then following definition with the same names.

## `yasc_pp_finish`

- hash: a4e96dbd39
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reports whatever is left and frees the table.

**Needs.**  1. nothing HELD remains unreported

**Checked by.**  1. line 537 pp_flush(0,-1)

**Tried.**  b1/a1 ran it; no leftover reports.

**Open.**  nothing

## `pp_same_local`

- hash: 0b25869d88
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Compares vreg when known else frame offset.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  nothing needed (trivial)

**Open.**  nothing

## `pp_unsafe`

- hash: b6dc1cfb64
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether SV is the value recorded for the current unsafe(expr).

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  nothing needed (trivial)

**Open.**  nothing

## `pp_find`

- hash: 27ed5605dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Newest BODY/ALIAS entry whose local is the SV's symbol, or -1.

**Needs.**  1. SV is an lvalue of pointer type of that symbol
2. the Sym is not a reused one (vreg/offset compared)
3. not an unsafe value

**Checked by.**  1. line 565-566
2. line 570 pp_same_local
3. line 566 pp_unsafe

**Tried.**  q1 d2 alias chain o -> q -> s freed: same (each local named on its line).

**Open.**  Reused Sym with equal offset and vreg -1 (non-register local) in a popped scope: not tried.

## `pp_find_dst`

- hash: 8705d23482
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Entry a store goes to: by symbol, or by slot for an initializer.

**Needs.**  1. dst names only the local slot
2. same-slot test distinguishes locals

**Checked by.**  1. lines 581-586 + pp_same_local
2. is_local test line 585

**Tried.**  b1, q1 initializers: same.

**Open.**  Slot reuse across sibling scopes not tried.

## `pp_by_id`

- hash: e91a34ec90
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Newest live entry with id, or -1.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  nothing needed (trivial)

**Open.**  nothing

## `pp_set_via`

- hash: bb7aab70bc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records why an entry owns / may be null and carries it to the entry it aliases (depth 8).

**Needs.**  1. alias_of resolves to a live entry
2. chains are bounded
3. first reason is kept

**Checked by.**  1. line 611 j>=0, j!=i
2. line 608 depth<8
3. lines 602, 604

**Tried.**  q1 d2 two-step alias (free(s) carried to q: "frees 'q' through 's'"): same.

**Open.**  Alias cycles through a reused id not tried.

## `pp_set`

- hash: 5a5de92dff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  pp_set_via with no via and depth 0.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  nothing needed (trivial)

**Open.**  nothing

## `yasc_pp_defer_addr`

- hash: b8893cb69b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  When SV is `&local` of a followed local pointer, notes it as a null source, stores MSG for the end of the body and returns 1.

**Needs.**  1. SV is the address (not lvalue) of that local's own pointer
2. entry is the same local
3. only the first message is kept

**Checked by.**  1. line 630-631
2. line 634-635
3. line 638

**Tried.**  q1 d1 (`char *p = &c; put(&p)` to `inout char *? *`): same, the message is said at its line.

**Open.**  Address of a local pointer passed with a null store through it.

## `pp_count`

- hash: 8be3d967c2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Recomputes yasc_pp_live (BODY/ALIAS entries) and yasc_pp_binding (named LHELD entries) from pp[0..pp_nb).

**Needs.**  none beyond the types (trivial: a pure recount; every caller that changes pp_nb or a state calls it).

**Checked by.**  line 129-134 itself.

**Tried.**  Nothing needed.

**Open.**  Whether every place that sets a state (outside this function group, e.g. BODY -> ALIAS elsewhere in the file) calls pp_count afterwards: not read.

## `pp_new`

- hash: 6d115e529e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends a zeroed entry (line, state, idx -1, fresh id) after growing pp by doubling, and returns its index.

**Needs.**
1. pp_nb <= pp_cap, so the slot exists after the grow check.
2. Callers do not hold a pointer into pp across the call (realloc moves it).

**Checked by.**
1. line 139-140: grows exactly when full; nb only grows through here.
2. yasc_pp_hold and yasc_pp_hold_local index by the returned i (comment "pp may move").

**Tried.**  A declaration with 10 plain-pointer locals on one line (growth past 8): all reported. j1.c under the judge: same.

**Open.**  nothing

## `pp_unnamed_error`

- hash: ba04a3c0f6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Emits the "plain pointer ... for '<type>'" error of entry i.

**Needs.**  none beyond the types (a report; a missing one is a missing diagnostic, see callers).

**Checked by.**  NOTHING needed.

**Tried.**  Local fn decl `char *f1(void);` and local `typedef char *t1;` (a2.c, direct compile; the judge rejects a2.c: yasc without `// expect:`): one error each, as intended. d1.c (diag mode, `typedef char *t1;` with expect-error): same, 3 of 3 lines ran.

**Open.**  nothing

## `pp_fixits`

- hash: 9c82b51b90
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Registers the fix-it (keyword after the '*', or `const *kw` replace) and an alternative at `*name` for entry i.

**Needs.**
1. `fix` (32 bytes) holds "const *?owned " (max ~15 bytes): fits.
2. pp_alt_word / pp_alt_text sizes hold `*name` and `const *kw name`: depend on identifier length.

**Checked by.**
1. snprintf truncates, no overflow.
2. snprintf bounds by sizeof; a very long name only truncates the alternative (cosmetic).

**Tried.**  d2.c (diag mode: a plain local given an owned result and passed to an owned parameter): same, 7 of 8 lines ran (not 170, the name is always set there). Not exercised with long names.

**Open.**  Sizes of pp_alt_word/pp_alt_text are declared elsewhere (not read); truncation would only give a wrong suggestion.

## `pp_report_deferred`

- hash: 91f1f10d54
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Emits the deferred lifetime warning of entry i when SAY, then frees and clears it.

**Needs.**  none beyond the types (free(NULL) is fine; cleared so a second call is harmless).

**Checked by.**  lines 180-181.

**Tried.**  Judge j1.c ran lines 180-181 (not 179, no deferred message).

**Open.**  Who sets defer_msg and defer_line (not in this group).

## `pp_flush`

- hash: a77e48a6da
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stable-sorts entries FROM.. by line, reports those in STATE (any if -1), keeps the rest compacted, and recounts.

**Needs.**
1. from <= pp_nb (callers guard `mark < pp_nb`).
2. The sort is stable and keeps the entry bytes intact (struct copy).
3. pp_report does not realloc pp while the compaction loop runs.
4. Kept entries keep defer_msg ownership (no double free / leak).

**Checked by.**
1. declarator-side callers: line 499 `if (mark < pp_nb)`; other callers not read.
2. line 276 `pp[j-1].line > t.line` strict: stable; copy by value.
3. pp_report only calls diagnostics and tcc_ir_lt_silence: no pp_new.
4. The struct is moved by value; the freed ones are only reported entries.

**Tried.**  a2.c / a6.c: several entries on the same line plus a nested statement-expression local: reported in order, no crash.

**Open.**  Other callers of pp_flush with a nonnegative state were not read.

## `yasc_pp_hold`

- hash: a24c7dac84
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Records a HELD entry for a function parameter's own plain pointer, spelled from TARGET, and returns 1.

**Needs.**  none beyond the types (always waits; the caller gates on param==1 and depth 1).

**Checked by.**  declarator.c: yasc_plain_error (func_param_decl_depth == 1).

**Tried.**  a2.c `int h(char *, char *p2, char *)`: no error, as the view default says -- but yasc_pp_hold never ran: its only call (declarator.c:782) needs param == 1, and the only caller that reaches it with a parameter (declarator.c:1759-1760) passes `(td & TYPE_PARAM) ? 0 : ... ? 2 : 0`, never 1 (lines 833 and 851 pass 0). No judged program ran it (verification, 2026-12-10).

**Open.**  unreachable: dead code. Its only call is yasc_plain_error (declarator.c:782) under `param == 1`; yasc_plain_error's three callers pass 0 (declarator.c:833, 851) or `(td & TYPE_PARAM) ? 0 : ... ? 2 : 0` (declarator.c:1759-1760), never 1 (rechecked 2026-12-10). Dead since parameters' plain pointers became implicit views.

## `yasc_pp_hold_local`

- hash: 365f4c8ab5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  A local declarator's own plain pointer waits as LHELD (is_local); an earlier unnamed LHELD of the same declarator (inner level) is said first; returns 1, or 0 outside a body / in an inline expansion.

**Needs.**
1. The previous unnamed LHELD entry belongs to this declarator (not an older, finished one).
2. Returning 0 outside a body makes the caller report immediately.
3. The entry is later resolved by yasc_pp_local_end (named or said).

**Checked by.**
1. yasc_pp_local_end resolves every unnamed LHELD from its mark before the declaration ends; so none leaks from an earlier declarator.
2. line 304.
3. decl.c: yasc_pp_local_begin/end pair around each declarator.

**Tried.**  a2.c-a6.c: `char **pp`, `char *a[2], *b`, a statement-expression declarator inside an array bound; each gave the expected single error or none (direct compiles; the judge rejects a2-a6: yasc without `// expect:`). a1.c (judge: o0) is not a compiler bug: the program has no expect comments, yet in yasc `char *p = malloc(n)` is a plain pointer that owns (errors by design) and f has no previous prototype; the judge's -O0 text (implicit malloc/free) comes from the default include path, whose rootfs .ymi files were built for another float ABI (fabi1) -- an environment artifact. d1.c, d2.c (diag mode): same.

**Open.**  A declarator abandoned by a syntax error between hold and end (core/recover.c): left to yasc_pp_recover, not read.

## `yasc_pp_local_begin`

- hash: fbad74ca31
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets the local-declarator flag, clears the view line and returns the entry mark.

**Needs.**  none beyond the types. (Observation: a nested declarator in an array bound clears yasc_pp_local_decl and view_line of the outer one at its end; a3/a5 showed no wrong diagnostic from it.)

**Checked by.**  line 321-323.

**Tried.**  a5.c, a6.c with a statement expression in a declarator bound and in an initializer.

**Open.**  Whether the outer declarator's own `view` redundancy check is lost after a nested declarator reset yasc_pp_view_line (only a missed -Wredundant-view; not tried).

## `yasc_pp_local_end`

- hash: 9752bc32ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Clears the local flag; unnamed LHELD entries from MARK are named TOK if KEEP and TOK is a real identifier, else said and dropped; recounts.

**Needs.**
1. Every unnamed LHELD from mark belongs to this declarator.
2. When not keeping, the pointer is reported, never silently dropped.
3. Compaction keeps order of the rest.

**Checked by.**
1. mark taken in local_begin before the declarator.
2. lines 337-340: error on !keep, tok < TOK_UIDENT, SYM_FIELD.
3. lines 344-346 in place compaction, i >= j always.

**Tried.**  a2.c: local function decl, local typedef reported once each; static/extern locals: no error (views); a6.c names p, z, w and reports all three; judge j1.c: lines 339-340 did not run in the judge but the a2.c direct compile ran them.

**Open.**  Several declarators sharing one declaration with a typedef (`typedef char *a, *b`) not tried.

## `yasc_pp_redundant_view`

- hash: 140bfedf5e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Warns -Wredundant-view and offers the drop fix-it when a local's own pointer wrote a lone `view`.

**Needs.**  none beyond the types (a warning; a miss or false hit is cosmetic). Clears yasc_pp_view_line on every call.

**Checked by.**  line 357-359.

**Tried.**  Judge ran lines up to 358 only (no `view` written); warning path not driven.

**Open.**  The warning path 359-362 was not exercised.

## `yasc_pp_local_bind`

- hash: d529cef1f5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Binds the newest LHELD entry named like SYM to it: BODY state, sym, vreg, c, ptr_local; marks an implicit view; recounts.

**Needs.**
1. The newest matching LHELD entry is this variable's (not a shadowed or earlier one).
2. sym->vreg is valid at this moment.
3. ptr_local tells a pointer from an array of pointers.

**Checked by.**
1. Scan from the end, break on first match; an earlier same-name entry would already be BODY.
2. NOTHING here (comes from the caller in decl.c; not read).
3. line 375.

**Tried.**  j1.c: all 13 lines ran, no difference; a6.c: three names bound.

**Open.**  Whether sym->vreg is final at bind time (vreg may be reassigned for address-taken locals: not read).

## `yasc_pp_held_array`

- hash: f197869a23
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the last entry is a local that is an array of plain pointers (BODY non-ptr, or a named LHELD).

**Needs.**  The last entry is the one just made (aggregate init directly follows its declarator).

**Checked by.**  NOTHING (relies on decl order).

**Tried.**  a3.c / a4.c: `int *a[2] = {&x,&x}` gave no stray null error; a plain-pointer array with nullptr initializers is not a hit candidate (diagnostics only).

**Open.**  A nested declarator inside the array initializer that pushes another entry would make pp[pp_nb-1] a different one: not tried.

## `yasc_pp_name`

- hash: 17aa86b238
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Names the unnamed HELD entries of parameter IDX since MARK with TOK (0 if TOK is not an identifier) and sets idx.

**Needs.**  Entries from mark with idx < 0 belong to this parameter.

**Checked by.**  Each parameter's own call sets idx, so later parameters skip it (idx >= 0).

**Tried.**  a2.c `int h(char *, char *p2, char *)`: no errors. No judged program ran it: it is called (declarator.c:315-316) only when the entry count changed while a parameter was read, and its loop only acts on PPS_HELD entries, which only yasc_pp_hold makes (dead, see there); local holds need !func_param_decl_depth (declarator.c:786).

**Open.**  unreachable: its only call (declarator.c:315-316) needs a pp entry made while a parameter is read, and its assignment needs a PPS_HELD entry. PPS_HELD comes only from pp_new in yasc_pp_hold (plain_param.c:294), which is dead (see there). The other creators cannot run inside a parameter list: yasc_pp_hold_local (plain_param.c:311) is gated by `!func_param_decl_depth` at declarator.c:786, and PPS_ALIAS (plain_param.c:714, yasc_pp_store) is made by a store in a function body.

## `yasc_pp_mark`

- hash: 65e349c599
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns pp_nb.

**Needs.**  none beyond the types.

**Checked by.**  trivial.

**Tried.**  nothing.

**Open.**  nothing

## `pp_report`

- hash: c92ec2983a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Reports the postponed yasc plain-pointer ownership error and fix-it (or emits/drops its deferred inner-nullability diagnostic) for entry `pp[i]` and silences downstream flow checks on errored local pointers.

**Needs.**
1. `PPS_ALIAS` entries emit only any deferred warning and never emit a plain-pointer error.
2. A local pointer (`PPS_BODY && is_local && ptr_local && name`) not owned by the body (`!(f & PP_OWN)`) defaults to `view`, emits any deferred warning via `pp_report_deferred(i, 1)`, and emits no error.
3. Errored `PPS_BODY && is_local` entries silence `lifetime.c` via `tcc_ir_lt_silence(tcc_state->ir, pp[i].local_vr)` and drop any deferred message (`pp_report_deferred(i, 0)`).
4. Note formatting in `pp_note` selects the right `own_what` / `maybe_why` / `via` / line / `const` / `kws[k]` without overflowing `pp_note` when `name` or `via` is long, and passes valid fix-it strings to `pp_fixits`.
5. `pp[i].tok` is resolved via `get_tok_str` only when nonzero, falling back to `pp_unnamed_error(i)` when NULL.

**Checked by.**
1. Lines 188-192.
2. Lines 196-200.
3. Lines 202-205.
4. Lines 215-258; every append to `pp_note` checks `n < (int)sizeof pp_note` before indexing `pp_note + n`.
5. Lines 186, 208, 260-265.

**Tried.**
- `out/t_pp_clean.c` (`same`, 42/52 lines): exercises `pp_report_deferred(i, 1)` on a view local (`loc_def`), `PPS_ALIAS` (`al`), `PP_OWNPARAM` + `own_via` + `PP_NULLTEST` + `maybe_via` (`loc_via`), `PP_FREED` (`loc_fr`), `PP_STORED` (`loc_st`), `PP_RETURNED` + `PP_MAYBEARG` (`loc_ret`), and `tcc_ir_lt_silence`.
- `out/t_pp_local.c` and `out/t_pp_only.c` (`o0` due to co-emitted `assign_check` errors on the same line): observed line 240-244 (`PP_OWNSRC` + `PP_MAYBESRC` on `loc_mb` / `loc`) and `loc_nn` (`PP_OWNSRC` + `PP_NULLTEST` on separate lines).
- Lines 210, 236-239, 262-265 (`PPS_HELD`, `!ptr_local`, `!name`) are unreachable since `declarator.c:1631,1699` marks parameters and local pointer array elements as `YASC_VIEW` before `yasc_plain_error`.

**Open.**
- Nothing.
