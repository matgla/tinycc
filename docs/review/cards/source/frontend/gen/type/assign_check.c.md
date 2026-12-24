# source/frontend/gen/type/assign_check.c

## `verify_assign_cast`

- hash: 0e562dacfa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.** Diagnoses storing vtop into type `dt` (assignment, initializer, argument, return): errors and warnings; the only rewrites are the yasc slice/error-union conversions and clearing `packed_addr` and the compound flag.

**Needs.**
1. Every conversion C forbids (C 6.5.16.1) is diagnosed, whatever the destination type.
2. No valid C conversion is rejected.
3. A qualifier lost or invented at any pointer level is diagnosed.
4. `fe_compound_pending` is consumed by the store of that `op=`, not by a store the compiler makes while evaluating it.
5. `fe_compound_rhs` is the `y` of that `op=`.
6. The checks do not change vtop or the generated code in C.
7. A const `dt` here means a user write to a read-only object (callers strip const where the store is not one).
8. Struct and vector sources reach gen_cast/vstore only when layouts match.

**Checked by.**
1. NOTHING for float, double and `_Bool` destinations: the switch at 1124 has no case for them. Pointer, integer, struct and void destinations: 1126-1255.
2. 1158-1204, 1244-1250 (tried only for the forms below).
3. NOTHING below the first level: 1177 collects `type2 & ~type1` only, and 1185 compares only the innermost types.
4. NOTHING: line 1083 takes the first call, and does not look at `fe_conv_quiet`.
5. infix.c: expr_eq (copy taken right after `expr_eq`, flag cleared after the store).
6. 1105 and 1088-1100 only report; 1132 clears a warning-only field. Observed in judged runs, not proven.
7. indir.c: gfunc_param_typed and decl.c strip it; initializer.c uses `dtype`; return type `const int` was accepted under `#pragma yasc`. The atomic.c and block.c callers: NOTHING.
8. 1248 (same total size), 1250.

**Tried.**
- 1: `-ccompat -Wall`: `float x = s` (struct), `x = p` (pointer into float), `double f(int*p){return p;}`, `_Bool x = s`. gcc rejects each; tcc compiled all four with no diagnostic (out/p_flt_struct.c, p_flt_ptr.c, p_dbl_ptr.c, p_bool_struct.c). Invalid programs, so no judge verdict and no report.
- 3: `const char **p; p = q;` (`char **q`) and `volatile int **p = q` compiled silently (out/p_deepconst.c, p_vol_ll.c); gcc diagnoses this as an incompatible pointer type. Warning only.
- 4: nothing aimed at it. The effect would be a wrong or missing -Wconversion warning, which the judge cannot see.
- 6, 8: compound ops on narrow locals, bit-fields, `_Bool`, float, complex; transparent union; vector sign reinterpret; struct copy (out/g.c, h.c: same).
- 2: pointer to/from void*, signedness and enum targets, null forms, packed member address (out/i.c: same); yasc view argument and const return (out/j.c: same).
- 7: `const int` and `const volatile int` returns, C and yasc: accepted.
- out/a.c-d.c, f.c: `o0`, the known narrow-param-assign-not-truncated.md (the fault is not in this function).

**Open.** Weak for yasc: lines 1109-1111 ran only partly, and 1121, 1155-1170, 1174 and 1208-1212 never ran in a judged program. The error paths (1128, 1152, 1253) and warning paths (1201, 1218-1234) cannot be judged by output. The yasc callees (yasc_verify_assign, yasc_inner_maybe_check, slices, error unions) were not attacked. Condition 7 for atomic builtins was not tried.

## `yasc_file_now`

- hash: 286f33b5f1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the interned file name a diagnostic at the parse position names (NULL outside a parse).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types.

**Tried.**  (verifier, claude-opus-5-5) out/y_run.c ran it (unsafe block and unsafe(expr)): same.

**Open.**  nothing.

## `yasc_unsafe_block`

- hash: a7a3b1a966
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Opens an unsafe region at the `{` (line = file->line_num), parses the block, closes the region after the `}` line, and errors when it does not own its lines.

**Needs.**  1. file/yasc_stmt_bol describe the `{` token's line, not a later one (lookahead past the line).
2. tcc_unsafe_begin/end stay paired even when block() errors (noabort).
3. rb = line of the closing `}`; a token after it on that line is detected.

**Checked by.**  1. block.c: block (caller tests tok == '{'); no lookahead logic here.
2. NOTHING (tcc_error_noabort in block leaves the depth balanced only if block returns normally; not probed).
3. line 312-315 (yasc_rbrace_line >= begin, file->line_num == rb).

**Tried.**  (verifier, claude-opus-5-5) out/y_run.c: an `unsafe { }` block around a deref of a regular-C result, stated output, every level: same (11 of 13 lines; the two error lines 308/315 not reached).

**Open.**  Whether the region end is right when `}` is followed by a macro-expanded token or when block() is replayed from an inline body (diag_replay_file vs file->line_num).

## `yasc_unsafe_expr`

- hash: f7532f3cc9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Parses `unsafe(expr)` as a region over the expression's lines, saves the value for block.c, returns 1; returns 0 and restores the token when `unsafe` is a variable or lacks `(`.

