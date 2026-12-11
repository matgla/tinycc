# source/frontend/gen/stmt/cleanup.c

## `try_inline_cleanup_call`

- hash: 7a4f7325d2
- status: draft
- report: inline-alloca-body-in-caller-frame.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  Returns 1 after expanding the body of the cleanup function `fs` in place of the call `fs(&*vs)` at this
scope exit: the argument is bound to a fresh frame slot as the body's one parameter, the body's `return`s are joined
at the end of the expansion and the caller's parser state is restored; returns 0, and the caller emits an ordinary
PARAM/CALL, whenever the body is not one it may replay.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. Code is being generated for a function body, not a constant expression or a `sizeof` operand.
2. `fs` is a function with a prototype and `vs` is the variable whose scope ends; both are non-null.
3. `fs`'s body is one that may be replayed as tokens elsewhere: saved for this `Sym *`, small, no loop in an
   expression context, no `__builtin_apply_args`/`setjmp`/`longjmp`.
4. The body has no `static` local and no `__func__`/`__FUNCTION__`.
5. Every free name of the body -- object, function, typedef, tag, enum constant -- binds as it did where the body was
   defined; nothing in the caller's scopes shadows it.
6. `fs` returns void, so no result has to be bound to the call.
7. `fs` is not a GNU nested function, which reads its parent's frame through a static chain.
8. `fs` has exactly one parameter, of a type a single STORE can bind: a scalar or a pointer, named, not complex, not
   a struct, not a variably modified type.
9. `fs` is not weak and has a real definition in this unit, so the call the expansion replaces and the call it
   declines are the same function.
10. The parser is not reading `fs`'s own token stream while expanding it (a body that cleans a variable with itself).
11. The argument is the address of `vs` and reaches the parameter's slot before the body's first statement.
12. The body's `return`s and internal jumps all end inside the expansion, and no jump of the caller lands in the
    middle of it.
13. The caller's reachability state and parser state (`nocode_wanted`, `func_vt`, `rsym`, `funcname`, `root_scope`,
    labels, value stack, local scope) are the same after the expansion as before it.
14. The expansion must not recurse without bound: a body that cleans a variable of its own body with another cleanup
    function, or with itself under a second name.
15. The body must not build a frame of its own: `alloca`, `__builtin_alloca`, `__builtin_frame_address`.
16. The frame objects the expansion allocates must end their lifetime with it, so that later objects may reuse them.
17. A store the body makes through a second name of an object (an `alias`, a block-scope `extern`) must be seen by
    whatever in the caller cached a value of that object.
18. The caller must not be a function whose labels are addressed (`&&label`).
19. The body must not contain inline asm the replay cannot express, and `fs` must not be `noreturn`.
20. The expansion must be entered in the diagnostics' bookkeeping: taint, `-Wlifetime`, `-fsanitize=bounds`
    parameter bounds, the diagnostic anchor.

**Checked by.**  For each number: the line that tests it, or the caller that guarantees it (`file.c: function`), or
NOTHING.

1. cleanup.c:58; the no-eval half by the caller `try_call_scope_cleanup` (cleanup.c:277).
2. cleanup.c:62.
3. cleanup.c:66, 99-109, 111; size and loops where `func_auto_inline` is set (decl.c:1200-1203, decl.c:1331-1332,
   backend/generators/function.c:1541-1578).
4. cleanup.c:120.
5. cleanup.c:115-116.
6. cleanup.c:76.
7. cleanup.c:80.
8. cleanup.c:87 and 91; VLA parameters at decl.c:1182 and decl.c:1288 (`func_has_vla_param_exprs`).
9. cleanup.c:91 (`auto_inline_sig_ok` rejects `a.weak`).
10. cleanup.c:127.
11. cleanup.c:134-140 and 149-168.
12. cleanup.c:193 and 243; label bindings hidden and restored at 217-218 and 237; `root_scope` at 210.
13. cleanup.c:171-202 and 246-263; the value stack is balanced at 139-140.
14. NOTHING.  Only the body's own stream is excluded (cleanup.c:127); the depth is never compared with
    `INLINE_NEST_MAX` (cleanup.c:203 guards the array write only) and `inline_expansion_syms` is never filled, so
    `inline_expansion_in_progress` (call.c:603) is blind to a cleanup expansion.
15. NOTHING.  `body_uses_frame_builtins` (inline/emit.c:770) is called only from `called_once_body_ok`
    (inline/emit.c:809).
16. NOTHING.  call.c:3240 ends the expansion's frame scope; this function does not.
17. NOTHING here; the pass is at fault (`ssa:load_cse`), and it is a known bug.
18. NOTHING.  call.c:2707 requires `!func_has_label_addr`.
19. NOTHING.  call.c:2705-2706 (asm) and call.c:2712 (`noreturn`).
20. NOTHING.  call.c:2920, 2956, 3170 and 3228; the replay file is set (cleanup.c:227-228) but the anchor is not.

**Tried.**  For each NOTHING without a report: what was run and did not break it.

