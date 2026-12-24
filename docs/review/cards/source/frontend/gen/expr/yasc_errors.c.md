# source/frontend/gen/expr/yasc_errors.c

## `yasc_catch`

- hash: 21dd392835
- status: draft
- report: catch-block-stale-stmt-diverges.md, catch-noreturn-arm-rejected-in-dead-code.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites+reports

**Says.**  Lowers `EU catch [|e|] arm` into a test of the error half: the success path yields the payload, the error path
yields the arm's value or leaves; a completing block arm makes the whole expression void.

**Needs.**
1. The operand is an error union.
2. The operand is read once, and the arm cannot change what the success path reads.
3. The error test jumps to the success path exactly when the error is 0.
4. `completes` is true exactly when the block arm can reach its end.
5. A void expression arm that cannot complete owes no value, wherever the `catch` stands.
6. Both paths write the same result vreg with the payload type (arm converted to it, side effects of the arm kept).
7. The error path does not fall into the success path.
8. `|e|` is visible in the arm only, and holds the error.
9. Code reachability after the `catch` is what it was before it.
10. A label inside a block arm (goto, case) gets correct control flow.

**Checked by.**
1. 612
2. 628 (lvalue copied to a temp)
3. 632-633, 651
4. 659, only partly: `stmt_diverges` can be left over from a nested block (report)
5. 666-667, wrong when the `catch` is already in CODE_OFF code (see Open)
6. 675-679, 696-700
7. 661, 682 (depends on 4)
8. 640, 685-689
9. 694, 704
10. NOTHING