**Needs.**  1. After a failed `(` test the token stream is restored exactly (unget_tok(TOK_unsafe)).
2. `last` is the line of the `)` before skip() reads past it.
3. yasc_unsafe_value_at = vtop stays the same entry until block.c uses it.

**Checked by.**  1. line 330 (unget_tok restores tok; the extra token pushed back is the one after `unsafe`).
2. line 341.
3. NOTHING here: vtop may be changed by postfix (unary.c `goto postfix`) before the consumer; consumer not read.

**Tried.**  (verifier, claude-opus-5-5) out/y_run.c: `char *a = unsafe(c_id(buf));`, every level: same (18 of 22 lines; not the `unsafe`-as-name paths 326/330-331, nor 337).

**Open.**  Item 3; the interaction with unget_tok when `unsafe` is followed by a macro-expanded `(`.

## `yasc_move_borrow`

- hash: d3d7cd5cf9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Parses move(p)/borrow(p): errors unless p is owned, loads an lvalue to a register, and retypes vtop as an owned-fresh (move) or view (borrow) pointer/handle.

**Needs.**  1. kw is not a user symbol (sym_find).
2. vtop->type is a pointer or handle whose node has YASC_OWNED.
3. tcc_error aborts, so the retyping runs only for owned values.
4. A VT_LVAL value is turned into a value before retyping, so the lvalue flag does not stay on the new type.

**Checked by.**  1. line 360.
2. line 371-373.
3. tcc_error is a longjmp (no tcc_error_noabort here).
4. line 374-375.

**Tried.**  (verifier, claude-opus-5-5) out/y_run.c: `auto v = borrow(p)`, `keep(move(p))` of an owned malloc result, every level: same (19 of 24 lines; the not-owned error 373 and the handle branch 382 not reached).

**Open.**  Whether move() of an already moved/taken owner is reported elsewhere; the retyping of a handle with vreg dealloc (yasc_requalify) was read only.

## `yasc_verify_restrict`

- hash: d652d568fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns (-Wlifetime) when a restrict destination is fed something other than null, an owned or restrict pointer, or a local's address: a global's address or a view.

**Needs.**  1. Null in any spelling is accepted.
2. A VT_SYM constant address without VT_LVAL is a global/static address.
3. A local array / local address is not flagged.

**Checked by.**  1. line 396 (is_null_pointer, const 0).
2. line 399.
3. NOTHING: a local gives r == VT_LOCAL, no sym; a pointer parameter (plain, not view) passes silently by design.