14. `out/b2_mutual.c` (two cleanup bodies cleaning each other's variables): the second level is refused by the
    shadowed-identifier test, because the callee's own parameter and local names are locals of the expansion in
    progress; `out/b9_chain.c` (4000 cleanup functions, each cleaning a variable of its own body with the next)
    expands 4000 deep -- `DBG_CLINL` counts 4000 `INLINING` -- and still prints the right value: same.
15. `out/b9_alloca2.c`: hit, see the report; `out/b11_alloca_small.c` (1000 scope exits): same;
    `out/b10_alloca_call.c` (the same body at an ordinary call site): the same hit.
16. `out/b6_manyframe.c` (400 scope exits in one function): same; `out/b9_chain.c` (4000 nested expansions): same.
17. `out/b7_alias2.c`: hit -- the known bug `load-cse-ignores-alias-symbol.md` (`ssa:load_cse` keeps `g` over a store
    through `ga`); `out/b8_control_call.c` (the same shape at an ordinary call site): hit, the same known bug;
    `out/b8_callsum.c` (a call in the body that writes the global): same.
18. `out/b2_labeladdr.c` (the caller jumps through `goto *table`): same.
19. `out/b11_asm.c` (a body with `__asm__ volatile ("" ::: "memory")`): same.
20. Not run: the judge compares program output, and these are diagnostics.
Other programs, all same: b1_base.c, b1_defer_shadow.c, b1_defer_static.c, b1_selfrec.c, b2_nested.c, b3_loop.c,
b3_ll.c, b3_reload.c, b3_switch.c, b4_compgoto.c, b4_voidptr.c, b4_paramattr.c, b5_bitfield.c, b5_narrow.c,
b5_multi.c, b7_paramaddr2.c, b7_nested_exp.c, b7_rec.c, b8_staticlocal.c, b8_unroll.c, b9_switchin.c, b9_dowhile.c.
Rejected by the hosts, so the condition is the language's, not the compiler's: b4_structparam.c (a struct
parameter), b5_vla.c (a VLA variable), b6_paramaddr.c (an array variable).

**Open.**

- The judge gave no coverage figures: `same` came back with an empty detail because the coverage compiler is not
  built under `~/.cache/tinycc-review/cov`.  That the function ran was checked with `DBG_CLINL=1`: every program
  that inlines prints `[CLINL] <name>: INLINING`, and the trace of every early return was read for each program.
- Condition 20 was not exercised at all.
- Condition 16 was attacked through frame size only (400 and 4000 objects), not through a pass that assumes an
  object's lifetime has ended.
- A chain of 20000 cleanup functions was not compiled: generating the program exceeded my budget.  The depth at
  which the parser's stack or the function's IR gives out is unknown; 4000 works and prints correctly.
- Lines not reviewed: the IR passes beyond the one the hits named, and the ARM backend.

## `try_call_scope_cleanup`

- hash: fee71a2b75
- status: draft
- report: cleanup-struct-return-gets-no-result-buffer.md, cleanup-of-vla-gets-slot-address.md, vla-freed-before-block-end-cleanups.md, stmt-expr-value-read-after-cleanup.md, cleanup-attribute-runs-before-return-value-is-read.md, cleanup-runs-on-variable-whose-initializer-jumped-out.md, inline-alloca-body-in-caller-frame.md, inline-expansion-drops-volatile-parameter.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Emits, innermost first, the cleanup calls (or inline copies, defer bodies, bound deletions) of the current scope's entries down to `stop`.

**Needs.**
1. Nothing is emitted in no-eval contexts, but it is emitted in unreachable-by-fallthrough code.
2. Entries run in reverse order of declaration, and exactly those the exit leaves.
3. Only fully initialized variables are cleaned.
4. The function receives the address of the object itself (also a VLA).
5. The object (and any VLA it refers to) is still alive during the call.
6. The call follows the callee's ABI whatever its return type.
7. A nested handler gets its static chain.
8. Values produced by the exit (return operand, statement-expression value) are read before the cleanups.
9. Emitting a cleanup does not change the reachability or parser state around it.
10. An inline copy behaves like the call.
11. errdefer entries run only on error exits.

**Checked by.**
1. cleanup.c:277
2. cleanup.c:280; callers cleanup.c: block_cleanup and the goto NCA search, block.c: leave_scope
3. NOTHING (report cleanup-runs-on-variable-whose-initializer-jumped-out.md)
4. NOTHING for VLA (cleanup.c:309-313; report cleanup-of-vla-gets-slot-address.md)
5. block.c: leave_scope orders it right; NOTHING in block.c: prev_scope (report vla-freed-before-block-end-cleanups.md)
6. NOTHING (cleanup.c:308-327; report cleanup-struct-return-gets-no-result-buffer.md)
7. cleanup.c:326
8. NOTHING for attributes and statement expressions (two reports)
9. cleanup.c:189, 246; defer.c: defer_replay
10. cleanup.c:66-130; gaps in the two open inline reports
11. cleanup.c:293

**Tried.**  (conditions that did not break)
- 2: break/continue/goto/return in loops and switch, several entries (misc.c, weak.c, body.c): same.
- 9, 10: body with if/goto/VLA, computed goto, written parameter, weak callee (lbl.c, body.c, weak.c): same.
- 10: mutual and self-recursive cleanups (mutual.c, rec2.c, rec3.c): same, no compiler recursion.
- 11: only plain `defer` was run (defer.c); errdefer not tried.

**Open.**  `-b` entries (line 287) never ran: both bc.c and bc_nocl.c (no cleanup attribute) crash tcc itself (judge `error`): the known `pragma-option-b-crashes-on-static-data.md` (`#pragma comment(option, "-b")` with a static).
Lines 278 and 293-295 ran in no "same" program (defer.c was `o0`, which prints no coverage). Nested handlers (7) untested: the hosts include clang, which rejects them.
-O1/-O2/-Os outputs of the four new reports were run at verification (wrong at every level).

## `clinl_name`

- hash: 9d4d829bca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Name of the cleanup function for a debug trace, or "?" for NULL.

**Needs.**  none beyond the types (trace only; nothing reads it outside DBG_CLINL).

**Checked by.**  n/a: trivial, fs is checked for NULL on line 53.

**Tried.**  nothing; no program (never ran under the judge).

**Open.**  unreachable: debug tracing only; every call is an argument of TCC_DBG_TRACE(dbg_clinl, ...) (frontend/gen/stmt/cleanup.c:59-121), whose fprintf runs only when dbg_clinl() is true: the compiler's environment variable DBG_CLINL in a CONFIG_TCC_DEBUG_ENV build (support/tccdbgenv.h:120-125; in a release build TCC_DBG_TRACE and dbg_clinl compile to nothing, tccdbgenv.h:133-143). The judge sets no compiler environment variable.

## `try_call_cleanup_goto`

- hash: 5a3b658b95
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits the cleanups from the current scope's chain down to the nearest common ancestor with the chain of a label's `cleanupstate` (backward goto).

**Needs.**
1. cleanupstate's `v & ~SYM_FIELD` is its depth, and cur chain `cl.n` is the depth of `cl.s` (both chains depth-numbered consistently).
2. The label's chain and the current chain share an ancestor (or NULL), so the last loop ends.
3. Cleanups are emitted from cur_scope->cl.s down to cc only (try_call_scope_cleanup stops at cc), in the right order, only when code is wanted.
4. The goto is backward (label defined), so cleanupstate is the label's final state.

**Checked by.**
1. block.c:1549 (`s->cleanupstate = cur_scope->cl.s`) and the cleanup list's depth numbering (decl code, not re-read here).
2. lines 342-347: depth equalisation then lock-step walk; both chains are suffixes of one scope tree.
3. line 349 / try_call_scope_cleanup lines 277-280 (nocode_wanted).
4. block.c:1470-1474 (else branch of LABEL_FORWARD).

**Tried.**  a1.c (backward goto `again` out of nested cleanup scopes), c1.c g() (backward goto into a scope between two cleanups): same, correct output.

**Open.**  Depth numbering for defer/errdefer/bcheck entries (type.t != 0) not examined: they use the same chain.

## `block_cleanup`

- hash: b43ce323f3
- status: draft
- report: label-fwd-goto-without-cleanups-not-patched.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  At the end of block `o`'s inner scope, makes each pending forward goto that left the scope run the scope's cleanups on a landing pad (re-chained for the outer scope), then emits the cleanups for the fall-through path behind a jump over the pads.

**Needs.**
1. pending_gotos is ordered by depth `c` descending, so the `g->c > o->cl.n` loop stops at the first goto not leaving the scope.
2. A goto whose label is now defined (not LABEL_FORWARD) is dropped, its cleanups having run in try_call_cleanup_goto.
3. The fall-through path jumps over the landing pads (jmp), and is patched after them.
4. Each landing pad's chain `pcl->jnext` is moved to the new pad's jump; a goto exiting to depth 0 is removed after its pad.
5. Every forward goto to a label is on a chain this function (or the label definition) patches.
6. Pads run the cleanups from the scope's current `cl.s` (o is the parent scope; cur_scope still the inner one).

**Checked by.**
1. block.c:1457 pushes pending gotos at the head with the current depth (nested scopes: deeper first).
2. line 359.
3. lines 362-363, 379.
4. lines 364-370.
5. NOTHING in this group: the label definition in block.c:1527-1536 skips `s->jnext` when `s->next` is set. Reported as label-fwd-goto-without-cleanups-not-patched.md (b3.c, b4.c, a2.c: o0; -O1 and up hang).
6. try_call_scope_cleanup(o->cl.s) with cur_scope->cl.s: block.c:91-93 caller order.

**Tried.**  a1.c, a3.c (break/continue/goto out of 3 nested levels, loops), c1.c (goto into a scope): same. b1/b2 (goto in dead code after unconditional goto with a later cleanup block): same. Not tried: goto from inside a statement expression, -Wlifetime interplay.

**Open.**  Known open reports on the cleanup order (stmt-expr-value-read-after-cleanup, vla-freed-before-block-end-cleanups) concern the caller, not this function.
