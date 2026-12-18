# source/frontend/gen/expr/attr_checks.c

## `fmt_use`

- hash: db55087d96
- status: draft
- report: format-printf-n-argument-type-unchecked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Checks format argument K against the current conversion (r->cur_*) and warns on a missing argument or a type mismatch; a star argument must be int.

**Needs.**  1. k >= 1 and, when r->first, the args array holds nargs entries.
2. r->cur_cls/lm/conv describe the conversion, set by fmt_directive before the call.
3. fmt_type_ok decides correctly for every class, including printf `n`.
4. Messages use the right argument line/number.

**Checked by.**  1. fmt_directive (l.916, 936): k from ++r->seq or a `$` number checked against nargs (fmt_dollar l.712); `k > r->nargs` branch l.740.
2. fmt_directive l.909-914 set cur_* before both calls.
3. NOTHING for printf `%n` (fmt_type_ok has no case 'n'): see format-printf-n-argument-type-unchecked.md.
4. l.763/767 use r->first + k - 1.

**Tried.**  3: judged out/n1.c (hit as o0): `%n` with int, double *, `%ln` with int * give no warning. n2.c: a broad set of valid printf/scanf conversions (z, t, j, hh, h, l, L, *, $, %m, %[) gives no false warning.

**Open.**  Dollar-format plus star combinations on scanf not probed.

## `fmt_run`

- hash: 8a28306859
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs fmt_directive over the whole format, then reports unused `$` operands and sets extra/dollar_extra when arguments are left over.

**Needs.**  1. All directives consumed unless stop.
2. `$` mode: every operand below dollar_max is used (scanf may skip a pointer for a gap).
3. extra is set only when r->seq < nargs and the format had no `$`.

**Checked by.**  1. loop l.948, stop l.950.
2. used[] filled by fmt_dollar l.726; loop l.955-965 (i < dollar_max <= used_cap).
3. else-branch l.969.

**Tried.**  none

**Open.**  n2.c `$` use ran only the used path; the gap (scanf) and unused-operand lines were not reached (958-962).

## `fmt_lm_int`

- hash: ef8fd1a02d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a length modifier to the type.t bits (BTYPE|LONG) of the integer it names.

**Needs.**  1. Table agrees with VT_SIZE_T/VT_PTRDIFF_T and LONG_SIZE of the target.
2. LM_HH is VT_BYTE and callers handle printf promotion themselves.

**Checked by.**  1. gen_priv.h l.112-119 defines the macros per target; masked by `& (VT_BTYPE|VT_LONG)`.
2. fmt_type_ok l.1092 and fmt_expected l.1023 map HH/H to int for printf.

**Tried.**  none

**Open.**  n2.c ran z/t/j and L modifiers on ARM without a false warning.

## `fmt_int_name`

- hash: cc1a82191a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Names the integer type for a length modifier in a message.

**Needs.**  none beyond the types (index order equals the LM_* enum: NONE,HH,H,L,LL,J,Z,T,BIGL, which it does)

**Checked by.**  enum l.507-515 matches the s[]/u[] order

**Tried.**  out/n6.c (verifier, diag): `%d` and `%lu` given a double warn with the int names; judged same, fmt_int_name ran.

**Open.**  nothing

## `fmt_expected`

- hash: 35b30d3c93
- status: draft
- report: format-printf-n-argument-type-unchecked.md, format-scanf-C-expected-char-ptr.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes the type name the current conversion wants into buf, for the message.

**Needs.**  1. Name agrees with what fmt_type_ok accepts.
2. buf is large enough (64).

**Checked by.**  1. NOTHING for printf `%n`: the `case 'n'` (l.1038) and the `cur_conv == 'n'` test in 'd' (l.1025) are never reached because fmt_type_ok accepts every `%n` argument (format-printf-n-argument-type-unchecked.md).
2. longest result is `long long unsigned int *`/`long double *`, under 64.

**Tried.**  1: n1.c shows the missing warning, not a wrong message.

**Open.**  Message text for other classes only partly run.

## `fmt_int_match`

- hash: fc53e7f442
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when t is a non-vector, non-complex integer of exactly the rank want (signedness ignored).

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `fmt_vtop_is`

- hash: be8040ec80
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when vtop is at AT and equals the saved value SV (r, vr, c.i, sym, type.t).

**Needs.**  1. A stale AT pointer plus an equal-looking value must not be taken for the saved value.

**Checked by.**  1. callers clear fa_at/res_at (arm l.1200,1206; arg l.1231,1262; reset l.1168); equality needs the same vr/sym/c.i/type.t.

**Tried.**  none

**Open.**  No program with a stale slot that compares equal was found.

## `fmt_vtop_literal`

- hash: c2c148ab44
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when vtop is the string literal fmt_cap holds, or a format_arg call result that was given one.

**Needs.**  1. fmt_cap.sym/str belong to the literal now on vtop.
2. Wide literals are not treated as formats.

**Checked by.**  1. sym compared, VT_CONST|VT_SYM and c.i==0 (l.1146-1147).
2. !fmt_cap.wide l.1147 (the fa_at path l.1144 relies on attr_format_arg's capture).

**Tried.**  none

**Open.**  n3/n5 ran it through conditional arms.

## `fmt_vtop_cond`

- hash: 333efda6d1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when vtop is the result of the conditional parsed last.

**Needs.**  res_at/res_sv set by attr_format_cond_end and cleared when consumed

**Checked by.**  l.1153 via fmt_vtop_is

**Tried.**  none

**Open.**  nothing

## `fmt_arms_free`

- hash: 1efd6baf0c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the arm strings of A and empties it.

**Needs.**  a->n entries are owned strings

**Checked by.**  every entry was strdup'ed or moved in l.1195/1203

**Tried.**  none

**Open.**  nothing

## `fmt_cond_reset`

- hash: fa87191f8e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Drops every open conditional and the captured result (error recovery).

**Needs.**  none beyond the types

**Checked by.**  loops fmt_arms_depth to 0 l.1166

**Tried.**  none

**Open.**  nothing

## `attr_format_cond_begin`

- hash: 561222df79
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Opens an arms record for a conditional inside a format argument; NULL when too deep.

**Needs.**  1. depth below FMT_COND_DEPTH.
2. A NULL return is handled by the other entry points (they test !a).

**Checked by.**  1. l.1177.
2. arm l.1189 and end l.1213 return on NULL.

**Tried.**  none

**Open.**  Nesting deeper than 16 not run; depth overflow only loses checking.

## `attr_format_cond_arm`

- hash: 06d80db18a
- status: draft
- report: format-cond-arms-beyond-eight-unchecked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records vtop as one arm of ARMS: a literal, the arms of an inner conditional, or a non-literal.

**Needs.**  1. Every live arm is kept so each is checked as a format.
2. A dead arm is dropped.
3. Taken arm strings are owned exactly once.

**Checked by.**  1. NOTHING: arms past FMT_ARMS_MAX (8) are freed/marked non-literal (l.1194-1197, 1202-1205): format-cond-arms-beyond-eight-unchecked.md.
2. `live` argument l.1189 from cond.c l.206/236.
3. res.n zeroed l.1199.

**Tried.**  1: judged out/n5.c, n3.c (o0): 9th and 10th arm with a wrong conversion give no warning; 8 arms warn.

**Open.**  A dead arm that is an inner conditional leaves fmt_cap.res until cond_end frees it; no wrong result found.

## `attr_format_cond_end`

- hash: 05ee613d2d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finishes the conditional: its arms become fmt_cap.res and vtop is remembered as the result.

**Needs.**  vtop is the conditional result; depth was incremented by begin

**Checked by.**  l.1215 pairs with begin; both return paths in cond.c call it

**Tried.**  none

**Open.**  n3/n5 ran the end path with nested conditionals.

## `attr_format_arg`

- hash: a31c3328a2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Captures the format string, format_arg result or each following argument's type at the point an argument has been parsed.

**Needs.**  1. Format index/state agree with argno.
2. Arrays of args grow in steps of 8.
3. The format value on vtop is the literal captured.

**Checked by.**  1. l.1227, 1235, 1267.
2. l.1270.
3. fmt_vtop_literal/fmt_vtop_cond l.1229, 1242, 1254.

**Tried.**  none

**Open.**  n2.c, n4.c ran the capture and args paths; no format_arg (gettext) case run.

## `attr_deprecated_use`

- hash: 3f07773b61
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reports or queues (inside a parse_btype, or waiting for a sprintf-like call) the use of a symbol with deprecated/unsafe/unimplemented facts.

**Needs.**  1. A use inside the specifiers of a declaration that is itself deprecated is not reported (clang's rule: no deprecation warning inside a deprecated declaration; gcc warns for functions/variables named in typeof()/enum initialisers, clang and tcc do not).
2. Queue overflow (8) falls back to immediate report.
3. dep_call state is flushed before being overwritten.

**Checked by.**  1. line 295 queues every use while dep_btype_depth>0; attr_btype_end line 324 drops them when the declaration says deprecated. Same result as clang for p1.c lines 6-7 (verified: clang 6/7 silent, gcc warns), so not a defect; p1.c's expect lines follow gcc and give `o0`.
2. line 295.
3. line 302.

**Tried.**  p1.c (`o0` against gcc-style expectations; matches clang), p2.c control (no deprecated attribute on the declaration) warns correctly.

**Open.**  Pending overflow beyond 8 and yasc unsafe/unimpl paths not run.

## `attr_btype_begin`

- hash: c29aef8fe6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Enters a specifier scope and returns the queue mark.

**Needs.**  the mark must be the queue length at entry

**Checked by.**  line 315

**Tried.**  -

**Open.**  nothing

## `attr_btype_end`

- hash: a21799097f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Closes a parse_btype scope; reports the pending uses since MARK unless the specifiers are deprecated, then truncates the queue.

**Needs.**  1. Uses inside a deprecated declaration's specifiers are suppressed (clang's rule).
2. dep_pending_nb restored to mark.

**Checked by.**  1. line 324 (ad->attr_deprecated). Functions/variables named in typeof()/enum initialisers are suppressed too: clang does the same, gcc warns; a policy choice, not a defect.
2. line 327.

**Tried.**  p1.c lines 6-7 get no warning, as with clang (gcc warns).

**Open.**  Failure of the queue's depth on an error longjmp not looked at.

## `nodiscard_tag`

- hash: c6c63ca3f8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the struct/union/enum tag if it carries C23 nodiscard, else NULL.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  -

**Open.**  nothing

## `attr_call_result`

- hash: ae7de692d3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a call's result as a candidate for the unused-result warning, and moves a pending format-literal capture onto the result.

**Needs.**  1. unused_res cleared on every call.
2. fsym facts non-null before dereference.
3. vtop is the call's result.

**Checked by.**  1. line 391.
2. line 406 (short-circuit on attr_facts and peek).
3. both callers call it right after the call.

**Tried.**  p2.c ran the common path; the yasc implicit and by_type paths were not run.

**Open.**  unused-result by_type and yasc implicit paths not exercised.

## `attr_check_discard`

- hash: b0a7e2fd05
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Warns if the statement drops the recorded call result, provided vtop is still the same value.

**Needs.**  1. fs non-null.
2. vtop unchanged since the call (compared field-wise).
3. f non-null in the by_type and attribute paths.

**Checked by.**  1. line 432.
2. lines 435-438.
3. fs is a tag or function with facts by attr_call_result (lines 383, 406); implicit path checks nothing.

**Tried.**  Verifier's p4.c (yasc, warn_unused_result, `@discard(get(v)); get(v);`) ran 14 of 28 lines incl. the warning: same.

**Open.**  by_type (nodiscard tag) and yasc implicit paths not run.

## `attr_discard_result`

- hash: 1ceccde5d3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forgets the recorded call result for @discard(e).

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  p4.c (`@discard`): same.

**Open.**  nothing

## `attr_format_capture`

- hash: 08e8132ace
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the string literal just parsed as the format candidate.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  Verifier's p3.c (-Wformat: %N$ operands, flags/width/precision, a ?: format, scanf %7s, strftime %E/%O/%-d, one wrong %d) ran it: same.

**Open.**  nothing

## `attr_format_capturing`

- hash: cd3f7ce3d3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns whether a format argument is being parsed.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  Verifier's p3.c (-Wformat: %N$ operands, flags/width/precision, a ?: format, scanf %7s, strftime %E/%O/%-d, one wrong %d) ran it: same.

**Open.**  nothing

## `attr_format_begin`

- hash: 87d4a43b23
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Allocates the per-call format check record, or the shared 'off' record.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  -

**Open.**  nothing

## `attr_format_before`

- hash: 61444857ab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Arms/saves literal capture before the format argument is parsed.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  Verifier's p3.c (-Wformat: %N$ operands, flags/width/precision, a ?: format, scanf %7s, strftime %E/%O/%-d, one wrong %d) ran it: same.

**Open.**  nothing

## `fmt_conv_class`

- hash: b396b51f4d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a conversion character to its class, 0 if unknown.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  Verifier's p3.c (-Wformat: %N$ operands, flags/width/precision, a ?: format, scanf %7s, strftime %E/%O/%-d, one wrong %d) ran it: same.

**Open.**  nothing

## `fmt_strftime_conv`

- hash: 58f3c5a59f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Checks one strftime conversion's flags, width and modifier and returns past it.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  Verifier's p3.c (-Wformat: %N$ operands, flags/width/precision, a ?: format, scanf %7s, strftime %E/%O/%-d, one wrong %d) ran it: same.

**Open.**  nothing

## `fmt_dollar`

- hash: b0b133e540
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses an N$ operand number for printf/scanf with range checks and used-bitmap growth.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  Verifier's p3.c (-Wformat: %N$ operands, flags/width/precision, a ?: format, scanf %7s, strftime %E/%O/%-d, one wrong %d) ran it: same.

**Open.**  nothing

## `attr_cur_line`

- hash: 1da243efa0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the line a diagnostic would be given now: the line of the nearest real file (past ':asm:'/':paste:'), minus one when the current token is first on its line and not from a macro.

**Needs.**
1. `file` is the file being read (or NULL).
2. A beginning-of-line token has already consumed the newline (line_num is one ahead).

**Checked by.**
1. line 37-38, 39 (NULL -> 0).
2. line 39 (TOK_FLAG_BOL and !macro_ptr).

**Tried.**  p1 (judge: same): a call whose name and arguments sit on separate lines, through a macro; warnings were on the right lines.

**Open.**  Line 38 (':'-file skipping) not reached.

## `attr_warn`

- hash: c527d68b11
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits a once-per-place warning for option OPT and returns whether it was shown.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  ran in p1, p3, p4 (judge same).

**Open.**  nothing

## `dep_fixit`

- hash: ce4d34a6c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Gives the 'use X instead' note and fix-it for a deprecated libc function, preferring the size-aware snprintf note.

**Needs.**
1. S is a function Sym.
2. LINE is the line of the name.
3. The note follows a shown warning.

**Checked by.**
1. line 110.
2. caller dep_report (line passed from attr_cur_line).
3. dep_report: only called under `if (shown)`.

**Tried.**  p2, p3: sprintf notes; no wrong output seen. p2 is judged `o0` only because its own `// expect-warning` sits on line 9: both sprintf names are on line 8, where tcc, gcc and clang all put the two warnings (opus verification), so not a bug.

**Open.**  Fix-it branch (121-122) not reached; tcc_fixit internals not read.

## `fmt_call_free`

- hash: 0abf9a77c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees a FmtCheck's format strings, array, args and fa_str and zeroes it.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  p4 (opus verification: an error inside the arguments of a format-checked printf, then recovery; and a normal -Wformat check): 8 of 8 lines ran, judge same.

**Open.**  nothing

## `attr_checks_recover`

- hash: bc6eea549d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Resets pending deprecated state, the waiting call, conditional-arm state and frees all open format-call records after an error.

**Needs.**
1. Every piece of state of this file that an unwound parse leaves is reset.

**Checked by.**
1. lines 153-158 (dep_pending, dep_call, fmt arms, fmt_calls); fmt_cap and unused_res are not reset here (attr_checks_reset does).

**Tried.**  p4 (opus verification): an error inside sprintf's arguments inside a format-checked printf; recovery ran all 8 lines, the next function's -Wformat and deprecated warnings came out right (judge same). The deprecated warning of the call with the error is dropped on purpose (call.c, call_arg_checks_mark comment).

**Open.**  Whether fmt_cap.armed/sym and unused_res.fsym staying set after recovery matters; not examined.

## `attr_decl_place`

- hash: 6609d03270
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records the file and line (0: current) of a declaration in F, for the 'declared here' note.

**Needs.**
1. LINE is the declaration's line in the file being read, or 0.

**Checked by.**
1. line 168 (attr_cur_line); NULL name skipped at 165.

**Tried.**  p1: note lines were right.

**Open.**  Callers' LINE values in attribute.c not traced.

## `attr_note_at`

- hash: 5621dab81c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Emits a note at FILE:LINE under the file name FILE, only if the warning was shown.

**Needs.**
1. The preceding warning was shown (diag_last_shown).
2. diag_replay_file restored after the note.

**Checked by.**
1. line 177.
2. line 181 (no early exit between 179 and 181).

**Tried.**  p1-p3: notes only after shown warnings.

**Open.**  diag_last_shown refers to the last warning, not necessarily the one just issued by the caller, if attr_warn emitted nothing (e.g. dedup): attr_warn sets it via tcc_state->diag_last_shown, so consistent.

## `dep_wanted`

- hash: 607da1e4ed
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when F is deprecated, not suppressed and the warning is on.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing

**Open.**  nothing

## `unsafe_wanted`

- hash: ff466aaa7a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for a yasc_unsafe function in yasc code outside unsafe and C sections with the warning on.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing

**Open.**  nothing

## `unimpl_wanted`

- hash: b38516c499
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for an unimplemented stub with the warning on.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing

**Open.**  nothing

## `dep_report`

- hash: 1852621422
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reports the use of S at LINE as unimplemented, deprecated or unsafe (first match), with a fix-it and a declared-here note.

**Needs.**
1. F (sym_facts_peek) is non-NULL.
2. The three predicates choose the right message.
3. Notes only after a shown warning.

**Checked by.**
1. attr_deprecated_use (line 292) checks F under the same predicates at the name; the delayed paths (attr_dep_call_flush/report, attr_btype_end) re-test nothing: NOTHING for the predicates still holding at report time (suppress/unsafe_depth could change between name and report).
2. lines 209, 220, 223.
3. attr_note_at line 177.

**Tried.**  p1-p3: correct messages and lines; the NOTHING part: no program found where state changes between name and delayed report (p1-p3 only).

**Open.**  Facts NULL dereference if facts vanished between the use and the delayed report: not tried.

## `dep_call_waits`

- hash: 93f28b6e42
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when S is a direct call-position deprecated sprintf/vsprintf/strcpy/strcat that must wait for its arguments.

**Needs.**
1. S is a plain function name followed by '('.
2. Builtins are on.

**Checked by.**
1. line 250.
2. line 251.

**Tried.**  p2, p3: nested and sizeof/typeof uses.

**Open.**  nothing

## `attr_dep_call_flush`

- hash: 8b4c33237f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reports a waiting function that no call took, and clears the wait.

**Needs.**
1. dep_call.s is cleared before reporting (no recursion).

**Checked by.**
1. line 263.

**Tried.**  p3: ternary/comma/sizeof uses.

**Open.**  nothing

## `attr_dep_call_take`

- hash: 2ac26c3b9f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Hands the waiting report to the call of FSYM (returns its line or -1) or flushes it when the callee differs.

**Needs.**
1. Only one waiting function at a time.
2. Returns nonzero exactly when a waiting report was taken.

**Checked by.**
1. attr_deprecated_use flushes before setting (line 301).
2. lines 271-279.

**Tried.**  p2 nested sprintf: two warnings on line 8, as gcc and clang give. p2 is judged `o0` only because its own `// expect-warning` sits on line 9: both sprintf names are on line 8, where tcc, gcc and clang all put the two warnings (opus verification), so not a bug. p3, p4 same.

**Open.**  nothing

## `attr_dep_call_report`

- hash: a743f42a86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to dep_report with the call's object-size record.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing

**Open.**  nothing

## `fmt_directive`

- hash: f6ec6f23ac
- status: draft
- report: format-printf-length-flag-precision-validity-unchecked.md, format-scanf-m-flag-ignored.md, format-wide-string-argument-unchecked.md, format-scanf-dollar-operand-used-twice-not-warned.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Reads the next directive of a format string (printf, scanf, strfmon, strftime): skips flags, width, precision, `$` numbers and length modifier, classifies the conversion, warns on malformed directives, and registers the arguments it takes (`*` first) through fmt_use; returns 0 at the end or when the check stops.

**Needs.**
1. `%%` and text between directives are skipped without consuming an argument.
2. Flags, width, precision and `*`/`N$` are scanned to the right place, also at the end of the string (no read past NUL).
3. The length modifier is one the conversion takes (printf: h, hh, l, ll, L, j, z, t only with fitting conversions).
4. The flags/precision used are ones the conversion takes; no repeated or contradicting flags.
5. scanf `m` selects `char **` instead of `char *` and is invalid on other conversions.
6. `*` arguments are consumed before the main argument, in order; `N$` and sequential numbering are not mixed.
7. A conversion that takes no argument (`%m`, scanf `*`) consumes none.
8. Unknown or missing conversion characters are said and stop the check.
9. `[` sets in scanf are skipped to their `]`, honouring `^]`.
10. The line of a warning is the line of the argument concerned.
11. The `$` operand number is in range and recorded as used; overflow of the number is caught.
12. The argument type matches the conversion (done in fmt_type_ok, which this function drives through cur_*).

**Checked by.**
1. 776-788
2. 820-843 (the `i && *p++ != '.'` step is undone at 827); end-of-string 881 (and fmt_dollar 694)
3. NOTHING (854-880 only parse; only the type check later reads lm)
4. NOTHING
5. NOTHING (851-852 drops the `m`)
6. 915-916, 934; fmt_dollar 707-711, 834-837
7. 917-925
8. 881-891
9. 892-906
10. 790
11. fmt_dollar 712-726 (n capped at 100000)
12. fmt_type_ok (called from 916/936); wide pointers: NOTHING (accepts any pointer)

**Tried.**
- 3: out/a1.c `%hs %hf %lp %llc` with correct arguments: no warning, gcc warns (report: format-printf-length-flag-precision-validity-unchecked.md)
- 4: out/a1.c `%#s %+s %0p %.c %.p %--d %0-d "% +d"`: no warning (same report)
- 5: out/a2.c `%ms` with char *, `%s` with char **, `%md`: no warning (format-scanf-m-flag-ignored.md)
- 12: out/a3.c `%ls`/`%S`/scanf `%lc` with char*, double*, int*: no warning (format-wide-string-argument-unchecked.md)
- 6, 11: out/a4.c, out/c1.c `$` and `*` mixes, `%1$*2$d` with double, out of range, `%99999999999$d`, unused/skipped numbers: same messages as gcc
- 1, 2, 8: out/b2.c `%5%`, `%`, `%l`, `%d%`, `%y`, `%1$y`, strfmon `%=*i %^+10#5.2i %Ln`: warnings as gcc (text differs in places)
- scanf ranks and `%n %p %5c %[a-z] %*d`: out/b1.c, same as gcc
- 9: `[` sets only exercised through `%[a-z]` and `%m[a]`; not `%[^]]`.
- Verifier: a4, b1, b2, c1 first judged o0 only through wrong expect marks (a4 line 9 is a valid format, gcc and tcc silent; b1 23/27, b2 22/23, c1 23 are warned by gcc and tcc alike but carried no mark); marks corrected, all four judge same.

**Open.**  Strftime and `%[^]...]` paths and the 'I' flag barely run. scanf "used more than once" (`%1$d %1$d`) is not warned (gcc does): format-scanf-dollar-operand-used-twice-not-warned.md (verifier, out/d1.c, o0). The `%hhu` message names `unsigned int` where gcc says `int`.  Weak on the strfmon branch.

## `attr_checks_reset`

- hash: ac838826d0
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial: resets all per-TU attribute, deprecated, unused-result, and `-Wformat` capture/conditional state and frees pending heap buffers at unit start and end.

**Needs.**  none beyond the types

**Checked by.**  Lines 1338-1353 reset `dep_pending_nb`, `dep_btype_depth`, `attr_deprecated_suppress`, `dep_call.s`, `fe_conv_quiet`, `unused_res.fsym`, `fmt_cap.*`, `fmt_cond_reset()`, `fmt_calls`, `fmt_arms_free(&fmt_cap.res)`, and `fmt_cap.str`.

**Tried.**  17 of 18 lines ran in every test (`state.c:230,455`); line 1350 (`fmt_call_free` loop) runs only after an unrecovered error mid-call.

**Open.**  none

## `fmt_type_ok`

- hash: cea136f25d
- status: draft
- report: format-printf-n-argument-type-unchecked.md, format-wide-string-argument-unchecked.md, format-scanf-m-flag-ignored.md, format-complex-char-ptr-accepted.md, format-bitint-argument-accepted.md, format-scanf-const-pointer-unchecked.md, format-scanf-p-accepts-array-pointer.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if an argument of type `type` satisfies the current `printf`, `scanf`, or `strfmon` conversion (including `*` width/precision), or 0 to trigger a `-Wformat` type-mismatch diagnostic.

**Needs.**
1. Scalar `strfmon` conversions reject vector/complex arguments, promote `float` to `double`, and require `long double` for `L` or `double` otherwise.
2. `printf` applies default argument promotions (`char`, `short`, `_Bool` to `int`; `float` to `double`) only for standard non-vector, non-complex, non-`_BitInt` types.
3. `*` width/precision accepts only `int` (or `unsigned int`) after promotion, rejecting `_BitInt`, vectors, and complex types.
4. `printf` integer conversions (`%d`, `%u`, etc.) match the promoted rank of `lm` and reject `_BitInt`, vectors, and complex types; `%n` requires a non-`const` integer pointer matching `lm`.
5. `printf` `%c`/`%lc`/`%C` accept `int` (or `wint_t` rank); `%s` requires a pointer to scalar `char` (`VT_BYTE`, not complex/vector/`_BitInt`), and `%ls`/`%S` require `wchar_t *`.
6. `printf` `%p` accepts object or function pointers; `%f`... requires `long double` for `L` or `double` otherwise (rejecting `_Float16`, vectors, complex).
7. `scanf` integer conversions and `%n` require a non-`const` pointer to the scalar integer type named by `lm` (not complex/vector/`_BitInt`).
8. `scanf` `%s`/`%c`/`%[` require a non-`const` pointer to `char` (or `char **` when `m` is set, rejecting `m` elsewhere), and `%ls`/`%S`/`%C` require `wchar_t *`.
9. `scanf` `%p` requires a non-`const`-target `T **` (`void **`), rejecting `const` pointees (`void * const *`) and pointers to arrays (`int (*)[4]`).
10. `scanf` `%f`... requires a non-`const` pointer to scalar `long double` (`L`), `double` (`l`), or `float` (otherwise).

**Checked by.**
1. `attr_checks.c:1067-1074`.
2. `attr_checks.c:1075-1082` (promotions for `VT_BYTE`/`VT_SHORT`/`VT_BOOL`/`VT_FLOAT`); NOTHING for `!IS_BITINT(t)` (promotions strip `VT_BITINT` from `_BitInt(8)`/`_BitInt(16)`).
3. `attr_checks.c:1083-1084` (`fmt_int_match(t, VT_INT)`); NOTHING for `_BitInt` in `fmt_int_match` (`attr_checks.c:1053-1058`).
4. `attr_checks.c:1088-1092`; NOTHING for `%n` (`case 'n'` missing from `printf` switch, `cur_conv == 'n'` at 1090 is unreachable under `case 'd'/'u'`; `format-printf-n-argument-type-unchecked.md`); NOTHING for `_BitInt` (`format-bitint-argument-accepted.md`).
5. `attr_checks.c:1093-1098`; NOTHING for `wchar_t *` check on `%ls`/`%S` (`return is_ptr` at 1097; `format-wide-string-argument-unchecked.md`); NOTHING for `!(pt->t & (VT_VECTOR | VT_COMPLEX))` or `!IS_BITINT(pt->t)` at 1098 (`format-complex-char-ptr-accepted.md`, `format-bitint-argument-accepted.md`).
6. `attr_checks.c:1099-1104`.
7. `attr_checks.c:1109-1116`; NOTHING for `!(pt->t & (VT_VECTOR | VT_COMPLEX))` at 1115 (`format-complex-char-ptr-accepted.md`), NOTHING for `!IS_BITINT(pt->t)` at 1115-1116 (`format-bitint-argument-accepted.md`), NOTHING for `!(pt->t & VT_CONSTANT)` (`format-scanf-const-pointer-unchecked.md`).
8. `attr_checks.c:1117-1120`; NOTHING for `m` flag vs plain `%s` (`format-scanf-m-flag-ignored.md`), NOTHING for `wchar_t *` on `%ls`/`%S`/`%C` (`format-wide-string-argument-unchecked.md`), NOTHING for `!(pt->t & (VT_VECTOR | VT_COMPLEX))` or `!(pt->t & VT_CONSTANT)` at 1120 (`format-complex-char-ptr-accepted.md`, `format-scanf-const-pointer-unchecked.md`).
9. `attr_checks.c:1121-1122`; NOTHING for `!(pt->t & VT_ARRAY)` (`format-scanf-p-accepts-array-pointer.md`) or `!(pt->t & VT_CONSTANT)` (`format-scanf-const-pointer-unchecked.md`).
10. `attr_checks.c:1123-1129`; NOTHING for `!(pt->t & VT_CONSTANT)` (`format-scanf-const-pointer-unchecked.md`).

**Tried.**  `out/fmt_type_ok_cov.c` (`same`, 51/55 lines ran; untested lines are 1091 dead code, 1097/1119/1130 known bugs), `out/fmt_type_ok_bf.c` (`same`, confirms `long long : 4` bit-field is promoted before `fmt_type_ok`), `out/fmt_type_ok_v8c.c` (`same`, `vector_size` on `char` uses `VT_STRUCT` in TCC so `%s`/`%hhd` already warn).

**Open.**  Validity of printf/scanf length modifiers, flags, and precision (`format-printf-length-flag-precision-validity-unchecked.md` in `fmt_directive`); `printf` `%lc`/`%C` when `wint_t` differs in signedness under `-Wformat-signedness` (not supported by TCC).

## `attr_format_end`

- hash: 3ac34e8ff4
- status: draft
- report: format-sret-call-arguments-off-by-one.md, format-security-misses-nonadjacent-first-arg.md, format-arg-conditional-arms-dropped.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Finalizes `-Wformat` / `-Wformat-security` / `format_arg` state at the end of a call, checking every captured literal format arm and reporting non-literal-without-args, extra-args, and unused-`$`-args warnings.

**Needs.**
1. When the call has `fa_idx`, transfers `fc->fa_str` to `fmt_cap.fa_pending` so `attr_call_result` propagates the literal (and any conditional arms) to an enclosing format call.
2. When `fc->state == 1` (format argument never reached due to too few arguments), restores `fmt_cap.armed` and `fmt_cap.seen`.
3. Emits `-Wformat-security` when `fc->nonliteral && fc->first` and zero format arguments were passed (`nb_args < fc->first`, excluding any hidden `sret` pointer).
4. Runs `fmt_run` on every captured literal arm in `fc->fmts`, passing `fc->args` only when `fc->state == 2` (`fc->first != 0`, not `va_list`), and frees each arm.
5. Emits `"too many arguments for format"` or `"unused arguments in '$'-style format"` only when every arm had leftovers (`!other`) and no arm was non-literal (`!fc->nonliteral`).
6. Frees `fc` and pops `fmt_calls` stack if `fc` is at top.

**Checked by.**
1. `attr_checks.c:1281-1287`; NOTHING for conditional arms passed through `format_arg` (`attr_format_arg:1227-1234` checks only `fmt_vtop_literal()` and drops `fmt_vtop_cond()`, leaving `fmt_cap.seen == 1` so neither `-Wformat` nor `-Wformat-security` fires; `format-arg-conditional-arms-dropped.md`).
2. `attr_checks.c:1288-1293`.
3. `attr_checks.c:1294-1296`; NOTHING for `first > idx + 1` (`1294` tests `nb_args <= fc->idx` instead of `nb_args < fc->first`; `format-security-misses-nonadjacent-first-arg.md`); NOTHING for hidden `sret` argument counted in `nb_args` (`call.c:2012,2038,2180`; `format-sret-call-arguments-off-by-one.md`).
4. `attr_checks.c:1298-1318` (and `attr_format_cond_arm` drops arms past `FMT_ARMS_MAX` = 8: `format-cond-arms-beyond-eight-unchecked.md`).
5. `attr_checks.c:1320-1326`.
6. `attr_checks.c:1327-1330`.

**Tried.**  `out/attr_format_end_cov.c` (`same`, 38/40 lines ran; only 1291-1292 error-recovery lines for too-few-arguments did not run, because `call.c:2178` errors out before `call_arg_checks_end` on prototype calls).

**Open.**  Mixed-arm conditional where one arm is non-`$` with extra args and another arm is `$`-style with unused args (`myp(c ? "%1$d" : "b", 1, 2)`) emits both `"too many arguments"` and `"unused arguments in '$'-style format"` (matching GCC; Clang emits one warning).