**Tried.**
- 10: `case` label in a block arm, `goto` into a `|e|` arm, `catch` before the first `case`: same (out/g.c).
- 2, 6: arms `y += 3`, `y++`, `y = a + b`, narrow signed char: tcc matched the hand-computed values (out/a.c; its
  `expect:` lines are wrong, so the judge's "o0" on it is not a bug).
- 2, 6: nested `catch`, `&&`/`||`/`?:` around it, _Bool and pointer payloads, `continue` from the arm: same (out/e.c).
- File-scope `sizeof(f(1) catch 0)`: same (out/c.c).

**Open.**
- Condition 5, filed at verification as catch-noreturn-arm-rejected-in-dead-code.md (judge `error` on valid code): out/b.c, `if (0) { int v = f(x) catch abort(); }`
  is rejected with `cannot convert 'void' to 'int'`. Line 666 requires `!(saved_nocode_wanted & CODE_OFF_BIT)`, so in
  dead code a noreturn arm is treated as completing. A valid program is refused.
- Only -O0 front-end behaviour matters here; conditions marked "same" are attacked, not proved.
- Seen outside this function, not examined: `u = f(100);` as a statement, with `u` an `!int`, is rejected as
  "an error union is discarded".

## `yasc_return_stmt`

- hash: 0bdbe05149
- status: draft
- report: yasc-ternary-of-errors-returned-as-success.md
- by: Antigravity, 2026-12-16
- kind: rewrites+reports

**Says.**  Deciding: lowers `return` in a `!T` function for empty `return;`, error-union forwarding (splitting error vs success exits so `errdefer` runs on errors), error-set values, or payload values.

**Needs.**
1. `return;` must error unless payload is `void`; `return expr;` in `!void` must error if `expr` is a payload value.
2. Returning a `!U` expression must require `vtop->type.ref == eu.ref`, stabilize lvalues (`eu_stabilize`), and branch on `eu_error_of()` so `gen_return_emit(1, 1)` runs `errdefer`+`defer` on the error path and `gen_return_emit(1, 0)` runs `defer` on the success path with `nocode_wanted` restored.
3. Returning an error-set value must encode it via `eu_from_error` and emit `gen_return_emit(1, 1)` (error exit).
4. Returning a payload value must set `yasc_returning = 1` around `gen_assign_cast(&eu.ref->type)`, pack via `eu_from_value`, and emit `gen_return_emit(1, 0)`.

**Checked by.**
1. Lines 724-731, 758-759.
2. Lines 734-750 (`eu_stabilize`, `eu_error_of`, `tcc_ir_codegen_test_gen`, `saved_nocode_wanted`, `gen_return_emit(1, 1)`, `gen_return_jump`, `gen_return_emit(1, 0)`).
3. Lines 752-757 (`eu_from_error`, `gen_return_emit(1, 1)`).
4. Lines 760-764 (`yasc_returning`, `gen_assign_cast`, `eu_from_value`, `gen_return_emit(1, 0)`). Upstream `?:` of errors loses error type before reaching line 752 (`yasc-ternary-of-errors-returned-as-success.md`).

**Tried.**  `out/yasc_err1.c` and `out/yasc_lt_ret.c` (`same`; 33 of 36 lines covered, missing only the 3 `tcc_error` diagnostic lines 727, 738, 759).

**Open.**  none

## `error_value`

- hash: 2862fc850c
- status: draft
- report: yasc-error-name-parenthesized-macro-rejected-in-saved-body.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Parses `.NAME` after `error` and pushes the error number as an int of type anyerror, recording the name.

**Needs.**  1. tok is '.' and a name follows.
2. value in 1..65535.
3. two hashed names do not share a value.
4. the name/value pair is recorded for messages.

**Checked by.**  1. yasc_errors.c:209-210, 220-221.
2. check_error_range, line 222.
3. NOTHING in this function; a later check refuses it (out/collide.c: 'error.Err59 and error.Err482 have the same value').
4. note_error_name, line 224.

**Tried.**  out/collide.c: FNV collision Err59/Err482 gives a compile error, not a wrong comparison.

**Open.**  The parenthesized-macro path of pp_error_name (open report) not looked at.

## `error_from`

- hash: 2bd3812ca8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Parses `error_from(x)`, casts the int to int and gives it type anyerror.

**Needs.**  1. x is an integer type and not a union.
2. an lvalue is loaded to a register.
3. the value is in 1..65535 (0 would read as no error).

**Checked by.**  1. line 240.
2. lines 243-244.
3. NOTHING.

**Tried.**  out/p3.c: error_from(300) round trips through catch. Range 0 and >65535 not run.

**Open.**  Whether error_from(0) should be refused.

## `yasc_errunion_wrap`

- hash: c7da218949
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Replaces the declarator's type T by an unsigned long long whose ref node records the payload T.

**Needs.**  1. T is void, bool, an integer of at most 32 bits or a pointer, not array/vla/complex/vector/bitfield.
2. storage bits stay off the payload.
3. equal payloads share one node.

**Checked by.**  1. lines 349-356.
2. lines 357 and 368.
3. loop 359-361.

**Tried.**  out/p1.c: signed/unsigned char, short, bool, int payloads; out/p3.c: !void. (p1.c was judged `o0` because its own `// expect: err 5` line was wrong: all(1) fails first with error.Bad, so r = 6 and tcc rightly prints no "err 5"; the verifier removed that line and p1.c is `same`.)

**Open.**  Enum and error-set payloads not run.

## `eu_payload_is_ptr`

- hash: 1905f3102b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True when the payload type is a pointer.

**Needs.**  none beyond the types

**Checked by.**  trivial (PTR_SIZE 8 only; never built for ARM).

**Tried.**  Compiled only when PTR_SIZE == 8 (x86_64-tcc); the judge of this pack runs armv8m-tcc, so no judged program can reach it. Verifier, by hand with tcc_run_x86: a `!int *borrows(static)` result through catch prints right at -O0 and -O2 (no line counts: yasc_errors.c is not in the instrumented x86_64 build).

**Open.**  unreachable: compiled only under `#if PTR_SIZE == 8` (yasc_errors.c:386), so of the judged compilers only x86_64-tcc has it; its callers eu_value_of (line 438) and eu_from_value (line 459) run only for a yasc error union (`!T`, reached from yasc_errunion_wrap / try / catch, lines 524, 585, 698, 763), and the judge refuses yasc programs in its x86_64 mode by design (review_pipeline.py:579/582 "yasc programs are judged on armv8m-tcc only"). Rework (claude-opus-5-5, 2026-12-10): out/rw_x86_ptr.c (`!int *borrows(static)` through try, catch |e| and a catch default), judged with the x86_64 mode forced for this one function: "rejected: yasc programs are judged on armv8m-tcc only"; by hand with tcc_run_x86 it prints the stated output at -O0 and -O2.

## `eu_stabilize`

- hash: a56302948d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Loads an lvalue union into a temp vreg so both halves read the same value.

**Needs.**  1. an lvalue is read once.
2. the temp is a 64-bit unsigned.
3. without IR it does nothing.

**Checked by.**  1. lines 396-404.
2. line 400.
3. line 396.

**Tried.**  out/p1.c: try on a global and on an array element; out/p2.c: try arr[i++] evaluates i++ once.

**Open.**  Volatile lvalues not run.

## `eu_as_u64`

- hash: 74cb4f61c9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Retypes vtop as unsigned long long with no ref.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  nothing

**Open.**  nothing

## `eu_error_of`

- hash: b1ab7d36b4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Shifts the union right by EU_ERR_SHIFT and types the int as anyerror.

**Needs.**  1. vtop is a 64-bit union.
2. the shift is logical.

**Checked by.**  1. yasc_try line 566.
2. eu_as_u64, lines 410-411 (unsigned).

**Tried.**  out/p1.c, p2.c, p3.c: errors read back right.

**Open.**  nothing

## `eu_value_of`

- hash: 73e1fab263
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Extracts the payload of a union as type PT (void gives a void 0).

**Needs.**  1. the payload is in the low word and extends per PT.
2. a pointer payload is masked (64-bit hosts only).

**Checked by.**  1. lines 446-447.
2. lines 437-445.

**Tried.**  out/p1.c: signed char, short, uchar, ushort, bool, int with negative values; out/p3.c: !void.

**Open.**  Pointer payloads (PTR_SIZE 8) cannot run on ARM.

## `eu_from_value`

- hash: de8926ecb1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Turns a value of the payload type into a union with error 0.

**Needs.**  1. the value is already cast to the payload type.
2. sign extension does not reach the error half.
3. a void payload pushes 0.

**Checked by.**  1. callers: gen_assign_cast, lines 523 and 761.
2. lines 469-470 (through unsigned int).
3. lines 453-457.

**Tried.**  out/p1.c: negative payloads -5, -300, -1..-4 stay values.

**Open.**  nothing

## `eu_from_error`

- hash: 7fc2f91301
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Turns an error number into a union with the error in the high word.

**Needs.**  1. the error number is non-negative, 16 bit.
2. the shift is done in 64 bits unsigned.

**Checked by.**  1. check_error_range and set membership in the callers.
2. lines 479-483.

**Tried.**  out/p1.c, p3.c: errors returned and compared right.

**Open.**  nothing

## `yasc_errunion_misuse`

- hash: 0a29f36c08
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Reports 'an error union needs try or catch here'.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  misuse.c (verifier, `// diag:` with `// expect-error:`, `g(v) + 1`): `same`, 2 of 2 lines.

**Open.**  nothing

## `yasc_errunion_discarded`

- hash: b3787d5857
- status: draft
- report: errunion-assignment-statement-rejected-as-discard.md, yasc-errunion-assignment-statement-rejected-as-discard.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Reports 'an error union is discarded'; it also fires on the valid statement `r = v;` for a !T variable.

**Needs.**  1. it is called only for a real discard of a produced union.

**Checked by.**  NOTHING: its caller block.c:1607 (yasc_verify_discard) also reaches it for an assignment result.

**Tried.**  out/asg2.c and out/asg.c: a valid assignment is rejected (new bug). discard.c (verifier, `(g(v), 1)` with `// expect-error:`): the error is right; the verdict is `o0` only because yasc also prints its own "ignoring return value of 'g'" warning on that line, not a defect of this function.

**Open.**  vpop_discarded (comma operand, for increment) probably has the same fault; not run.

## `yasc_verify_errors_assign`

- hash: 797eb03bb6
- status: draft
- report: yasc-ternary-of-errors-returned-as-success.md, yasc-errunion-store-int-warns-sign-conversion-to-u64.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Converts a stored value into a union (value or error), refuses a union stored elsewhere, and checks error-set membership.

**Needs.**  1. union to union needs the same payload node.
2. an error set goes to a union through the error path.
3. a !void takes no value.
4. a constant error is a member of the target set.
5. a set lies within the target set.
6. an int is not an error.

**Checked by.**  1. line 512.
2. lines 516-519.
3. lines 521-522.
4. lines 537-541.
5. lines 544-549.
6. lines 552-553.

**Tried.**  out/p1.c, p2.c, p3.c ran the value and error paths; the set-mismatch errors (539-553) not run. signw.c (verifier): `!int r = v;` gets a false -Wsign-conversion warning about unsigned long long from verify_assign_cast before this function runs: yasc-errunion-store-int-warns-sign-conversion-to-u64.md.

**Open.**  Set conversion errors untested. The ternary-of-errors report is a caller of this path.

## `yasc_try`

- hash: 5d002df277
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites+reports

**Says.**  Unwraps a union: on an error returns the same bits from the function, else yields the payload.

**Needs.**  1. the operand is a union and the function returns one.
2. not in a defer body.
3. the operand is evaluated once.
4. nocode_wanted is restored after the return arm.
5. the payload type comes from the operand.

**Checked by.**  1. lines 566-571.
2. line 568.
3. line 573.
4. lines 577 and 584.
5. lines 572 and 585.

**Tried.**  out/p1.c: all payload widths; out/p2.c: try arr[i++] and two trys in one expression; out/p3.c: try on !void.

**Open.**  try in dead code and with errdefers in loops not run.

## `catch_store`

- hash: 984f5a87e0
- status: draft
- report: catch-block-stale-stmt-diverges.md, catch-noreturn-arm-rejected-in-dead-code.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Copies vtop into the result vreg shared by both catch arms and pops it.

**Needs.**  1. the value is in a register (gv).
2. both arms use the same vreg and type.

**Checked by.**  1. line 592.
2. callers at 678 and 699 pass the same pt.

**Tried.**  out/p1.c, p3.c: catch with plain and signed narrow values.

**Open.**  Catch-arm faults are open reports elsewhere.

## `yasc_errors_reset`

- hash: 61953c9e06
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Drops the file's per-compilation state (interned nodes, anyerror set, name table, errname type) after an error or at finish.

**Needs.**  1. Every file-static pointer into freed Sym pools is cleared.
2. err_names is freed and nb_err_names zeroed.

**Checked by.**  1. yasc_errors.c:53,58 clear eu_nodes, anyerror_set, errname_type.ref. Not cleared: last_error_name (an int token, only read right after error_value sets it).
2. :54-56.

**Tried.**  e1-e3.c (claude-opus-5-5) ran all 8 lines (state.c calls it at the end of every compile, not only after an error): same. A later compile in the same process is not reachable from the judge.

**Open.**  A second compilation after an error in the same process was not run.

## `note_error_name`

- hash: b0f1e1defc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends (value, name, flags) to the name table unless the same pair is already there.

**Needs.**  1. realloc result is kept (tcc_realloc aborts on failure, never NULL).
2. nb_err_names fits int.

**Checked by.**  1. libtcc.c: tcc_realloc (errors out).
2. Bounded by distinct pairs in the source.

**Tried.**  e1-e3.c (claude-opus-5-5): sets with explicit and implicit values: same (9 of 9 lines).

**Open.**  Same value with two names is kept as two rows by design; collisions are diagnosed elsewhere (see hashed_error).

## `value_of_error_name`

- hash: 89a85de0f6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the value of the first table row with this name, or -1.

**Needs.**  1. A name has one value (a name given two values would answer with the first).

**Checked by.**  1. Not here; a redeclaration with another value is caught by the caller side (the explicit-value check). Not exercised further.

**Tried.**  e1.c (claude-opus-5-5): same (5 of 5 lines).

**Open.**  Redefinition of a name with a different value in a second set was not tried.

## `error_value_str`

- hash: 3ad2cc517c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Formats `error.NAME` (preferring PREFER among names with that value) or `error N` for diagnostics.

**Needs.**  1. buf is large enough (80 bytes; snprintf truncates safely).
2. Result used before the next call (static buffer).

**Checked by.**  1. snprintf bound at :93,:95.
2. Single call site, yasc_errors.c:540, consumed immediately by tcc_error.

**Tried.**  e3.c (claude-opus-5-5) (`// diag`): `error Small s = error.C;` gets "error.C is not a member of error Small" as expected (9 of 12 lines).

**Open.**  nothing

## `type_is_errunion`

- hash: 81a88b8ce2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the type is a 64-bit integer whose ref is marked YASC_ERRUNION.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  e1-e3.c (claude-opus-5-5): same.

**Open.**  nothing

## `type_is_errset`

- hash: 1920555b46
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the type is an enum whose ref is marked YASC_ERRSET.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  e1-e3.c (claude-opus-5-5): same.

**Open.**  nothing

## `payload_is_void`

- hash: 55cff3820b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the error union's payload type is void.

**Needs.**  1. eu is an error union with a non-NULL ref.

**Checked by.**  1. Callers (:453, :521) take eu from a type already tested by type_is_errunion; the other caller at :459 checks eu->ref itself, so a missing ref after :453 is only possible if the first check passed - unverified.

**Tried.**  e1.c (claude-opus-5-5): `!void` function returning an error and plain `return;`: same.

**Open.**  A union type with NULL ref was not constructed; type_is_errunion requires ref, so unlikely.

## `anyerror`

- hash: 141c5f1fbf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the lazily created Sym standing for the set `error`.

**Needs.**  1. Created once per compilation, cleared by yasc_errors_reset (else dangling).

**Checked by.**  1. yasc_errors_reset :53.

**Tried.**  e1-e3.c (claude-opus-5-5): same.

**Open.**  nothing

## `anyerror_type`

- hash: c560f8e509
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets TYPE to the plain `error` enum type.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  e1-e3.c (claude-opus-5-5): same.

**Open.**  nothing

## `yasc_errset_name`

- hash: f010383524
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Names an error set type for messages: `error` or `error NAME`.

**Needs.**  1. type->ref is non-NULL (an errset type from sets built at :285 always has a ref; plain enum ref=NULL case excluded by type_is_errset at callers).
2. Anonymous sets are recognized by SYM_FIRST_ANOM.

**Checked by.**  1. Callers at :541 and :547 are under type_is_errset checks.
2. :135.

**Tried.**  e3.c (claude-opus-5-5): both diagnostics name the sets ("error Big does not convert to error Small"): as expected (5 of 6 lines).

**Open.**  A set whose name token was reused as another symbol was not tried.

## `set_has`

- hash: 45dfe4cfc1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  True when the value is a member of the set (anyerror contains all).

**Needs.**  1. set->next lists exactly the members of the set.
2. The value is compared at the member's width (int cast at call sites).

**Checked by.**  1. Set built at yasc_errors.c:285-340 chains members through ->next.
2. :539 and :158 cast to int; members are at most 0xffff by check_error_range.

**Tried.**  e2.c (claude-opus-5-5): constants assigned to `error Small` / `error Big`: same; e3.c: a non-member constant refused as expected.

**Open.**  A set declared in a saved/replayed body was not tried separately.

## `set_within`

- hash: 92600fcbef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  True when every member of A is a member of B (anyerror only fits anyerror).

**Needs.**  1. Pairs with set_has: B anyerror -> yes; A anyerror, B not -> no.
2. NULL ref sets (plain `error` from a type with ref NULL) are not passed in.

**Checked by.**  1. :153-156.
2. Caller :544 follows type_is_errset on both sides.

**Tried.**  e2.c (claude-opus-5-5): `error Small` value widened to `error Big`: same; e3.c: the narrowing refused as expected (6 of 9 lines).

**Open.**  nothing

## `looks_like_errno_name`

- hash: 71f7990ff3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  True for names of form E followed by one or more upper-case letters or digits.

**Needs.**  1. The name is a plain identifier string.

**Checked by.**  1. :168-173.

**Tried.**  e1.c (claude-opus-5-5): hashed name `error.Unlisted` (not errno-like): same (3 of 7 lines; the E-name path needs <errno.h>, which the judge does not allow).

**Open.**  Names like E1 or EX are treated as errno names and need <errno.h> (by design: error.EX without a macro is refused).

## `hashed_error`

- hash: 06f07c6ba3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Returns the value for an error name no macro defines: the value a set gave it, else 0x100 + FNV-1a hash mod 0xff00.

**Needs.**  1. Two different names must not get one value.
2. The value is within 1..65535.
3. An errno-like name without a macro is refused.

**Checked by.**  1. NOTHING in this function; the table check elsewhere in yasc_errors.c reports `have the same value`.
2. :192 gives 0x100..0xffff, and check_error_range.
3. :188.

**Tried.**  1. out/hashcoll.c: error.esc and error.fab (both hash to 42686) -> compile error `have the same value: give one of them an explicit value`; out/hashexp.c: set member A = 42686 against error.esc -> same diagnostic. Both safe, not a miscompile. e1.c (claude-opus-5-5): a hashed name compared and returned through `!int`: same (12 of 13 lines).

**Open.**  Collision inside a function body saved and replayed was not tried.

## `check_error_range`

- hash: 76d30d818a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Errors when an error value is outside 1..65535.

**Needs.**  1. v is the full 64-bit value (long long), not yet truncated to int.

**Checked by.**  1. Callers pass the long long (:222, :323) before the (int) cast at note_error_name, so 2^32+1 is refused.

**Tried.**  e1-e3.c (claude-opus-5-5): in-range values: same (3 of 4 lines).

**Open.**  Value 2^32+5 in a set was not run.

## `note_errno_macro`

- hash: 6571279f05
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Callback for pp_errno_macros: records an errno-like macro (token TOK, value VALUE) as an ERRNAME_ERRNO name record, unless that (value, name) pair is already recorded.

**Needs.**
1. A (value, name) pair is recorded at most once (no duplicate yasc_errname records).
2. The record keeps the flags of the first way the name was noted (ERRNAME_ERRNO for a macro), so the linker check sees the right kind.
3. The array grows by one entry without losing the old ones (realloc size and pointer).
4. TOK is an identifier token and VALUE fits the u16 record field (the callback is only called with 1..255).
5. It runs only when error_name() was used, and once, at the end of the file (yasc_errors_emit).

**Checked by.**
1. yasc_errors.c:63-65 (the loop over value and name).
2. NOTHING (the dedupe ignores flags: an explicit `error S { EA = 210 }` plus `#define EA 210` keeps the EXPLICIT flags; harmless for the printed name, not checked what tcc_yasc_check_error_names does with it).
3. yasc_errors.c:66 (tcc_realloc of nb+1 entries, the result assigned back).
4. tccpp.c: pp_errno_macros (name pattern E[A-Z0-9]+, `n >= 1 && n <= 255`).
5. yasc_errors.c:855-856.

**Tried.**
2. out/a1.c: judged, only one function reached it. error_name over macros EMYMAC 200, EMYTWO (201), Elower, EBIG 300, #undef'd EGONE: prints EMYMAC, EMYTWO, and unknown for the others. My expectation of (null) for the parenthesized macro was wrong (the macro-number reader accepts it), so no bug; the judge's o0 on a1.c is only these wrong stated lines (lib/yasc.c:39 prints "(unknown error)"; Elower fails the E[A-Z0-9]+ pattern, EBIG is > 255, EGONE is undefined). out/a1f.c (verifier: a1.c with the right expect lines) is "same", 3 of 3 lines ran. out/a2.c (explicit set value equal to a macro value) was not judged: <errno.h> is a forbidden header, and without it tcc refuses `error S { EA = 210, EB }` by design ("error.EB needs <errno.h>"), so the flags case stays unattempted.

**Open.**  Weak: the code hardly ran. Only one program reached it (4 lines, pure delegation to note_error_name). Condition 2 is untested. A macro and an explicit name with the same value both get records (different name); which name error_name prints for that value was not looked at.

## `yasc_error_type`

- hash: c7837ff5d0
- status: draft
- report: yasc-error-name-parenthesized-macro-rejected-in-saved-body.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Deciding: parses `error NAME { ... }`, named error set lookups, anonymous `error { ... }`, or bare `error` (`anyerror`), hashing or looking up member codes, checking range `1..65535`, and registering error names.

**Needs.**
1. Bare `error` followed by a declarator or `*` must restore the identifier (`unget_tok`) and return `anyerror_type` without consuming the declarator.
2. Re-defining a named error set in the same `local_scope` must be rejected; referencing a defined named set must return it.
3. Member values (from `pp_error_name`, `= expr_const64()`, or `hashed_error`) must lie in `1..65535`, unexpanded errno macros must be tagged `ERRNAME_ERRNO`, and every named member must be recorded via `note_error_name`.

**Checked by.**
1. Lines 264-283 (`unget_tok(v)` and `anyerror_type(type)`).
2. Lines 266-270, 276-277 (`s->sym_scope == local_scope`).
3. Lines 299-335 (`pp_error_name`, `looks_like_errno_name`, `hashed_error`, `check_error_range`, `note_error_name`). Note shared `pp_error_name` rejects parenthesized errno macros in saved bodies (`yasc-error-name-parenthesized-macro-rejected-in-saved-body.md`).

**Tried.**  `out/yasc_err1.c` and `out/yasc_err2.c` (`same`; 53 of 59 lines covered; uncovered lines 277, 305, 312-313 are empty-set `}` and syntax/redefinition error paths).

**Open.**  none

## `yasc_void_union_falls_off`

- hash: bf03bcc299
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial: emits an implicit success return (`0ULL`, `gen_return_emit(1, 0)`) and returns `1` when a `!void` function body reaches its closing `}` without diverging, or returns `0` otherwise.

**Needs.**  none beyond the types

**Checked by.**  Lines 770-775 check `type_is_errunion(&func_vt) && payload_is_void(&func_vt)` (caller `block.c:979` ensures `!nocode_wanted` and outermost function scope).

**Tried.**  All 7 lines covered across `out/yasc_err1.c` (`check_v(2)` falls off) and C tests (`same`).

**Open.**  none

## `yasc_unary`

- hash: a6151311ec
- status: draft
- report: yasc-error-name-parenthesized-macro-rejected-in-saved-body.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Deciding: dispatches yasc unary keywords (`try`, `error.NAME`, `error_from`, `unreachable`, `error_name`) when not shadowed by an in-scope symbol (`!sym_find`).

**Needs.**
1. `error`, `error_from`, `unreachable`, `error_name` must yield `0` when shadowed by a declared symbol so C identifiers keep working.
2. `try` must parse a full `unary()` operand before `yasc_try()`.
3. `unreachable` must emit `gen_unreachable(1)` (trapping and setting `CODE_OFF_BIT`) and push a `VT_VOID` expression.
4. `error_name` must require `'('`, construct `__yasc_error_name(int) -> const char *` once, and set `uses_error_name = 1`.

**Checked by.**
1. Lines 789, 795, 800, 811 (`!sym_find(...)`).
2. Lines 782-787.
3. Lines 800-809.
4. Lines 811-835. Note `error_value()` shares `pp_error_name` (`yasc-error-name-parenthesized-macro-rejected-in-saved-body.md`).

**Tried.**  `out/yasc_err1.c` (`same`; 38 of 39 lines covered, missing only line 818 `expect("'('")` error).

**Open.**  none

## `yasc_errors_emit`

- hash: f5e577d476
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial: at translation-unit end, collects all `errno` macros if `error_name` was used and emits 4-byte-aligned `{u16 value, u8 flags, u8 len, name, NUL}` records into the `yasc_errname` section.

**Needs.**  none beyond the types

**Checked by.**  Lines 855-881 (`pp_errno_macros(note_errno_macro)`, `len` clamped to `255`, `size = (4 + len + 1 + 3) & ~3`, zero-padded `section_ptr_add`).

**Tried.**  `out/yasc_err1.c`, `out/yasc_lt_ret.c`, `out/yasc_err2.c` (`same`; 21 of 23 lines covered, missing only `name == 0` and `len > 255` clamp).

**Open.**  none