**Tried.**  (verifier, claude-opus-5-5) out/y_run.c: `int *restrict r = &loc` (silent, right); out/y_diag.c: `int *restrict r = &g` reports the global-address diagnostic (an error under yasc's defaults): same. The view branch 402-403 not reached.

**Open.**  A restrict pointer made from a plain regular-C or unknown pointer variable (not VIEW) is silently accepted; may be intended (YASC_UNCHECKED returns earlier in the caller).

## `yasc_keyword_as_name`

- hash: 64fa2222aa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Errors that a yasc keyword was used as a name.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types.

**Tried.**  (verifier, claude-opus-5-5) out/y_diag.c: `char owned = 1;` gives the keyword error: same.

**Open.**  nothing.

## `yasc_verify_discard_owned`

- hash: 3b86f344fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reports under the yasc rule a (void) cast of a fresh owned rvalue (a leak).

**Needs.**  1. vtop is the value being cast, not yet converted.
2. FRESH is set exactly for owned results of calls/move.

**Checked by.**  1. unary.c: cast branch calls it before gen_cast (line 358).
2. type_yasc/yasc_requalify producers; not audited.

**Tried.**  (verifier, claude-opus-5-5) out/y_diag.c: `(void)malloc(4)` reports the leak; out/y_run.c `(void)loc` is silent: same.

**Open.**  A fresh value stored in a struct member or reached through a comma/conditional operator.

## `yasc_fnptr_sel_check`

- hash: 6c4b34c93f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reports a function-to-function-pointer conversion whose parameters differ in YASC_PARAM_SEL.

**Needs.**  1. Both lists are walked from sym_first (spilled lists).
2. Both types are function types.
3. Parameter lists of different length: only the common prefix is compared.

**Checked by.**  1. line 511.
2. assign_check.c: caller at 1155 tests VT_FUNC on both.
3. NOTHING: the loop stops at the shorter list.

**Tried.**  (verifier, claude-opus-5-5) out/y_run.c: `int (*fp)(int) = twice;` (no PARAM_SEL on either side) walks the lists silently, every level: same (4 of 6 lines; the diagnostic 515-518 not reached).

**Open.**  Whether a K&R/unprototyped dst (ref->next NULL) legitimately skips the check.

## `yasc_verify_discard`

- hash: b58020d11a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reports an expression statement that discards an error union, or a fresh owned result.

**Needs.**  1. vtop is the statement's value before vpop.
2. An error-union result is always an error, even in `(void)`.

**Checked by.**  1. block.c line 1607 calls it before vpop.
2. yasc_errunion_discarded line 526.

**Tried.**  (verifier, claude-opus-5-5) out/y_diag.c: `@discard(malloc(4));` reports the leak; out/y_run.c's statements pass silently: same (the error-union line 526 not reached).

**Open.**  Agreement with yasc_verify_discard_owned: same FRESH test duplicated; the (void) path skips the errunion check (line 357-358 of unary.c) — may be intended, not probed.

## `packed_conversion_check`

- hash: f6002cbbcf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns when vtop, a pointer to a packed member, is converted to a pointer needing more alignment than the member's place gives, then clears vtop->packed_addr.

**Needs.**  1. packed_addr/packed_member_last still describe vtop (no value in between).
2. a1 is the target alignment, pm->align the place's.
3. packed_addr is cleared on every path.

**Checked by.**  1. packed_member_is_vtop (line 552) for arrays; packed_addr is a vtop flag.
2. line 550-555.
3. line 563 (done:).

**Tried.**  (verifier, claude-opus-5-5) out/packed.c (`// diag: -Waddress-of-packed-member`): `int *a = &p->x`, `short *c = p->s` warn, `(char *)&p->x` and `void *d = &p->x` do not, as gcc: same (14 of 15 lines).

**Open.**  Array members of nested packed structs: pm->align taken from packed_member_last only.

## `qualifier_names`

- hash: d44ebf7386
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Names the qualifier set q: const volatile, const, else volatile.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types.

**Tried.**  out/a1.c (o0 only for the line-13 array cast of cast_qual_check) printed 'const' through it.

**Open.**  nothing.

## `cast_qual_check`

- hash: ca88de2ac5
- status: draft
- report: cast-qual-array-level-false-warning.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns (-Wcast-qual) when a pointer cast drops const/volatile at any level or adds one below a non-const level.

**Needs.**  1. A pointer level is a pointer type that is not an array.
2. drop is reported at every level, add only for lvl>0 with all_const clear.
3. The loop ends when either side stops being a pointer.

**Checked by.**  1. NOTHING: the test is `(t->t & VT_BTYPE) == VT_PTR`, which is also true of VT_ARRAY.
2. lines 582-588.
3. line 599.

**Tried.**  out/ca_place.c, out/a1.c: levels 0..2 with char**, char*const*, arrays of const; `(const char (*)[4])` from `char (*)[4]` warns falsely (new bug).

**Open.**  Volatile-only differences at level 1 (all_const tracks const only, so `char *volatile *` is treated as non-const intermediate: matches gcc, not probed).

## `cast_source_place_align`

- hash: 0ca413a2a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the alignment a source array's place guarantees past its element type (_Alignas, member offset, packed), or 0 when unknown.

**Needs.**  1. vtop is the array value the check is about, unmodified (no `+ n`).
2. The sym is the same array declaration the type came from, with c matching the stack slot or offset 0.
3. packed without aligned gives 1; an aligned attribute raises alignment past the type's.

**Checked by.**  1. lines 615, 617-619 (array_member_last compare), 621-625.
2. lines 621-625.
3. lines 626-629.

**Tried.**  out/ca_place.c: globals with _Alignas, an extern redeclaration, packed+aligned(4), packed, struct aligned member, nested member, local _Alignas: all agree with gcc (no false negatives).

**Open.**  VLA-in-struct, array typedef with alignment, TLS arrays.

## `cast_align_check`

- hash: 5b3c7b09fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns (-Wcast-align) when a pointer cast raises the required alignment and the source place does not already guarantee it.

**Needs.**  1. Void/function/incomplete targets are skipped.
2. a1 > a2 and the place alignment pa < a1.
3. The printed 'from' alignment is max(pa, a2).

**Checked by.**  1. lines 644-647.
2. line 648.
3. line 657.

**Tried.**  out/a1.c, out/ca_place.c: char buf, struct member, array of arrays, packed member, _Alignas array.

**Open.**  Casts of a pointer produced by `buf + n` (place align 0 by design).

## `yasc_unchecked_deref`

- hash: 8acd06a8b4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns (-Wunchecked) that a regular-C pointer is dereferenced outside unsafe, except function pointers.

**Needs.**  1. Callers have tested YASC_UNCHECKED and warn_wanted.
2. vtop->type is a pointer (pointed_type valid).

**Checked by.**  1. indir.c line 46-47, unary.c line 1241-1243.
2. indir.c: vtop is a pointer there; unary.c: BTYPE == VT_PTR tested.

**Tried.**  (verifier, claude-opus-5-5) out/y_diag.c: `*c_id(s)` (a regular-C result) in yasc under -Wunchecked reports the deref: same.

**Open.**  unsafe region suppression happens in tcc_warning_once via unsafe_depth, not here.

## `yasc_type_holds_annotated`

- hash: 922803100c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when T, or a member or element of it (not behind a pointer), is an owned (or, unless OWNED_ONLY, view) pointer or handle that is not unchecked.

**Needs.**
1. Arrays are looked through to the element, structs through every member, to a depth of 64.
2. An unchecked (regular C) level does not count.

**Checked by.**
1. Line 679-680 (array), 684-687 (struct members, recursion). A union is a struct here, so its members are visited.
2. Line 682 `!(q & YASC_UNCHECKED)`.

**Tried.**  Nothing is NOTHING. e1.c: unions holding owned pointers through nested struct, array of struct, 2-D array, union in struct in union: all refused (struct.c:1043). a2.c: members through arrays of structs in unions reported "used whole". e1.c is judged o0 only because line 9 also gets a second, correct error for the inner union `in` (two diagnostics on one line, one expect comment); not a bug.

**Open.**  Depth 64 returns 0 (unannotated) for a deeper type; not tried.

## `yasc_union_member_end`

- hash: 94be8d72d4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  For a member reached through a union: makes an annotated pointer or handle read as unchecked regular C, or warns under -Wunchecked when its address, or an aggregate holding such pointers, is taken or used whole.

**Needs.**
1. A pointer member's address is warned unless the next token is `[` or `->`.
2. A store (`=`) is left alone and checked as its type says.
3. An aggregate is warned only when used whole (not before `.` or `[`, not as a store target, not in nocode).
4. A handle (int) loses its qualifiers, a pointer gets the unchecked node.

**Checked by.**
1. Line 707.
2. Lines 714, 722.
3. Lines 722-723.
4. Lines 716-719.

**Tried.**  a1.c, a2.c: `u->p` read, `v->s` copied, assigned, addressed; `v->w.a[i]` passed, `&v->w.a[i]`, `&v->w.a[i].p`, `h->u.s` in a nested anonymous-less union, returned: each got the expected -Wunchecked error. Nothing missed. a1/a2 are judged o0 because they carry no `// expect-error:` comments (and a1 line 9 writes through a view parameter that is not inout, a2 adds correct 'drop inout' warnings): program format, not a bug. out/v_un.c (verifier, the same diagnostics with expect comments): same, 12 of 18 lines ran.

**Open.**  Anonymous union members (known open report anon-union-member-not-marked-union concerns union_member in the IR, not this function). Unions reached through a typedef'd pointer not tried.

## `yasc_init_null`

- hash: 9b8999d33d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns under -Wlifetime when a null initializer goes into a member, element or static pointer that is not '?'.

**Needs.**
1. The null is recognised in its spellings (nullptr, 0).
2. The warning is not duplicated for arrays of plain pointers.
3. The target is an owned/view pointer, not '?', not unchecked, not a handle.

**Checked by.**
1. Lines 742-744.
2. Line 746.
3. Lines 739-741.

**Tried.**  b1.c / b2.c: static scalar, struct, array of struct, nested struct, union, 2-D array, designated index, compound literal, automatic struct/array/union: every one warned with the right wording. b1 is judged o0: lines 17-21 get no error because the compile stops at the default -fmax-errors=8 (libtcc.c:2667) after lines 7-14; b2 (the same locals alone) is same. Members omitted from braces are not said by design (comment).

**Open.**  Inlined body and plain-local array paths were seen only through the judge's line counts.

## `yasc_init_flow_tok`

- hash: 14d063ff77
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the member name token (0 for an element, -1 for nothing to check) so the lifetime check can follow a non-null initializer into a non-'?' pointer.

**Needs.**
1. Returns -1 when lifetime tracking is off, in nocode, or the target is '?', unchecked, a handle or not annotated.
2. Returns -1 for null (yasc_init_null's job).
3. A member returns its name, an element 0.

**Checked by.**
1. Lines 771-772.
2. Line 773.
3. Lines 775-777.

**Tried.**  c1.c f1-f8: maybe-null parameter into a member, array element, nested member, union member, array of structs, compound literal: all errors "a pointer that may be null initializes ...". c1 is judged o0 because the default -fmax-errors=8 stops the compile after line 13, so the g1-g9 lines get nothing; not a bug.

**Open.**  Nothing known.

## `yasc_store_flow_wanted`

- hash: 60182fdaad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns whether an assignment `a[i] = v` or `*p = v` stores into a non-'?' owned/view pointer, so the lifetime check should follow v.

**Needs.**
1. Lifetime check on, yasc, not in nocode or inlined body.
2. The target type is a pointer, not a handle, not '?', not unchecked.

**Checked by.**
1. Lines 787-788.
2. Lines 788, 790-791.

**Tried.**  c1.c g1-g9: `*pp`, `r->q[i]`, `r->a[i].p`, chained `a[0] = a[1] = m`, `*(c ? pp : qq)`, `(*pp)`, assignment used as value, `m ? m : m`, comma: all warned. (Under the judge c1 stops at -fmax-errors=8 before these lines; the verifier's out/v_c2.c, g1-g9 alone, shows the store-flow errors at lines 6-9 before the limit again, together with correct view-escape errors and inout warnings that the expect comments lack: o0 by program format, not a bug.) Cosmetic only: g5 names 'qq' for the ternary target, though either may be written.

**Open.**  The ternary lvalue message is not a missing condition of this function.

## `yasc_cast_check`

- hash: 4fa008c50e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  For an explicit cast to an owned/view pointer, warns under -Wunchecked about an unchecked source, an integer, dropped '?', borrowed to owned, owned to view, or dropped const.

**Needs.**
1. Null casts and handle or unchecked targets are skipped.
2. An integer source is warned, other non-pointer sources are not.
3. The first applicable reason is the one given.

**Checked by.**
1. Line 804.
2. Lines 806-811.
3. The if/else chain, lines 814-823.

**Tried.**  a4.c (with -Wno-old-style-cast, as the C cast is otherwise a different error): maybe pointer, const drop, integer, owned to view, view to owned: each warned (the maybe-pointer cast in a4 line 3 gets "borrows(...) for a pointer that is not null expected"). a3/a4 are judged o0 because they carry no expect comments and draw extra correct diagnostics (C cast, plain pointer, leaks): program format, not a bug. out/v_un.c (verifier, integer cast with expect comment): same, 9 of 22 lines ran. A function designator cast to a pointer is not warned (judged harmless).

**Open.**  View to borrow cast not examined for what the rule intends.

## `explicit_cast_checks`

- hash: c9381aeb5a
- status: draft
- report: cast-qual-array-level-false-warning.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the explicit-cast diagnostics for a pointer destination: yasc cast check, -Wcast-qual, -Wcast-align, packed member.

**Needs.**
1. Each check is called with the right types and options.
2. packed_addr is cleared when not checked.

**Checked by.**
1. Lines 831-844.
2. Lines 846, plus packed_conversion_check's `done`.

**Tried.**  a3.c / a4.c reached the yasc path (o0 by missing expect comments, see yasc_cast_check); out/v_un.c (verifier): same, 9 of 15 lines ran. The cast-qual array false warning is the known report.

**Open.**  Nothing new.

## `fe_conv_type_str`

- hash: 54300af259
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes a type name for a -Wconversion message.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  trivial.

**Open.**  nothing

## `fe_float_const`

- hash: c5e33c293b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether sv is a float or double constant.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  trivial; out/v_conv.c (verifier, -Wconversion float/int constants and variables): same, every line ran.

**Open.**  nothing

## `fe_float_value`

- hash: 4bcec0d3c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The constant's value as a double.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  trivial; out/v_conv.c (verifier, -Wconversion float/int constants and variables): same, every line ran.

**Open.**  nothing

## `fe_value_bits`

- hash: e87d52e36f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The value bits of an integer type.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  trivial; out/v_conv.c (verifier, -Wconversion float/int constants and variables): same, every line ran.

**Open.**  nothing

## `fe_mantissa_bits`

- hash: d2169d96f3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  24 for float, else 53 (double; long double is 8 bytes here).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  trivial; out/v_conv.c (verifier, -Wconversion float/int constants and variables): same, every line ran.

**Open.**  nothing

## `fe_arg_where`

- hash: 1955e94427
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes " (argument N of 'f')" for a diagnostic, or nothing.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  trivial; the message appeared right in d1.c.

**Open.**  nothing

## `yasc_inner_maybe_check`

- hash: 4ea9172e57
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Walks the pointer levels of source and destination and errors at the first inner level where maybe-null goes to never-null, or never-null goes to a writable maybe-null level.

**Needs.**
1. Only yasc-annotated levels are compared; unchecked levels end the walk.
2. An `out` level is exempt for the maybe→never direction.
3. A const destination level is exempt for the never→maybe direction.
4. Argument, assignment, initializer and return all pass through it.

**Checked by.**
1. Line 1045.
2. Line 1049.
3. Line 1050.
4. verify_assign_cast line 1156-1157 (callers, d1.c).

**Tried.**  d1.c: arguments with 1-3 levels, both directions, local initializer, assignment, return, array-of-pointer initializer, `&rr[0]`: every expected diagnostic appeared and none false. d1 is judged o0: -fmax-errors=8 stops the compile after line 24 (u2-u7 never checked), line 17 `t6(qq)` is an outer-level null-flow error that comes later, and line 20 `t6(pp)` (`char **?` to `char *?*`) gets a correct error the program does not expect. Verifier's v_d2.c (u2-u7 alone) and v_d3.c (line 17 alone) show every expected error, o0 only by extra correct warnings (unused/set-but-unused, 'drop inout', plain pointer result).

**Open.**  Levels written in regular C and `out` interplay not tried.

## `gen_assign_cast`

- hash: 6e77939a04
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Checks the assignment conversion, then casts vtop to dt.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  trivial.

**Open.**  nothing

## `mk_pointer`

- hash: 010f6241dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Turns TYPE into a pointer to it, sharing the interned Sym of sym_pointer_node (storage bits kept).

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `mk_pointer_yasc`

- hash: 5b3d438aae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Same as mk_pointer but with the interned node for yasc qualifiers YASC.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `type_yasc_strip`

- hash: b8ef8969bf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Drops all yasc qualifiers from a pointer type (an int handle becomes plain int).

**Needs.**
1. TYPE is a pointer or handle when type_yasc is nonzero (so type->ref is a pointer node whose ->type is the target).
2. Nothing that the dropped node carried (borrows, deallocator vreg) is needed afterwards.

**Checked by.**
1. type_yasc(type) is nonzero only for pointer/handle types (type_yasc contract; not re-read). The one caller, call.c: sizeof-array-argument warning, only prints the type.
2. Callers' business; the only caller is a diagnostic.

**Tried.**  Judge p1/p2 never reached it (it is not on the plain C path; one diagnostic caller). Verifier: out/d1.c (`sizeof(a)` on a yasc `char a[8]` parameter, -Wsizeof-array-argument) ran lines 124-129 (not 127, the handle branch): `same`, the warning names 'const char *' at -O0 and every level.

**Open.**  Nothing beyond the sizeof-array warning path.

## `type_yasc_derive`

- hash: 862df0b927
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  For `p + n`: gives the pointer type only the VIEW, RESTRICT and UNCHECKED qualifiers of p, dropping ownership, MAYBE and the node's borrows/deallocator; a handle becomes int.

**Needs.**
1. A type with qualifiers has ref pointing to a pointer node (ref->type is the target).
2. Ownership, MAYBE (nullable) and FRESH must not survive in the sum.
3. VIEW/RESTRICT/UNCHECKED must survive.

**Checked by.**
1. type_yasc/type_is_handle select the branch (line 138-141).
2. Line 142 masks q with the three kept bits.
3. Line 142 mask.

**Tried.**  p2.c: `p + n` on an owned parameter and `v + 1` on a view: output matches the stated 6 at -O0..-O3 (lines 138,139,141,142 ran; 140 handle branch not). p1.c: plain pointers.

**Open.**  Handle branch (line 140) never run; whether dropping MAYBE on a pointer `?view` sum makes later null checks stricter was not examined.

## `yasc_requalify`

- hash: 33da1f0850
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Gives a pointer or int handle new yasc qualifiers while keeping the node's borrows/deallocator (vreg).

**Needs.**
1. type->ref is a pointer node for pointers and a handle node for handles.
2. The node's vreg (borrows/dealloc) is carried over; for a handle a non-positive vreg means none.
3. The pointer branch keeps vreg unchanged, including -1.

**Checked by.**
1. type_is_handle selects the branch (149); callers only pass owned types (call.c 3556 checks YASC_OWNED; declarator.c 1328 same).
2. Lines 150, 152.
3. NOTHING beyond sym_pointer_node_b taking the raw vreg (sym_pointer_node_q passes -1 the same way).

**Tried.**  p2.c ran the pointer branch at call.c:3557 (call result FRESH) at all levels: same output. Handle branch (150) not run.

**Open.**  Handle branch and the takes(...) caller untested; a pointer node whose vreg is 0 vs -1 was not compared.

## `mk_private_pointer`

- hash: ae13ed5591
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Turns TYPE into a pointer with its own fresh Sym so the target can be rewritten in place.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  Verifier: p1.c ran all 5 lines, `same`.

**Open.**  nothing

## `is_compatible_types`

- hash: ac55c9588c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to compare_types with qualifiers significant.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `is_compatible_unqualified_types`

- hash: 2c8da9ad02
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to compare_types ignoring qualifiers.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `cast_error`

- hash: d86eb56858
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reports a 'cannot convert' error for the two types.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  Verifier: out/d3.c (`!int k(void) { return p(); }` with p a `!char *borrows(static)`, yasc_errors.c:738) ran it: the error "cannot convert '!char *view' to '!int'" on its line at -O0 and every level, `same`.

**Open.**  nothing

## `yasc_cond_borrowed`

- hash: 08a596c293
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when SV is a non-lvalue temp whose vreg equals that of the last recorded conditional that borrowed (not owned) its result.

**Needs.**
1. yasc_cond_borrow_at and its recorded value are reset when the statement ends.
2. A moved or cast copy keeps the same vr.
3. vr -1 (no vreg) never matches.

**Checked by.**
1. yasc_unsafe_line_check (209-216) clears yasc_cond_borrow_at at each statement start.
2. Line 206 compares vr only.
3. `sv->vr != -1` on line 206.

**Tried.**  Verifier: out/d1.c f4 (`char *v = c ? a : b;` with a, b owned) ran both lines, `same` (no false warning).

**Open.**  Whether a recycled temp vreg inside one statement can equal the recorded one was not examined.

## `yasc_unsafe_line_check`

- hash: e98709ae0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  At a statement start, errors if it is on the line of the last unsafe(expr) of the same file, then clears the unsafe-line, value and cond-borrow records.

**Needs.**
1. LINE and file identify the same line only in the same file.
2. The cleared records are not needed after this statement.

**Checked by.**
1. Line 213 compares file and line.
2. Callers block.c 777 and 942 call it only when yasc_unsafe_expr_line is set, so the clearing of yasc_cond_borrow_at at 216 happens only after an unsafe(expr) (otherwise the cond-borrow record is cleared elsewhere).

**Tried.**  Verifier: out/d2.c (`free(unsafe(p)); use("z");` on one line) ran all 8 lines: the error on that line at -O0 and every level, `same`.

**Open.**  Where yasc_cond_borrow_at is cleared when no unsafe(expr) was seen: not located, a stale record could match a later temp vreg.

## `yasc_vtop_var`

- hash: 3aed47ef1d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the variable Sym that vtop is as a whole (not a member or a deref), else NULL.

**Needs.**
1. vtop is an lvalue with a named non-anonymous Sym.
2. Sym and vtop are both pointers (or both handles).
3. Same ref, so member access or dereference of a same-typed field is not mistaken.

**Checked by.**
1. Line 227 (VT_LVAL, s, SYM_FIRST_ANOM).
2. Lines 228-229.
3. Line 230.

**Tried.**  Verifier: out/d1.c (take(p), take(b->buf), c_use(p)) ran 7 of 8 lines (not 229, the handle test), `same`: the variable and the member messages each on their line.

**Open.**  A struct member of the same pointer type with the same ref as a variable: vtop->sym could stay the variable's Sym after `.m`; line 230 compares only ref, so `s.p` where s is a pointer variable is excluded by 228 (s is a struct) but a pointer-to-pointer deref `*pp` where target type equals pp's own type was not tried.

## `yasc_verify_move`

- hash: ac0caafa2f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Warns -Wimplicit-move when ownership leaves an owned lvalue without move(...), except drop arguments and a returned whole local.

**Needs.**
1. Only owned-to-owned, non-fresh lvalue sources are flagged.
2. A drop parameter argument is exempt.
3. A returned local/parameter (not a global) is exempt.
4. Variable vs member message follows yasc_vtop_var.

**Checked by.**
1. Line 244.
2. Line 244 (dq DROP and yasc_argument).
3. Line 248.
4. Line 247/250.

**Tried.**  p2.c ran the early-return line only (move(p) is not an lvalue). Verifier: out/d1.c ran 12 of 13 lines (not 249, the returned-local exemption): `take(p)` gives "ownership of 'p' moves here: write move(p)" and `take(b->buf)` the member message, at -O0 and every level (the judge's diag mode reports -Wimplicit-move as an error), `same`.

**Open.**  The warning paths (245-258) were not run; a warning-only function, its wrongness is a missing or false warning.

## `yasc_owned_to_unchecked`

- hash: 3e6f3c71df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  For an owned value passed to a regular-C parameter: notes a fresh temp as moved, or warns that a plain owned variable needs borrow(...) or move(...).

**Needs.**
1. A fresh rvalue is recorded as a moved temp only if it has a temp vreg.
2. A non-fresh owned variable is warned; a member gets no warning.

**Checked by.**
1. Lines 270, tcc_ir_lt_note_moved_temp (checks lt_on, vreg type).
2. Line 274 only warns for a whole variable (members/derefs return NULL): NOTHING warns for `s.buf` passed to a regular-C parameter.

**Tried.**  Verifier: out/d1.c f3 (`c_use(p)`, p owned, c_use a regular-C parameter) ran 7 of 10 lines (not 270-272, the fresh-temp branch): "'p' is owned and goes to a regular-C parameter" on its line at every level, `same`. The member case (`c_use(b->buf)`) was not tried.

**Open.**  Whether a member `b.buf` passed to a regular-C function is meant to be silent (yasc_verify_move does warn for members) was not tested; no program judged.

## `yasc_unsafe_end_line`

- hash: 4bd0c143e8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the first line after an unsafe(...) region: the current line if past LAST, else LAST+1.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  Verifier: out/d2.c ran all 3 lines (unsafe(p) on one line), `same`.

**Open.**  nothing

## `fe_check_conversion`

- hash: 02eebba250
- status: draft
- report: wconversion-nested-narrow-sum-keeps-operand-width.md, yasc-errunion-store-int-warns-sign-conversion-to-u64.md, wconversion-float-const-to-unsigned-half-range.md, wconversion-int64-const-to-float-unchecked.md, wconversion-float16-conversions-unchecked.md, wconversion-local-init-loses-narrow-and-cmp.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Checks an implicit conversion from `sv` to scalar arithmetic type `dt` and emits `-Woverflow`, `-Wconversion`, or `-Wsign-conversion` when the value or sign may change.

**Needs.**
1. Skips vector/complex types, non-arithmetic types, `_Bool` destinations, and (yasc) error-union destinations.
2. For integer constant -> integer: emits `-Woverflow` when out of `[ -2^(n-1), 2^n - 1 ]` (for `n < 64`), `-Wsign-conversion` when negative into unsigned or when an unsigned value >= `2^(n-1)` converts to signed (same width or narrower), and `-Wconversion` when a non-negative value >= `2^(n-1)` narrows into signed.
3. For float constant -> integer: warns `-Wconversion` iff `v` is non-integral, NaN/Inf, `< lo`, or `>= hi` where `lo = du ? 0 : -2^(n-1)` and `hi = du ? 2^n : 2^(n-1)`.
4. For integer/float constant -> float (`float`, `double`, `long double`, `_Float16`, `__bf16`): warns `-Wconversion` iff the exact constant value changes upon rounding to the destination float type (NaN stays NaN).
5. For non-constant integer -> integer: stays silent for `VT_CMP`/`VT_JMP`/`VT_JMPI` (`0`/`1`) and when `fe_narrow_fits` proves the range fits (for assignments, arguments, returns, and local initializations alike); otherwise emits `-Wconversion` when narrowing or `-Wsign-conversion` when signedness changes without narrowing.
6. For non-constant float/int -> int/float (`_Float16`/`__bf16` included): emits `-Wconversion` when converting float -> int, integer with `fe_value_bits > fe_mantissa_bits` -> float, or wider float -> narrower float.

**Checked by.**
1. `assign_check.c:916-919`; NOTHING for `_Float16`/`__bf16` (`is_float` excludes `VT_HALF`/`VT_BF16`; `wconversion-float16-conversions-unchecked.md`); NOTHING for yasc error unions (`verify_assign_cast:1105`; `yasc-errunion-store-int-warns-sign-conversion-to-u64.md`).
2. `assign_check.c:923-958` (line 947 classifies `signed char sc = 200U;` under `-Wconversion` like Clang rather than `-Wsign-conversion` like GCC).
3. `assign_check.c:968-975`; NOTHING for correct `hi` on unsigned/signed (`971` writes `ldexp(1.0, n - du)` instead of `n - !du`, halving unsigned range and causing false warnings on `200.0` -> `unsigned char` etc.; `wconversion-float-const-to-unsigned-half-range.md`).
4. `assign_check.c:976-979`; NOTHING for `dbt == VT_DOUBLE` or direct integer-to-float round-trip check (`965-979` converts `int64`/`uint64` through `double v` and only checks `dbt == VT_FLOAT`, missing `9007199254740993LL -> double` and `0xffffffffffffffffULL -> float`; `wconversion-int64-const-to-float-unchecked.md`).
5. `assign_check.c:983-1007`; NOTHING for `fe_narrow` survival across `vswap()` in `init_putv` (`initializer.c:1437`; `wconversion-local-init-loses-narrow-and-cmp.md`); NOTHING for nested `+ - *` narrow arithmetic (`op.c:609`; `wconversion-nested-narrow-sum-keeps-operand-width.md`).
6. `assign_check.c:1008-1015`; NOTHING for `_Float16`/`__bf16` (`wconversion-float16-conversions-unchecked.md`).

**Tried.**  `out/fe_check_conversion_clean.c` (`same`, 68/73 lines ran) and `out/fe_check_conversion_cov2.c` (`same`, adds line 998: `signed char sc = uc`).

**Open.**  `float f = 0.0 / 0.0;` produces a non-constant-expression warning in TCC because `0.0 / 0.0` is not constant-folded (GCC and Clang fold it to NaN and stay silent); `(int64_t)v` at `assign_check.c:972` invokes UB in the host compiler when `v` is NaN or out of `int64_t` range; `signed char sc = 200.0;` (`[2^(n-1), 2^n)` into signed) is not warned because `n - du` also doubled signed `hi` (Clang warns `-Wliteral-conversion`, GCC is silent).

## `yasc_verify_assign`

- hash: 72a27e7706
- status: draft
- report: yasc-verify-assign-skips-owned-ptr-to-bool.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Enforces yasc ownership, move/borrow, restrict, and handle-vs-int assignment/argument/return rules when storing `vtop` into `dt`.

**Needs.**
1. An `int` handle (`type_is_handle`) stored into a plain `int` must be rejected unless passed to a regular-C parameter (`yasc_argument && yasc_argument_c`), and a fresh owned handle result stored into a non-owned `int` must error as never released.
2. A non-constant un-owned value stored into an owned handle must error, and moving an owned handle lvalue (unless to a `drop` parameter or returning a non-constant var) must warn `-Wimplicit-move`.
3. A fresh `owned` pointer result (`YASC_FRESH`, non-lval) stored into any non-owned non-`YASC_UNCHECKED` target (including `_Bool`) must be rejected as never freed.
4. A pointer from regular C (`YASC_UNCHECKED`) entering a yasc `owned`/`view`/`borrows` target (except null pointers) must emit `-Wunchecked`; an owned pointer handed to a regular-C parameter must warn `-Wimplicit-move` (or note moved temp if fresh), and a fresh owned pointer stored into a regular-C place must note moved temp.
5. Storing an un-owned pointer into an `owned` target (except null) must error (with parameter-specific message when `YASC_BODY_PARAM` view), storing into `YASC_RESTRICT` must check `yasc_verify_restrict`, and moving an owned pointer lvalue must warn `-Wimplicit-move`.

**Checked by.**
1. `assign_check.c:425-445` (skip when `(dq | sq) & YASC_UNCHECKED` at line 418; note C-struct `int` field has `dq == 0`).
2. `assign_check.c:442-446` (`yasc_verify_move`).
3. NOTHING when `dt` is not `VT_PTR` (`assign_check.c:449` returns early if `(dt->t & VT_BTYPE) != VT_PTR || (vtop->type.t & VT_BTYPE) != VT_PTR`): `bool b = make_str()`, `return make_str()` in `bool f(void)`, and `take_bool(make_str())` silently accept and leak the owned pointer (`yasc-verify-assign-skips-owned-ptr-to-bool.md`).
4. `assign_check.c:452-469` (except `yasc_owned_to_unchecked` is silent for non-var lvalues like `s.p`).
5. `assign_check.c:470-488`.

**Tried.**  `out/t_yasc_assign_cov.c` and `out/t_yasc_assign_cov2.c` (`-Wlifetime`) exercise handle and pointer rules across lines 415-488; `out/t_yasc_assign_bool.c` hits the missing `_Bool` check (`o0`).

**Open.**  Non-variable owned lvalues (`s.p`) passed to a regular-C parameter (`yasc_owned_to_unchecked`) or stored in a regular-C struct member (`ctx.cp = p` without `move`) were not checked separately.
