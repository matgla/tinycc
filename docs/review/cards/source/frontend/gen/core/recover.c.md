# source/frontend/gen/core/recover.c

## `tcc_recover_jump`

- hash: e4388f7b25
- status: draft
- report: recover-resume-loop-switch-context-on-every-level.md, recover-unsized-array-init-error-loses-later-errors.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  For a recoverable error it records what the resume has to know (open braces, loop/switch, declaration list),
unwinds the borrowed replays and longjmps to the innermost usable point; it returns when the error cannot be recovered from.

**Needs.**
1. The target point is one whose parse can go on (a struct body at end of input hands over to the outer one).
2. The recovery point's macro stack is still below the current one.
3. Borrowed (alloc >= 2) replays are ended, and `tok` is the token the outermost one was begun at.
4. Only braces opened by the stream, not by a replay, are counted as open levels.
5. A statement expression is skipped with its whole statement.
6. `closes` counts every brace the skip has to leave.
7. `in_loop`, `can_break`, `in_switch` are true for each level the resumed parse keeps, and only for those.
8. The resumed parse's stand-in switch does not raise errors the real switches would not.
9. Replays that stay on the stack (alloc < 2: the copy of an unsized array's initializer) do not make the skip take
   their end or their `}` for the body's.
10. Every longjmp moves forward, so recovery terminates.
11. stk_push'd buffers of the abandoned frames are freed while the frames still live.
12. Recovery points jumped over are released.

**Checked by.**
1. 343-346 (struct only), 472
2. 349-353
3. 447-455
4. 371, 381
5. 392-396
6. 399, 407
7. NOTHING: 401-403 describe the place of the error, and `recover_resume` applies them to every level, also after the
   loop or switch has closed, or when it was inside the skipped statement expression
8. NOTHING: one `dummy_sw` stands for all nested switches
9. NOTHING here (352 lets them stay); `recover_leave_replay` covers only `tok == TOK_EOF` at the head of a skip loop
10. 463-471
11. 481
12. NOTHING: a RECOVER_STRUCT point passed over at 343 is not freed (`tcc_recover_stop` does free its skipped points)

**Tried.**  Compile diagnostics, seen with batch3/dump (the judge rejects every invalid program). Programs are in out/.
- 7: stray_break.c: `break; continue;` after the loop holding the first error are not reported.
- 7: stray_case.c: `case 3: default:` after the closed switch are not reported.
- 7: se_break.c: `break` after a statement expression that held a loop with the error is not reported.
- 8: sw_default.c: valid outer `default:` gets a false "too many 'default'" after an error in an inner switch.
- 9: ei1.c, ei2.c, ei4.c, ctl_comma.c: after an error in `int a[] = {...}` in a body, the next statement's error is
  lost, and at -O0 the next function's too. ctl_sized.c (`int a[3]`) reports all three. ei3.c (file scope) is fine.
  Likely cause, not traced: `recover_skip_stmt` reads the initializer's `}`, gets the replay's EOF instead of `;`
  or `,`, and treats the `}` as the end of the block.
- 1: struct_eof.c: one error, no crash.
- 3: inl.c: errors in inlined callees, later errors still reported, no crash.
- 12: not run (a leak on a failing compile only).
- Rework 2026-12-10, the judge's diag mode (`// diag:` with `expect-error` comments, which compiles failing programs):
  out/rw_two.c (three independent errors in two functions) ran it, 69 of 101 lines, `same`. out/rw_stray_break.c (7),
  out/rw_sw_default.c (8) and out/rw_ei1.c (9) are `o0`: lost `cannot break`/`cannot continue`, a false `too many
  'default'`, lost errors after an unsized array initializer (at -O0 also the next function's; -O1 up reports it):
  reports recover-resume-loop-switch-context-on-every-level.md (7, 8) and
  recover-unsized-array-init-error-loses-later-errors.md (9).

**Open.**  Not run: the no-progress limit (463-471), decl_resume with
`init_brace_depth`, the noinline marking (434-444), a `for (` header (400), yasc mode. No sanitizer build of tcc was used.

## `recover_save`

- hash: 39d39d3bfe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Snapshots the parser/codegen/diagnostic state into R for a recovery point of kind BODY.

**Needs.**  
1. every piece of state recover_restore puts back is saved here
2. R is writable (stack or heap), memset first so lev/scopes/jb-adjacent fields start empty

**Checked by.**  
1. lines 136-190 list each field; the restore side was not part of this group
2. memset line 136; callers tccgen_decls_recovering (stack), gen_body_recovering and struct_body_recovering (heap)

**Tried.**  Ran u1 (several bodies with undeclared names): 58 of 58 lines ran, no difference. Did not diff the saved set against recover_restore field by field.

**Open.**  Whether a state variable changed during parsing is missing from the snapshot (checked only by sampling, not exhaustively).

## `recover_syntax_only`

- hash: a380593cd3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Turns the rest of the unit into check-only (syntax_only=1, scratch section) once, remembering the old value.

**Needs.**  
1. flip once so the saved syntax_only is the user's, not 1
2. libtcc.c:2591 restores it at the end

**Checked by.**  
1. line 296 recover_flipped guard
2. libtcc.c: tcc_compile end (line 2591-2595)

**Tried.**  u1: error in a body, 7 of 7 lines ran, errors reported as at -O0.

**Open.**  Nothing.

## `tcc_recover_release`

- hash: 61ddb51728
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees lev/scopes (and heap frames) of every armed recovery point and clears s1->recover when the compile ends on an error.

**Needs.**  
1. frames r is chained through are still valid (stack ones not yet unwound) when called
2. only heap frames are freed
3. no later use of s1->recover

**Checked by.**  
1. libtcc.c callers (1804, 1823) call before longjmp, line 1804 skips for speculative
2. line 319 r->heap
3. line 322

**Tried.**  v2.c (-fmax-errors=2, the second error ends the compile): 12 of 12 lines ran, same.

**Open.**  Not exercised; a fatal error inside nested struct/inline recovery frames was not tried.

## `recover_free_stk`

- hash: 43da995b5e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the stk_push'd buffers pushed since R was armed, newest first.

**Needs.**  
1. nb_stk_data >= r->nb_stk_data
2. entries still point to live frames

**Checked by.**  
1. recover_save line 153 records the count; the stack only grows between
2. callers call it before longjmp (481, 514)

**Tried.**  u1 ran 3 of 4 lines (no buffers to free).

**Open.**  Nothing.

## `tcc_recover_stop`

- hash: f5785dab23
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Unwinds to the nearest RECOVER_FILE/FUNC point, freeing the heap frames in between, popping macros, and longjmps there; returns if none.

**Needs.**  
1. every frame between s1->recover and r is freed exactly once and only heap ones
2. macro stack popped to r->mstack (r->mstack lies on the stack)
3. pp state reset
4. frames' stk buffers freed before the jump

**Checked by.**  
1. loop 498-507 with q->heap test
2. line 508 (loop ends only if r->mstack is on the stack; mstack NULL ends at empty)
3. 510-512
4. recover_free_stk 514

**Tried.**  Not reached: v2.c (-fmax-errors=2 at file and function scope) and a variant with the errors in saved static inline bodies took the -fmax-errors path without held diagnostics (libtcc.c error1, the `!dq_on` branch). Rework 2026-12-10: held diagnostics begin when a body is saved (defer_function_body at -O1+, decl.c:1840 -> tcc_diag_queue_begin); a fatal preprocessor error after a saved static function then calls it (libtcc.c:2056). v6.c (`#if 1 +` at file scope after a static function) 12/22 lines (no frames between), same; v7.c (the same `#if 1 +` inside an if block of a function holding a struct local) 20/22 lines incl. the frame-freeing loop 499-507 and the macro pop (not 497 `return` with no point, 509 end_macro), same at -O0..-Os. v5.c (-fmax-errors=2 after a saved static function) did not reach it: the cap still took the !dq_on branch.

**Open.**  The held -fmax-errors path (libtcc.c:2035, tcc_max_errors_stop 2081) not reached; a fatal error inside an inline expansion (heap frames, q->heap at 505) not run; a pending macro at the stop (509) not run.

## `tcc_undeclared`

- hash: e227c248e3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Reports 'x' undeclared once per function: later uses of the same token in the function silently jump to recovery.

**Needs.**  
1. the function identity f is not stale: undecl_func must not equal a freed frame address reused by a later frame
2. the token list is reset for a new function
3. struct/inline points resolve to the function's frame
4. file scope: reports only the first, as gcc

**Checked by.**  
1. gen_body_recovering line `s1->undecl_func = NULL` for each body
2. lines 529-533
3. loop 527-528
4. gcc also reports only the first at file scope (checked: gcc -fsyntax-only gives one error)

**Tried.**  u1: four functions with the same undeclared name, each got its error (the NULL reset covers heap reuse). u2/u3: file-scope and struct repeats give one error at -O0, matching gcc; not a bug. (Judge flagged them o0 only because my expect comments wrongly asked for all.)

**Open.**  A body in a nested replay_recovering that is not through gen_body_recovering was not checked.

## `diag_stash_add`

- hash: 8751bf6bab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Stores a deferred message and returns the packed marker value (error kind<<16 | index).

**Needs.**  
1. index fits 16 bits
2. msg copied (caller's frame may be unwound)
3. line is the line error1 would give
4. growth safe

**Checked by.**  
1. line 566 caps at 0xffff
2. line 574 strdup
3. 562-565 (BOL adjust, skipping ':' pseudo files)
4. 568-572

**Tried.**  v1.c (#warning, #error and an empty character constant in saved static inline bodies) and v4.c (macro invocations with the wrong argument count): 16 of 17 lines ran, same. Count of 65535 stash entries not tried (line 567).

**Open.**  The cap error raised via tcc_error inside this frame leaks nothing; entries are freed at tccgen_finish (not seen).

## `tcc_error_stash`

- hash: 5417b57a0e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Formats a message and stashes it as an error marker; returns the marker.

**Needs.**  
1. message fits (vsnprintf truncates to 1023)
2. buffer lives on this frame until diag_stash_add finishes

**Checked by.**  
1. vsnprintf line 587
2. the frame is live for the call at 589

**Tried.**  v4.c (M(x) and M(x,1,2) of a two-argument macro, in plain and static inline bodies): 5 of 5 lines ran, same.

**Open.**  Nothing.

## `tcc_pp_diag_deferred`

- hash: 2233168547
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Defers #error/#warning in a saved body into a marker; returns 1 if deferred.

**Needs.**  
1. only when a body is being saved and capture buffer exists, not speculative
2. the marker goes into the capture stream

**Checked by.**  
1. line 599
2. line 602

**Tried.**  v1.c (#warning and #error in saved static inline bodies): 7 of 7 lines ran, same.

**Open.**  Whether diag_stash_add's 0xffff tcc_error recovery leaves pp_pragma_capture consistent.

## `diag_stash_say`

- hash: 01fcda0453
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Emits a stashed message as a warning or a noabort error.

**Needs.**  
1. kind NOABORT/ERROR both go to the error branch
2. message is already formatted: passed through %s-like "%i:%s"

**Checked by.**  
1. else branch 613-614
2. format "%i:%s" with e->msg as argument, not as format

**Tried.**  v1.c: 6 of 6 lines ran, same.

**Open.**  Nothing.

## `tcc_error_stash_raise`

- hash: 6234e2d9b7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Says the stashed error at idx when the parse reads its marker, once for warnings/#error.

**Needs.**  
1. idx 0 is the save_body marker
2. idx in range
3. error kind: marked raised unless speculative, then raised as error
4. non-error: not twice, not speculative, not in an inline expansion

**Checked by.**  
1. 621-625
2. 626
3. 629-633
4. 637

**Tried.**  v1.c, v4.c: 12 of 15 lines ran (not 623-624, 627), same.

**Open.**  In an inline expansion the message is dropped but raised stays 0, so the unit end says it (by design).

## `tcc_error_stash_unraised`

- hash: 4676d9d84c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  At unit end says every stashed message whose marker was never reached.

**Needs.**  
1. each said once

**Checked by.**  
1. raised set before saying (650)

**Tried.**  u1 ran the loop with an empty stash.

**Open.**  Nothing.

## `tcc_lex_error_deferred`

- hash: 4ac6fb44d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Defers a lexer error into the saved stream, returning 1, else says it now and returns 0.

**Needs.**  
1. message copied on this frame, since tcc_error recovers by longjmp
2. deferral only in saved body, non speculative
3. caller then substitutes a 0 token

**Checked by.**  
1. msg on stack 664
2. line 669
3. caller tccpp.c:5781

**Tried.**  v1.c (empty character constant in a saved static inline body and in a static body): 10 of 10 lines ran, same.

**Open.**  Nothing.

## `recover_mention`

- hash: b6f7ac2e86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks the symbol named by a token in skipped tokens as referenced/read.

**Needs.**  
1. not a member name after . or ->
2. t is an identifier token
3. sym is not asm

**Checked by.**  
1. line 686 prev test
2. t >= TOK_UIDENT
3. IS_ASM_SYM 689

**Tried.**  u1 ran 3 of 6 lines.

**Open.**  Nothing.

## `recover_leave_replay`

- hash: e792e76885
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Ends a replay begun above the recovery point at its TOK_EOF and reads the next token; 1 if done.

**Needs.**  
1. m is above r->mstack (on the chain from it)
2. only at TOK_EOF

**Checked by.**  
1. loop 702-704 walks to r->mstack, null means not above
2. line 700

**Tried.**  u1 ran 4 of 10 lines; the unsized-array replay path not run.

**Open.**  Not run through an unsized array initializer error.

## `recover_skip_braces`

- hash: 7ba8fd3d4c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Consumes tokens through the '}' that balances the '{' tok is at (or to EOF), marking names used.

**Needs.**
1. tok is '{' on entry
2. EOF ends the loop rather than spinning

**Checked by.**
1. recover_skip_decl line 858 (only caller, tok=='{')
2. line 839 `tok != TOK_EOF`

**Tried.**  out/c1.c (`int f(int a, ) { ... }` at file scope, then g): the body is skipped and g is still compiled (its -Wall warning comes), judge `same`.

**Open.**  a macro-replay EOF inside the body is not handled by recover_leave_replay here (skip_decl's loop is bypassed); not reached by a program. Also: a '}' from a replay end mid-body

## `recover_skip_decl`

- hash: d9966c7d05
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  File scope: skips to the ';' (or past a function body) that ends the declaration the error was in, at brace depth -closes.

**Needs.**
1. paren/bracket counts do not underflow
2. '{' after ')' outside parens is a function body, otherwise an initializer/struct brace
3. replay ends are left via recover_leave_replay
4. EOF returns

**Checked by.**
1. line 857 clamps paren
2. lines 858/867
3. line 849
4. line 852

**Tried.**  out/c1.c: a file-scope error in a parameter list; the function body is skipped through recover_skip_braces (lines 858-861), judge `same`.

**Open.**  Judged b1.c (error in file-scope initializer, then function and struct-expression decls): same, recovery correct; b1 did not reach this function (the resume path took it). Also: `int (*p)(void) = {` forms with prev==')' and '{' initializer misread as a function body was reasoned about, not run.

## `recover_skip_stmt`

- hash: 40a538cfdd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  In a body: skips to the end of the statement the error was in, or leaves the closing '}' of the innermost open compound for the caller.

**Needs.**
1. depth tracked against r->closes
2. '}' ending an initializer's braces does not end a block
3. else after a block is kept
4. EOF returns (caller reports)
5. paren starts at r->in_parens

**Checked by.**
1. lines 905-907
2. lines 921-931 (in_init)
3. lines 915-917
4. line 895
5. line 888

**Tried.**  NOTHING without a report.

**Open.**  a3.c: error inside a statement expression followed by a block: same, 22 of 37 lines ran, output correct. Also: `entered` interplay with in_init when an initializer's '}' is followed by ';' and then the real block end: reasoned, not run.

## `recover_skip_member`

- hash: f62dde7273
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  In a struct body: skips to the member's ';' or leaves the body's '}' for the caller.

**Needs.**
1. '}' at depth<0 is the body's end and left unconsumed
2. ';' only at paren 0 and depth 0
3. EOF returns

**Checked by.**
1. line 962
2. line 964
3. line 954

**Tried.**  a1.c, b2.c are judge `o0` only by their expect lines, not by a bug: a1.c's error is at EOF, which tcc puts on line 3 (after the last newline; the comment is on line 2); b2.c line 3 (a function definition as a member) gets "invalid type for 'f'", a right error whose text lacks the expected word "expected". Both recover as the Open line says.

**Open.**  a1.c: struct unterminated at EOF: no hang (the caller loop ends in a fatal error). b2.c: bad members: recovery and struct defined. Also: `}`-at-depth-0 skips recover_mention (harmless).

## `recover_declare_pending`

- hash: 335755d101
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Declares, as far as it was read, the name whose declarator had the error, as an old-style function, an array, an object or a typedef, unless it is already declared in that scope.

**Needs.**
1. recover_decl matches the recovery kind and scope
2. a name declared in the scope is not redeclared
3. typedef stays typedef, storage extern/static reflected
4. unused flags set so no spurious warnings

**Checked by.**
1. line 992
2. lines 994-996
3. lines 998, 1016-1023
4. line 1028

**Tried.**  NOTHING without a report.

**Open.**  a3.c and b1.c reached the entry guards only. Also: the func==1/2 branches (994-1028) not reached by any program here.

## `tccgen_decls_recovering`

- hash: 2ccbf4cb33
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Installs the file-scope recovery point; after an error restores state, pops stacks, goes syntax-only, declares the pending name and skips to the next declaration.

**Needs.**
1. state restored from rp read back from memory (setjmp)
2. local and file-scope prototype params popped
3. dialect restored from file
4. diag_stop stops parsing

**Checked by.**
1. line 1042 
2. lines 1048-1056
3. lines 1046-1047
4. line 1062

**Tried.**  NOTHING without a report.

**Open.**  b1.c ran it (24 of 28 lines). Also: the pragma-pack open reports concern capture, not this function.

## `recover_close_level`

- hash: 63c1cc3a7b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pops what a compound statement declared and marks forward labels defined.

**Needs.**
1. labels, locals and nested links down to the level are released

**Checked by.**
1. lines 1084-1089

**Tried.**  NOTHING without a report.

**Open.**  a3.c ran it (6 of 8 lines). Also: the label loop 1085-1086 not reached.

## `gen_body_recovering`

- hash: 3ca4b7706c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs block(0) for a function body under a recovery point; returns 1 if an error was recovered.

**Needs.**
1. state restored on error and the rest skipped, resumed
2. heap record freed on both paths
3. errored read before free

**Checked by.**
1. lines 1203-1209
2. lines 1215-1217
3. line 1214

**Tried.**  NOTHING without a report.

**Open.**  a3.c ran all 23 lines with output correct. Also: a longjmp from inside recover_resume's own decl()/block() calls goes to s1->recover == r again (the point is still armed): not examined.

## `struct_body_recovering`

- hash: aa04f8287c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loops over struct members with a recovery point that skips a bad member.

**Needs.**
1. without a recovery point the plain loop is used
2. r is freed on the normal exit only

**Checked by.**
1. line 1231
2. lines 1256-1259

**Tried.**  NOTHING without a report.

**Open.**  a1/a2/b2: unterminated and bad members: no hang, no crash. Also: an error from the member loop after the skip hit EOF relies on error_fatal at EOF; no program showed a loop.

## `recover_body_errored`

- hash: 5fb8fd2e7d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks the nearest enclosing RECOVER_BODY point errored.

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  none (trivial)

**Open.**  nothing

## `replay_block`

- hash: 91682dadeb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses a saved token string as one block(0) in a macro frame.

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  out/c2.c (yasc `defer { use(a +); }`): the error ends the defer copy, judge `same`.

**Open.**  nothing

## `replay_recovering`

- hash: b2fbde6a2f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Calls recover_call with RECOVER_INLINE.

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  out/c3.c (an error in a dropped-unused static's deferred initializer, -O1 up): said once at the right line at every level, judge `same`.

**Open.**  nothing

## `recover_call`

- hash: e38e5de426
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs fn(arg) under a heap recovery point; returns 1 if an error ended it, restoring state and freeing the point.

**Needs.**
1. the point is unlinked and freed on both paths
2. rp read back from memory

**Checked by.**
1. lines 1314-1315, 1319-1320
2. line 1310

**Tried.**  NOTHING without a report.

**Open.**  a-programs ran the normal path only (12 of 19). Also: error path 1310-1316 not reached.

## `recover_next_declarator`

- hash: 29334d69d2
- status: draft
- report: recover-unsized-array-init-error-loses-later-errors.md, recover-next-declarator-paren-before-brace-low.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  After an error in a declarator or initializer of a declaration list, it scans to the list's next ',' (resuming the parse there, returns 1), to the ';' that skips the declaration (2), or restores the tokens for the plain skip (0).

**Needs.**
1. Brackets opened before the error (unknown to the scan) must not make a ',' look like the list's: `sep` is reset when depth reaches a new low.
2. Only a ',' at the lowest depth and outside the initializer braces (depth <= -dr_braces) is taken as the separator.
3. A `)`/`]` closing a bracket opened before the error must not count as leaving an initializer brace (brace_low / 734).
4. A ';' ends the declaration only at the lowest depth (never inside a statement expression after the error).
5. Tokens put back (return 0) are exactly those read, plus the stop token, in order, with line numbers.
6. The resumed token string starts with the separator's line, and the skipped names are marked used.
7. A function body `{` after `)` at the lowest depth stops the scan for the plain skip.
8. The scan terminates at EOF without leaking or double-freeing buf.

**Checked by.**
1. 746-747 (min/sep reset); tried d3.c, a1.c.
2. 758.
3. NOTHING (734 uses dr_braces against a depth that counts parens too).
4. 749.
5. 785-791.
6. 800-811.
7. 740-741 (never reached).
8. 726, 787, 794.

**Tried.**
- 3: out/i1.c, h1.c: `{1, (2 +) }` with a missing ';': false "declaration expected" at -O0, later errors lost at every level (new report recover-next-declarator-paren-before-brace-low.md); control i2.c (no paren) recovers (its judge o0 is only the line-3 error the program does not annotate).
- 4: d3.c, a3.c (stmt-expr after error): judge o0, but only against the program's own annotations: tcc's errors match gcc's (a3: a statement expression at file scope is an error; d3: tcc reports no false 'w', gcc does). Not a bug.
- 2: a1.c, a2.c (same); b4.c, c3.c, c4.c, h4.c (judge o0): c3, c4, h4 give the same errors as gcc/clang (two errors on one line where the program expected one). b4.c line 3: `int t[] = {..., (2 +), 3}, u = undefined_r;` at file scope loses `undefined_r` (clang reports it; `int t[3]` reports it): the unsized-array replay, filed as recover-unsized-array-init-error-loses-later-errors.md (inference: the same token-copy replay, here at file scope, ends the scan at its EOF); c1/c2 show the same, judged same only because they do not expect `undefined_r`.
- e4.c, f4.c, g1-g4.c (judge o0): a brace-enclosed scalar initializer with excess elements, `int x = {1, ...}`: tcc's "'}' expected" error is a valid diagnostic of that constraint violation and recovery then reports the true later errors; not a bug, and not the paren case.
- b2.c (o0): tcc also reports the missing ';' after `w = 5` (true), gcc skips it. d2.c (o0): tcc's default-argument message differs, error set otherwise as gcc. d4.c (o0): unclosed '(' before the error, tcc resumes at the ',' (by design) and reports only true errors. e2.c, h2.c, h3.c (o0): same errors as gcc; mismatch with the annotations (an unused-variable warning, a line-2 error not annotated).
- 5/8: e1.c (no ';' before '}'), b1.c: same.

**Open.**  741-743 (function body after a declarator error) never ran: d1, d2, e2, e3 did not reach it (a declarator error followed by `{` is not routed here, or d2's default-argument error is a different path). 815-823 ran only partially in several programs; the '[' / '.' / '->' continuation set at 729 not attacked. 785-791 ran only for the plain no-';' case.

## `recover_resume`

- hash: c6f1379c23
- status: draft
- report: recover-resume-loop-switch-context-on-every-level.md, recover-resume-for-scope-leaks.md, recover-resume-do-while-missing-semicolon.md, undefined-label-error-reported-at-function-end.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  After an error inside a body, parses the rest of the body without code, re-opening the brace levels the error was in, closing each at its `}` (and an `else` after it), and restoring the scopes at the end.

**Needs.**
1. n = r->keep >= 1 and lev[n-1] valid; locals pushed by the replay above the innermost brace are dropped (1104-1108).
2. Each resumed level has the scope facts (lstk, level, kind) of the level it was, and break/continue/switch context of that level only.
3. Closing a level closes everything the statement owning it opened (for-init declarations, scope).
4. The statement tail after a `}` is parsed as the real statement would (`else`, `while (x);` of a `do`).
5. Errors the real parse would give after the error are still given (undeclared names, labels, break/continue/case).
6. No code is generated and no leftover state (cur_switch, loop_scope, local_scope, check_only, nocode_wanted) survives.

**Checked by.**
1. 1104-1108 (loop bounded by l->lstk)
2. 1115-1122 for scope facts; context: NOTHING (known: recover-resume-loop-switch-context-on-every-level.md)
3. NOTHING (new: recover-resume-for-scope-leaks.md)
4. `else` 1169-1174; `do` tail: NOTHING (new: recover-resume-do-while-missing-semicolon.md)
5. Labels: by design, a function with an error turns every forward label into a defined one before label_pop (backend/generators/function.c:909-912 and 752-755, recover.c:1082-1085: "a label a skipped statement would have defined is no error"), so "used but not defined" is not given after an error (out/a4.c g, b2-b4).
6. 1177-1183, 1111/1183, 1143

**Tried.**
- a3.c: if/else if/else chains with errors, shadowing in inner block, redeclaration after: all right (message wording only).
- a4.c: error inside a statement expression; use of its local after: right.
- b1-b4: goto undefined label after/inside error blocks: error lost in b2-b4 and a4.c g (by design, see Checked by 5); b1.c (no other error): the error is given at the closing `}` line 6, not the goto line 4 (new: undefined-label-error-reported-at-function-end.md, not in recover_resume).
- a3.c: the only difference is the wording `redeclaration of 'r'` against the stated `redefinition` (same line): not a bug.
- a1.c g: for-init `i` stays declared (recover-resume-for-scope-leaks.md); a2.c: do tail (recover-resume-do-while-missing-semicolon.md).

**Open.**  Not looked at: n==1 with in_switch path, vla scopes, defer (cl), nested-function levels, error inside a resumed replay (recover_close_level on lev[0] when an error occurs in the middle). Programs a1-a4, b1-b4 are in out/.

## `recover_restore`

- hash: 3b9aaa4138
- status: draft
- report: recover-file-scope-error-resets-pack-stack.md, recover-defer-error-leaks-local-scope.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Restores saved parser, scope, inline-expansion, initializer, and diagnostic state after a `longjmp` to recovery point `r`, unwinds open switches, lists, checks, labels, inline asm, and `unsafe` regions, and checks un-replayed `defer` bodies in `RECOVER_BODY` before freeing `r->scopes` and popping `all_cleanups`.

**Needs.**
1. Expression, evaluation, and parser flags/counters modified since `recover_save` are put back (`vtop`, `nocode_wanted`, `unevaluated_operand`, `global_expr`, `func_param_decl_depth`, `param_names`, `struct_body_depth`, `ym_depth`, `defer_body_level`, `cleanup_error_exit`, `check_only`, `parse_flags`, `pending_call_temp_slots`, `diag_parse`, `init_brace_depth`, `init_self_*`, `pp_pragma_capture`, pending expression/yasc flags).
2. `local_scope` and `local_stack` match the recovery point's scope level when an aborted inner replay (`RECOVER_INLINE`) or struct body (`RECOVER_STRUCT`) returns to its enclosing parser frame.
3. Heap-allocated state opened since `recover_save` (`hidden_labels`, `cur_switch`/`dummy_sw`, `decl_list`, `init_ovr_top`, `call_arg_checks`, `objsize_calls`, `fortify_calls`, `r->scopes`, `all_cleanups` and `defer_str`) is unwound and freed.
4. Scope, function, inline-expansion, and dialect context (`cur_scope`, `loop_scope`, `root_scope`, `func_*`, `rsym`, `funcname`, `diag_replay_file`, `compile_replay`, `yasc`, `in_inline_expansion`, `inline_expansion_depth`, `diag_flow_only`, `inline_return_*`, `diag_anchor`) is restored, with file-scope recovery re-syncing `s1->yasc` to the active file.
5. Preprocessor `pack_stack` keeps directives already processed before the error in effect rather than reverting to `r->pack`.
6. `s1->warn_none` is restored whenever a `defer` replay or other path changed it.
7. Inline asm (`s1->asm_inline`) and `unsafe` region (`s1->unsafe_depth`) are reset only for the aborted region, without clearing an enclosing `unsafe { }` block outside `RECOVER_INLINE`/`RECOVER_STRUCT`.
8. Un-replayed `defer` bodies in `RECOVER_BODY` (`!cls->vreg`) are type-checked once under `check_only` and `nocode_wanted` with `cur_scope` restored and their `defer_str` freed.

**Checked by.**
1. `source/frontend/gen/core/recover.c:197-212, 239-243, 249-253, 260-263`.
2. NOTHING in `recover_restore` (`r->local_scope` is saved at `recover.c:142`, never restored here). `tccgen_decls_recovering` (`recover.c:1058`), `recover_resume` (`recover.c:1101-1109, 1182`), and `call.c:3287-3288` restore them, but `defer_replay` (`defer.c:174-208`) and `struct_body_recovering` (`recover.c:1228-1260`) do not (`recover-defer-error-leaks-local-scope.md`).
3. `source/frontend/gen/core/recover.c:213, 215-217, 238, 244, 264-271, 288-290`.
4. `source/frontend/gen/core/recover.c:218-235, 245-246`; `recover.c:1046-1047` re-syncs `s1->yasc` to `file->yasc`.
5. NOTHING: `recover.c:236-237` unconditionally overwrites `s1->pack_stack` and `pack_stack_ptr` from `r->pack` (`recover-file-scope-error-resets-pack-stack.md`).
6. `recover.c:205-206` restores `s1->warn_none` when `defer_body_level != r->defer_level`; any change to `warn_none` without changing `defer_body_level`: NOTHING.
7. `recover.c:247-248` (`asm_inline_recover`); `recover.c:254-259` (`tcc_unsafe_reset` unconditionally clears `s1->unsafe_depth` even for inner `RECOVER_INLINE`/`RECOVER_STRUCT`): NOTHING.
8. `source/frontend/gen/core/recover.c:276-289`.

**Tried.**
- 7: `out/rec_unsafe_struct5.c` (error in `struct S` inside `unsafe { }` followed by `ufn()` under `-Wyasc-unsafe-call`; `s1->unsafe_depth` was zeroed, yet `tcc` emitted no extra diagnostic because `tcc_vwarning_once` suppresses warnings when `s1->nb_errors > 0` and `recover_body_errored` disables IR flow checks).
- 6, 8: `out/rec_cov2.c` (un-replayed `defer` inside `switch`, `82 of 86` lines ran), `out/rec_asm2.c` (line 248 `asm_inline_recover`), `out/rec_defer_maxerr.c` (`-fmax-errors=1`): all `same`.

**Open.**
Line 206 (`if (defer_body_level != r->defer_level)`) did not execute in any judged program (needs `tcc_recover_stop` or an outer jump out of a second silenced `defer` copy). Whether any non-warning error gated on `s1->unsafe_depth` can fire after an inner `RECOVER_STRUCT`/`RECOVER_INLINE` error inside `unsafe { }` was not exhaustively checked.

## `replay_body_recovering`

- hash: 7f40acb208
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Replays token string `ts` under a `RECOVER_INLINE` recovery point via `recover_call(replay_block, ts, RECOVER_INLINE)`, and when an error ends the replay, marks `callee` non-inlineable so later call sites do not expand it again.

**Needs.**
1. `ts` is a valid borrowed `TokenString` (`alloc >= 2` via `begin_macro(ts, 2)`) whose underlying token buffer is not freed by `end_macro()` on normal completion or error unwind.
2. An error inside `ts` unwinds `tok_macro_stack()` back to `ts`, restores enclosing state, marks any enclosing function body `errored = 1`, and flips `syntax_only`.
3. On error, `callee` (when non-NULL with `callee->type.ref`) gets `func_noinline = 1` and its auto-inline flags cleared, while `callee == NULL` (`defer_replay`) does not dereference `callee`.
4. The caller puts back token-stream and scope state (`tok`, `tokc`, `local_stack`, `local_scope`) left by the replay.

**Checked by.**
1. `recover.c:1276` (`begin_macro(ts, 2)`), `tccpp.c:2948-2949` (`end_macro` nulls `str->data.str` when `str->alloc >= 2` before `tok_str_free`); callers `call.c:3218-3226` and `defer.c:197` (`tok_str_borrow`).
2. `recover.c:1335` (`recover_call`), `recover.c:349-358, 447-455` (`tcc_recover_jump`), `recover.c:1310-1314` (`recover_restore`, `recover_body_errored`, `recover_syntax_only`).
3. `recover.c:1335-1341` (`callee && callee->type.ref`).
4. `call.c:3227-3288` restores `tok`/`tokc`, `local_stack`, `local_scope`, labels, pack, and anchor; `defer.c:199-207` restores `tok`/`tokc` and hidden names (its `local_scope` gap is tracked under `recover_restore`'s report).

**Tried.**
- 1-3: `out/rec_inline_body.c`, `out/rec_inline_body2.c` (`always_inline` body with an error called twice; 7 of 7 lines ran, `same`), `out/rec_cov2.c` (`defer` replay with `callee == NULL`).

**Open.** Nothing.
