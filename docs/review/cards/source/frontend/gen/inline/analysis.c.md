# source/frontend/gen/inline/analysis.c

## `inline_body_scan_names`

- hash: 24a5c96b50
- status: draft
- report: for-decl-in-stmt-expr-stays-open.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Walks a callee body's tokens like its replay parse and sets, for each name in NAMES (names that would bind to a caller/expansion local), FREE if some use binds outside the callee's own declarations, else OPEN/CLOSED; returns 1 if the body defines a nested function.

**Needs.**
1. Every use of a name not marked FREE lies inside the scope of a declaration made by the callee (a parameter, or a declarator before it in an enclosing block).
2. A declaration's scope ends where C ends it: at the `}` of its block, at the end of a `for` statement for a name in its header.
3. Tokens that are not uses (members after `.`/`->`, goto operands, labels, tags, spliced argument tokens) are told apart from uses; spliced ordinals agree with the caller's numbering (`inline_body_free_names_unsafe`, call.c).
4. Anything not read as a declaration counts as a use (errs FREE), including declarators of declarations the walk cannot read.
5. A declaration is recognised only where the C grammar has one (statement start / for header), and a typedef name is told from a variable by the callee's typedefs or the sym table.
6. A `{` that opens a nested function body is told from an initializer or compound literal; the return flag is right.
7. Brace and paren depths stay balanced over the whole token string.

**Checked by.**
1. 785-843 (final block sets FREE unless OPEN); params 666-673.
2. `}` 698-711 for blocks; `;` 733-739 for a for-name, but only at pd == 0: wrong for a for inside `({ })` (BUG, report).
3. 785-794; ordinal match: call.c: inline_body_free_names_unsafe walk (same filter) -- the counting loops (656-665 vs 852-880) agree.
4. 754-761, 779-780, 841-842: conservative default.
5. 764, 795-807 (statement start / for header), typedefs 797-801, 810-822.
6. 687-692, 683-689 closed_prev test: NOTHING proved beyond tries.
7. NOTHING (the walk never checks it; the body is parsed, so braces balance for a valid program).

**Tried.**
- 6: compound literals `(struct S){..}` and `if (c) {` shapes are covered by the closed_prev test (keywords < TOK_UIDENT); not run against a nested-function callee.
- 7: not attacked.
- Same (refused or right): block-closed names, switch-case blocks, for with braces, if-braceless for, struct members named x, `__typeof__(x)`, attribute after declarator, plain use after the block (out/n1-n8, t1-t5, e1-e4).
- Judge cannot name lines covered (coverage unknown); I checked by hand with `inl.sh` (symbol relocs at -O2) which callees were inlined.

**Open.**  The nested-function regime (def_binds path) and typedef shadowing were not attacked. Top-level callers mostly reach `inline_body_shadowed_ident` first, so only nested expansions and nested functions exercise this walk; tests need a B with a local named like A's global. Other statement-expression effects of `pd > 0` (declarations inside `({ })` are not recognised, hence conservative) not exhausted.

## `inline_body_has_side_effects`

- hash: e797aaee27
- status: draft
- report: stmtexpr-side-effect-lost-in-inlined-call.md
- by: Sonnet 5.5 (Claude Code), verified by qwen4-35b-a3b, 2026-12-07
- kind: fact

**Says.**  Returns 0 if the saved body's tokens show no effect that evaluating it under nocode_wanted would lose.

**Needs.**
1. No `++`/`--`/compound assignment in any part the evaluator parses.
2. No plain `=` there other than a declarator's initializer.
3. No `++ -- = op=` inside braces of an expression (statement expression, compound literal).
4. No call with an identifier callee, at any depth the evaluator parses.
5. No call with a non-identifier callee (`)(`, `](`).
6. No effect without an operator or call token: a local's `cleanup` attribute.
7. No volatile read, and no asm, that the evaluator would drop.
8. The exemption of `for` headers covers only code the evaluator never executes.

**Checked by.**
1. 342, 348, at brace depth 1 only (inside expression braces: see 3)
2. 394-403, at brace depth 1 only (inside expression braces: see 3)
3. NOTHING (340, 394) -- bug
4. 374-387, at brace depth 1 only (inside expression braces: NOTHING -- bug)
5. NOTHING -- bug
6. NOTHING tests for a `cleanup` attribute. Inferred, not checked: `cleanup` (tcctok.h:182) is not a keyword (keywords end
   at TOK_UIDENT = TOK_DEFINE, tcctok.h:96), so `cleanup(` at brace depth 1 meets the call shape of 374 and would return 1
   at 386 by accident. Inside expression braces: NOTHING (see 3).
7. NOTHING
8. 340 skips the checks in a top-level `for` header; a `for` inside `({ })` is unchecked -- bug (see 3)

**Tried.**
- 3, 7 (asm), 8: out/stmtexpr.c, stmtasn.c, stmtcall.c, complit.c, asmstmt.c, forstmt.c: hit.
- 5: out/mulzero.c, andzero.c, parenmul.c, starfp.c, ifpar.c: hit. Comma forms paren_call.c, paren_call2.c, fnptr.c, callcond.c: same.
- 6: out/cleanup.c: same. 386 ran, but it also ran in ctl_ident.c (`h()`), so the run does not show that the `cleanup(`
  tokens fired it; armv8m-tcc -O0/-O1/-O2/-Os with its default include path never calls this function for cleanup.c
  (gdb). Attacked, not proven.
- 7 (volatile): out/volread.c: same; output cannot show a dropped volatile read, so this says nothing.
- Controls: out/ctl_top.c (top-level `+=`), ctl_ident.c (`h()`): same.

**Open.**  Whether a volatile read is dropped (needs a look at the code, not at output). No pass or line was shown to cause the hits by a disabling run. The replay path of bodies kept by the decl.c callers was not tested.

## `inline_name_is_typedef`

- hash: bad851c8e9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if token T names a live (non-parked) typedef, looking through sym_find for yasc star-imported names.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  out/o2.c (verifier): callee bodies whose statements start with file-scope typedef names T/U, callee names equal to the caller's params: 5 of 6 lines ran (not the sym_find fallback, l.632), same at all levels.

**Open.**  The yasc star-import path (ts->sym_identifier NULL, sym_find, l.632) never ran; a wrongly-TRUE answer hiding a use not tried.

## `inline_spliced`

- hash: c53e5410f7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if identifier ordinal ORD lies in one of the caller-argument spliced ranges.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  Ordinal counting must match between this file's two scans; not tested.

## `inline_body_free_names_unsafe`

- hash: 96b30b2c86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if a body name the callee does not declare binds in the caller differently than at the callee's definition, or a file-scope callee defines a nested function.

**Needs.**  1. Every name that needs a check is collected, with the same ordinal k as the scan uses.
2. A name found FREE by inline_body_scan_names means unsafe.
3. `) {` seen implies the nested-definition scan runs.

**Checked by.**  1. lines 872-888 (ordinal k incremented for each ident >= TOK_UIDENT, identical to scan's ident_ord).
2. lines 897-898.
3. line 890 (paren_brace).

**Tried.**  two programs with shadowing typedef/locals and nested functions (a2b.c, a3.c): same at all levels.

**Open.**  The scan's declaration reader (known report for-decl-in-stmt-expr-stays-open) is outside the group.

## `inline_record_def_bindings`

- hash: 9126f3068f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records for each user identifier of a nested function's body what it binds to at definition, plus the defining scope and capture flag.

**Needs.**  1. Both token walks count identifiers identically (same size n).
2. Bindings are recorded at the definition scope, not later.
3. def_has_capture reflects captures complete at this point.

**Checked by.**  1. lines 915 and 930 are the same condition.
2. caller guarantees (called at definition).
3. NOTHING (nf->nb_captured may still grow if recorded before body is fully compiled).

**Tried.**  a2b.c with nested functions capturing parameters and block locals: same.

**Open.**  Whether nb_captured is final when called is not checked.

## `inline_def_scope_live`

- hash: 11a8c077c2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the scope in which the nested function was defined is still being parsed.

**Needs.**  1. Same function and nested function.
2. The recorded top-of-scope Sym is still on the local stack (or none was recorded).

**Checked by.**  1. line 946.
2. lines 948-953; with def_scope_top NULL (empty local stack at definition) it returns 1 for any later scope of the same function, NOTHING further checks.

**Tried.**  a2b.c reached 946, 950-952: same.

**Open.**  def_scope_top == NULL means the definition had no locals; a later sibling block with different bindings is only covered by the def_binds comparison.

## `inline_body_has_unsafe_shadowed_ident`

- hash: 5f35d89f06
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if replaying the callee body at the call site would bind a name, tag or enum constant otherwise than the callee means.

**Needs.**  1. Shadowed tags, idents rejected first.
2. A nested callee's recorded scope is live, else refuse unless def_binds recorded and no genuine capture.
3. spliced ranges belong to this func_str.

**Checked by.**  1. lines 965-968.
2. lines 971-976.
3. line 970 (fn->func_str == func_str).

**Tried.**  a2b.c, a3.c: same.

**Open.**  Lines 964, 975-978 partly unreached; no miscompile found.

## `inline_body_has_static_local`

- hash: 50234af3f6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the body contains `static`, __FUNCTION__ or __func__.

**Needs.**  1. Every construct that makes replay non-equivalent through per-site state is named: `__PRETTY_FUNCTION__` has no token in this tree (grep), other candidates (alloca) have open report inline-alloca-body-in-caller-frame.md.

**Checked by.**  1. lines 1001 for the tokens listed.

**Tried.**  a1/a3 without statics: same.

**Open.**  Not checked: `static` inside a macro-expanded token is still TOK_STATIC, fine.

## `inline_body_has_loops`

- hash: 6b90a23fea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the body contains while/for/do.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  out/o1.c (verifier): always_inline callee with a for loop and one without, called from main: 9 of 10 lines ran, same at all levels.

**Open.**  Backward goto is not a loop here; leaf_ops handles goto, this one does not. The NULL func_str return (l.1107) did not run.

## `inline_body_leaf_ops`

- hash: 8f7f3056df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns an operator-count estimate of a body, or -1 if it has a loop, goto, switch, asm or a call to a non-expanding body.

**Needs.**  1. -1 for any construct a leaf cannot have.
2. Calls are recognised by prev token being an identifier before `(`.
3. Recursion bounded.

**Checked by.**  1. lines 1146-1154.
2. line 1156 (a call through `(*fp)(...)` or a macro-like cast `(` after `)` is not seen: counts 0 and is not rejected).
3. line 1162 depth < 4.

**Tried.**  a1.c, a3.c (goto) : same.

**Open.**  Item 2: a call via function pointer expression `(*p)(x)` or `p->f(x)` has prev = ')' or identifier `f`; the identifier case sym_find(f) of a member name could be misread. It only affects cost estimate, not correctness.

## `inline_body_has_unsafe_loops`

- hash: b34e837520
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if a loop appears directly inside `(` or `[`; accepts statement-level for/while/do.

**Needs.**  1. Bracket stack matches brackets of the replayed body.
2. Overflow beyond 64 treated as unsafe.

**Checked by.**  1. lines 1223-1239.
2. lines 1244-1246 (sp > 64 gives 1).

**Tried.**  a1.c has statement-level for in a loop called in for-conditions and expression contexts: same. Comment says `for` is rejected but the code accepts statement-level `for` (comment/code mismatch, no wrong output found).

**Open.**  Stack entries beyond 64 are not written but later pops reuse stale indices only for sp<=64: safe.

## `nested_has_genuine_capture`

- hash: eae744f2ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if some captured name of the nested function is not one of its own parameters.

**Needs.**  1. nb_captured and captured_tokens complete.
2. A captured token equal to a parameter name really refers to the parameter.

**Checked by.**  1. caller guarantees (inline_record_def_bindings, see Open there).
2. lines 1272-1278 compare token only.

**Tried.**  a2b.c: same.

**Open.**  A capture of a parent variable whose name equals a callee parameter would only be recorded if used before shadowing; not tried further.

## `nested_callee_has_genuine_capture`

- hash: c16d9cca74
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the nested function by Sym and returns nested_has_genuine_capture; 0 if unknown.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  Unknown callee answers 0 (not safe direction); callers must check the table first.

## `nested_callee_captures_reachable`

- hash: 7de89d4f41
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the callee's parent is the current nested function or one of its ancestors (or the caller is top level).

**Needs.**  1. Callee found in table, else 0.
2. current_nf NULL implies the callee's parent is the current function.

**Checked by.**  1. lines 1322-1323.
2. line 1324-1325 trusts name scoping: NOTHING in this function.

**Tried.**  a2b.c sibling and nested calls: same.

**Open.**  With current_nf NULL a callee whose parent is another top-level function relies on C name scoping.

## `struct_has_pointer_member`

- hash: 1bf076bb67
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if a struct/union type has a pointer, array, or slice member, recursively.

**Needs.**  1. every pointer-carrying member is seen (arrays and function pointers are VT_PTR)
2. member list walked via sym_first

**Checked by.**  1: analysis.c:41,43 (VT_PTR covers arrays too, so over-approximates); 2: line 38

**Tried.**  Program p1 (struct with array-of-pointer in nested struct, bitfield struct) via auto_inline_sig_ok; same, but the function itself did not run (calls were not auto-inlined). Verifier (claude-opus-5-5): out/v1.c (non-static nsp(struct P) with a nested pointer member, nsb(struct B) bitfields, called in a loop) ran 9 of 10 lines (not 37): same at every level.

**Open.**  Only a false 'no' could hurt; none found. Integer members holding addresses are not pointers in C.

## `auto_inline_type_ok`

- hash: fee8bcff5b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Accepts void, integer, pointer, float, bool and struct base types for inline parameter/return passing.

**Needs.**  1. double/long double rejected on ARM

**Checked by.**  1: default case line 75

**Tried.**  p1 ran it; same.

**Open.**  nothing

## `auto_inline_nonstatic_struct_body_ok`

- hash: d4edbe1741
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Non-static function with a struct parameter is inlinable only when its body is at most 12 tokens.

**Needs.**  1. struct param detected by direct btype

**Checked by.**  1: line 171; size cap is a heuristic only

**Tried.**  Not reached by p1 (calls not inlined). Verifier (claude-opus-5-5): v1.c (nsp, nsb within 12 tokens; nsbig over it) ran 11 of 13 lines: same.

**Open.**  nothing

## `auto_inline_param_count`

- hash: 9e11280c7c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts parameters, ignoring a trailing (void), -1 for a VLA parameter.

**Needs.**  1. VLA param gives -1 so inline is refused
2. variadic/K&R handled by the caller

**Checked by.**  1: line 195; 2: call.c caller (not read in depth)

**Tried.**  p1 with a VLA-array parameter h(n, a[n][n]); same. Verifier (claude-opus-5-5): p1's h is noinline, so the VLA line 195-196 never ran (v1/v2 neither); the -1 path is untested.

**Open.**  VLA parameter path (195-196) not run; variadic callees not checked here.

## `inline_body_has_return_stmt`

- hash: 3cc4f3dbd8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the token string contains TOK_RETURN.

**Needs.**  1. scan stops only at TOK_EOF/0

**Checked by.**  1: line 218

**Tried.**  none Verifier (claude-opus-5-5): v1.c, v2.c ran 8 of 10 lines: same.

**Open.**  Return inside a nested function or statement expression also counts (safe direction? not examined).

## `inline_body_has_apply_args`

- hash: 8d182c577d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the body uses __builtin_apply_args, longjmp or setjmp.

**Needs.**  1. every frame-dependent builtin listed

**Checked by.**  1: NOTHING for __builtin_return_address, alloca, frame_address here (alloca/frame_address are covered at emit.c:783 and in an open report)

**Tried.**  p1 ran it; no non-deterministic return_address program written.

**Open.**  __builtin_return_address(0) in a callee unexamined.

## `inline_body_shadowed_ident`

- hash: 7003482f76
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if a body identifier resolves to a caller local (or enum constant) shadowing a global.

**Needs.**  1. parked syms are globals
2. nested functions excluded

**Checked by.**  1: line 483; 2: line 492

**Tried.**  not reached by p1 Verifier (claude-opus-5-5): v1.c (caller locals gl/E1 shadowing a global and an enum constant around inlined sh/usesT) ran 14 of 15 lines: same.

**Open.**  nothing

## `inline_body_has_shadowed_ident`

- hash: 25e44c7d62
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wrapper for inline_body_shadowed_ident with enum_only=0.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none Verifier (claude-opus-5-5): v1.c (a cleanup(cl) variable, cleanup.c:115) ran both lines: same.

**Open.**  nothing

## `inline_body_has_shadowed_tag`

- hash: f451e099da
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if a body token names a tag redeclared in a local scope.

**Needs.**  1. tag head lookup by any identifier token

**Checked by.**  1: line 524

**Tried.**  not reached by p1 Verifier (claude-opus-5-5): v1.c (caller block declares struct In while inlined tg declares its own) ran 11 of 12 lines: same.

**Open.**  nothing

## `inline_name_binds_local`

- hash: 0f35143276
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the name is bound to something local that a file-scope callee cannot mean.

**Needs.**  1. enum, function and object cases distinguished
2. nested function captured names

**Checked by.**  1: lines 542-553; 2: lines 555-563

**Tried.**  not reached by p1 Verifier (claude-opus-5-5): v1.c ran 11 of 21 lines (not the enum/nested-function/capture branches 544-562): same.

**Open.**  Enum-constant, nested-function and captured-name branches (544-562) not run.

## `inline_def_binding`

- hash: 1f2b27a13d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the Sym for a non-global binding, NULL for a file-scope one.

**Needs.**  none beyond the types

**Checked by.**  trivial: used for equality comparison

**Tried.**  none Verifier (claude-opus-5-5): out/v2.c (GNU nested functions add/mul inlined, a caller local K shadowing enum K; output stated with // expect, clang rejects nested functions) ran 5 of 7 lines: same.

**Open.**  nothing

## `inline_name_find`

- hash: c2f8eff63d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear lookup of a name state by token.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none Verifier (claude-opus-5-5): v1.c ran all 5 lines: same.

**Open.**  nothing

## `inline_tok_in`

- hash: 047105783e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Membership test in a strided int array.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none Verifier (claude-opus-5-5): v1.c ran all 5 lines: same.

**Open.**  nothing

## `inline_tok_is_decl_spec`

- hash: 2f0561a39e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for tokens that begin or continue declaration specifiers.

**Needs.**  none beyond the types

**Checked by.**  trivial: token ranges; a missing one is not examined

**Tried.**  none Verifier (claude-opus-5-5): v1.c ran all 3 lines: same.

**Open.**  Token-range completeness not verified.

## `inline_tok_is_declarator_qual`

- hash: 11ff64a5bb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for qualifier/attribute tokens in declarators.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none Verifier (claude-opus-5-5): v1.c ran all 3 lines: same.

**Open.**  nothing

## `inline_body_writes_ident`

- hash: cb6d328978
- status: draft
- report: inline-body-writes-ident-misses-parenthesised-write.md, inline-body-writes-ident-ignores-linenum.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if the token stream writes to or takes the address of parameter `ident_tok`, gating `always_inline` constant-argument substitution into inline-asm input operands (`call.c:3001`, `tccasm.c:2981`).

**Needs.**
1. Returns 0 safely if `func_str` is NULL or `ident_tok < TOK_UIDENT`.
2. Direct assignments (`=`, `op=`), pre/post `++`/`--`, and address-of (`&`) on `ident_tok` return 1.
3. Parenthesised writes/address-of (`(x) = e`, `++(x)`, `&(x)`) and inline-asm output/in-out operands (`"=r"(x)`, `"+r"(x)`) return 1.
4. `TOK_LINENUM` (and other pseudo-tokens) between the operator and `ident_tok` (`x
= e`, `++
x`, `x
++`, `&
x`) are skipped before testing adjacent tokens.

**Checked by.**
1. `analysis.c:1434-1435`.
2. `analysis.c:1455-1465`.
3. NOTHING -> `inline-body-writes-ident-misses-parenthesised-write.md`.
4. NOTHING (`analysis.c:1452` and `1467` do not skip `TOK_LINENUM`) -> `inline-body-writes-ident-ignores-linenum.md`.

**Tried.**  `out/linenum_write.c` -> `hit` (`1 8 10 2 5` at `-O1/-O2/-Os`, hosts and `-O0` print `7 9 11 33 5`); control `out/linenum_ctrl.c` (same code without newlines) -> `same` (`7 9 11 33 5` at all levels). Verified closed `inline-writes-ident-misses-asm-output.md` is absent from `docs/bugs/` and superseded by `inline-body-writes-ident-misses-parenthesised-write.md`.

**Open.**  `TOK_PACK_REPLAY` inserted by `_Pragma("pack(...)")` inside a saved body between an operator and `ident_tok` was not tested.

## `inline_scan_body_features`

- hash: 9bbe5ab71d
- status: draft
- report: const-eval-inline-body-addr-of-label-fails.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets has_addr_of_label when `&&ident` follows a token that cannot end an expression, and has_inline_asm when an asm keyword occurs.

**Needs.**
1. A `&&label` in a primary position is detected (prev2 test).
2. An expression-ender before `&&` is not in the list (e.g. `}` , string literal, TOK_CLONG-like) would give a false "not label" answer.
3. Any asm keyword token is seen.

**Checked by.**
1. line 1496-1506.
2. Lines 1500-1504 enumerate ender tokens; a missing one only matters for a label address after it, which is rare (`x ? a : &&l` after ':' is accepted as label).
3. line 1508.

**Tried.**  Only read; the open report covers the consequence of the label path.

**Open.**  Number tokens TOK_CLONG/TOK_CULONG are not in the ender list but `n && x` with a long constant would only err toward 1 (safe, fewer inlines). Not run.

## `inline_push_hidden_label_frame`

- hash: 277ea19a6d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a (tokens, saved_labels, count) frame, doubling the array when full.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `inline_pop_hidden_label_frame`

- hash: 59ff1c132f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Removes the frame whose token array is `tokens`, searching from the top, and closes the gap.

**Needs.**
1. A frame for `tokens` exists (else nothing happens, harmless).
2. The remaining frames keep their order.

**Checked by.**
1. 1660 (no match: falls out, harmless: the frame was already unwound by recovery).
2. 1662-1664 shifts down.

**Tried.**  Reading only; the shift is a plain overlap-safe forward copy.

**Open.**  Two tokens arrays with equal pointers cannot coexist (both live malloc blocks).

## `inline_release_hidden_label_bindings`

- hash: f8e6d947bc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees all remaining frames' arrays at TU teardown without restoring label heads (label_stack pop does that).

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `inline_hidden_label_depth`

- hash: 35f3b04778
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the number of live frames.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `inline_unwind_hidden_labels`

- hash: a124cc97fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pops frames above depth `to`, restoring each frame's saved label heads in reverse order and freeing its arrays.

**Needs.**
1. Frames above `to` are popped newest first so nested saves restore in LIFO order.
2. The unwound frames' arrays are freed exactly once (the call site's restore never runs after a longjmp).

**Checked by.**
1. 1694-1698 (top down, reverse index).
2. 1699-1702 frees and nulls; the normal path frees through inline_restore_label_bindings after pop, which removes the frame first (1776).

**Tried.**  `out/recov.c` (diag program, two errors, one inside an always_inline body with a label): same; the function ran, but with no frame above `to` (1696-1702 not run).

**Open.**  A recovery that resumes inside an expansion whose frame was below `to` while the error came from a deeper expansion: not run.

## `inline_collect_ident_tokens`

- hash: ccbe4cda0e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the distinct identifier tokens (>= TOK_UIDENT) of the body in a malloc'd array.

**Needs.**
1. Every identifier in the body, including labels, is listed once.
2. The array grows without overflow.

**Checked by.**
1. 1724-1730, scan until the terminating 0 or EOF.
2. 1732-1736 doubling realloc.

**Tried.**  Reading only.

**Open.**  A token stream whose final entry lacks the 0 terminator: the stream comes from a TokenString, which always ends with 0.

## `inline_hide_label_bindings`

- hash: b0f0209882
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Saves and clears the label binding of every identifier of the body and records a frame; returns the saved array.

**Needs.**
1. Every body identifier's label head is cleared before the replay, so body labels do not collide with caller labels.
2. The frame is pushed only after the arrays are complete (an error in between leaks nothing).
3. For count == 0 returns NULL and no frame.

**Checked by.**
1. 1762-1766.
2. 1770 after the loop.
3. 1758-1759; the caller then passes NULL/0 to restore, which pops nothing and frees NULL.

**Tried.**  Reading only.

**Open.**  Identifiers outside the body that a `goto` in the body names (label defined in the caller): those are hidden too, by design; not run.

## `inline_restore_label_bindings`

- hash: 7e17213423
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pops the frame and writes the saved label heads back, then frees both arrays.

**Needs.**
1. Frame popped before arrays freed (recovery must not free twice).
2. Heads restored for all `count` tokens.

**Checked by.**
1. 1776 then 1781-1782.
2. 1777-1780.

**Tried.**  Reading only.

**Open.**  Restore order is forward; ident tokens are distinct (collect dedups) so order is irrelevant.

## `guard_type_keyword`

- hash: dab7139bf5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: t is a type specifier or qualifier keyword; "no" makes callers reject the expression (safe).

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `guard_is_name`

- hash: 8df97c2b83
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: t is an identifier token.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `guard_find`

- hash: 3ea2432b09
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear search of t in an int array.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `guard_note_name`

- hash: 6cc71ef813
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a free (outer-scope) name read by the head, or returns 0 when it cannot be replayed.

**Needs.**
1. `__func__`/`__FUNCTION__` rejected.
2. Members and tags are not names to bind.
3. A new free name fits the table, else reject.

**Checked by.**
1. 1868.
2. 1871.
3. 1876-1877.

**Tried.**  Reading only.

**Open.**  A member name after `.` that equals no local is skipped, correct; a typedef name used as a type (`(T)x`) is recorded as a free name: conservative.

## `guard_expr_ok`

- hash: 73595449e2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when tokens [b,e) form a side-effect-free, call-free expression whose names are noted.

**Needs.**
1. No write: no `=`, op=, `++`, `--`, comma, `sizeof`, statement-expr, `{`.
2. No call: `name(`, `)(`, `](`.
3. Every name is noted (guard_note_name).
4. Empty range rejected.

**Checked by.**
1. 1929-1930 default rejects every token not in the allow list (`=`, TOK_INC, ',' absent).
2. 1905-1906.
3. 1893.
4. 1885.

**Tried.**  `out/guard.c` (static void body with a typedef declaration, an assignment and an `&&` test, called three times at -O2): same, the guard head is built. Checked the allow list against tcc.h: TOK_ISCOND covers && || == != <= >= < >.

**Open.**  Reads that trap (`/`, `%` by zero, `*p`) are accepted: whether double evaluation of the head matters depends on callers (other function); volatile reads not rejected: not run.

## `guard_match`

- hash: d3a03ec506
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Index of the bracket closing the one at `open`, or -1.

**Needs.**
1. tk[open] is an opener (else depth goes negative-never 0, may return wrongly).
2. Brackets are balanced within [open,n).

**Checked by.**
1. callers (2045, 1971, 2085, 2088) pass an opener.
2. returns -1 when unbalanced; callers check.

**Tried.** out/guard1.c (verification, static void guard function with typedef'd locals and a caller local `lim` shadowing the head's free name, -O2): same; it runs every guard function. Mismatched kinds ( `(]` ) are not distinguished, but the stream came from a parsed body.

**Open.**  nothing

## `guard_decl_ok`

- hash: 5d2178c998
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Accepts a declaration [b,e] of plain locals with effect-free initializers, recording the local names.

**Needs.**
1. Every declared name is distinct from params/self and not capped.
2. Initializers are effect-free (guard_expr_ok).
3. Initializer extent ends at a top-level `,` or e.
4. Only `*` and type keywords/names appear as declarator syntax.

**Checked by.**
1. line 1960.
2. line 1977.
3. lines 1967-1976 (skips (),[] only; `{`/`?:`/commas in braces excluded earlier at 2057).
4. lines 1984-1993.

**Tried.** out/guard1.c (verification, static void guard function with typedef'd locals and a caller local `lim` shadowing the head's free name, -O2): same; it runs every guard function. Read; `int a = b ? c : d, e;` fine; array/function declarators `[`,`(` rejected at 1993.

**Open.**  Unsure: `int x = y;` where a type name token is a typedef used as variable name; not tried.

## `guard_decl_start`

- hash: ed10f8bb90
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Says whether token t starts a declaration.

**Needs.**
1. Names bound by the head are not types.
2. Only file-scope typedefs count.

**Checked by.**
1. line 2007.
2. line 2010.

**Tried.** out/guard1.c (verification, static void guard function with typedef'd locals and a caller local `lim` shadowing the head's free name, -O2): same; it runs every guard function.

**Open.**  A caller-local typedef shadow is handled by guard_head_captures_local.

## `inline_body_guard_head`

- hash: c1bd315c94
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds a head-only replay token string for a void guard function, or NULL; sets free_names.

**Needs.**
1. Function is void, non-variadic, body small.
2. Allocated tk array is large enough and freed.

**Checked by.**
1. line 2161-2162.
2. unique_ptr line 2165; guard_head_scan bounds n by GUARD_HEAD_MAX_TOKENS.

**Tried.** out/guard1.c (verification, static void guard function with typedef'd locals and a caller local `lim` shadowing the head's free name, -O2): same; it runs every guard function. Trivial wrapper, logic lives in guard_head_scan (not in group).

**Open.**  nothing

## `guard_head_captures_local`

- hash: 212acd45cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if any free name of the head now binds to a local (scope>0 or local enum constant), or free_names is NULL.

**Needs.**
1. Every free name is checked, including self call name.
2. A name with no binding at all (lazy) is fine.
3. t is a valid identifier token.

**Checked by.**
1. loop 2180-2187 (self appended in guard_head_scan 2128).
2. s NULL handled 2185.
3. free names come from guard_is_name tokens.

**Tried.** out/guard1.c (verification, static void guard function with typedef'd locals and a caller local `lim` shadowing the head's free name, -O2): same; it runs every guard function. Typedef/var scope>0 covered by sym_scope; parked syms ignored as intended.

**Open.**  Does not detect a local macro-like use; macros are expanded before token store.

## `nested_capture_is_read_only`

- hash: 690b897f79
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when a nested function's body (token stream) never visibly writes or takes the address of a genuinely captured variable, so it may be inlined by token replay; 0 otherwise.

**Needs.**
1. Every write to a captured object is recognised as a write, not only `x = `, `x op= `, `x++`, `++x`, `&x` with the name directly adjacent.
2. A write to part of a captured aggregate (`arr[i] = `, `s.f = `, `s.f++`, `p->f` of captured struct) counts as a write to the capture.
3. A capture name wrapped in parentheses (`(x) = 1`, `++(x)`, `&(x)`) is looked through.
4. Writes reached some other way (call of another nested function that writes, pointer saved earlier) are covered by the other function's own check or by capture-set logic.
5. Parameters with VLA dimensions are rejected (side effects in dimension expressions).
6. A parameter that shadows a captured token is not counted as a capture.
7. The token walk sees every token (scan stops at TOK_EOF or value 0; a token whose value is 0 or an unread peek must not end it early).
8. A name that the body redeclares as a local (shadowing the capture) must not make the answer unsafe in either direction.

**Checked by.**
1. analysis.c:1407-1417 only for adjacent `=`, TOK_ASSIGN, TOK_INC/DEC, `&`.
2. NOTHING: the next token for `arr[1] = ..` is `[`, for `s.b = ..` is `.`; neither is tested, and `prev == '&'` is the only address test (`&arr[1]`, `&s.b` are caught by prev, but `arr[1] = 2`, `s.b = 7`, `s.b++`, `arr[0] += 1` are not).
3. NOTHING: `(x) = 9` has `(` before and `)` after x; neither is tested (same gap as the open report inline-body-writes-ident-misses-parenthesised-write.md, here in the sibling function).
4. nested_has_genuine_capture / decl.c:2762 callers; not examined.
5. analysis.c:1353-1358.
6. analysis.c:1363-1378.
7. analysis.c:1389-1393 (not examined further).
8. NOTHING (conservative: a shadowed local named like a capture only rejects more).

**Tried.**
- 2: out/a1.c (array element write `arr[1] = arr[1] + 5`, `arr[0] = 5` in a nested function), out/a2.c (struct member write, parenthesised write), out/a3.c (write through saved pointer, `x++`), out/a4.c (`x = x + 3`, write through local pointer to capture): judge (re-run by the verifier 2026-12-11) `same` for all four, 34-36 of 49 lines ran. In a1/a2 the write-return lines 1408, 1411, 1414, 1417 did not run, so the array-element / member / parenthesised writes were judged read-only (whether the bodies were then inlined was not checked), yet the output matched the hosts: no wrong code shown.
- 3: out/a2.c g(): same.

**Open.**  Every NOTHING above is a reading of the source, not a confirmed miscompile (the programs that reach it are `same`); whether a read-only decision on `arr[1] = ..` or `s.b = ..` actually produces wrong code depends on how the replayed body is compiled (the "VAR-to-VAR IR pattern" concern), which I did not establish. Not looked at: tok_get, nested_has_genuine_capture, decl.c inlining path.

## `guard_head_scan`

- hash: 97c869d6a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns a replayable "guard head" token string (`{ prefix; if (cond) self(params); }`) when the saved body of a static void function is `{ effect-free local decls/assignments; if (cond) { work } ;/return;/forward-goto/label tail }`, plus the head's free names; NULL otherwise.

**Needs.**
1. The body is exactly prefix + one `if` without `else` + a tail that does nothing, so skipping the call when `cond` is false loses nothing.
2. The prefix initialisers and `cond` write nothing, call nothing and have no side effect (no `=`, `++`, `,`, call, volatile access), so evaluating them in the caller and again in the callee is unobservable.
3. Every parameter is a named, non-volatile, non-array, non-VLA int/short/byte/bool/pointer (at most 15), so `self(params)` passes exactly the values the head saw.
4. The head contains no `self` name and no `__func__`/`__FUNCTION__`.
5. Every free name read by head means the same thing when replayed in the caller (file-scope binding; shadowing is checked by the caller with `free_names`); a leading name is a declaration only if it is a file-scope typedef not rebound by a param or local.
6. A head local never takes the name of a parameter or `self`.
7. Tail labels/gotos: only forward gotos, each resolved by a later tail label (no loop, no goto into work).
8. Arrays/limits: tk[], params[], locals[], free[], labels[] never overflow; tk[i+1], tk[cond_close+1], tk[k+2] are in range.
9. The function returns void (a `return;` tail is valid and no value is lost).
10. A head local is a plain scalar/pointer/struct object with no array, VLA, `static`, attribute, `typeof`, braces.
11. The head's tokens do not name a label of the callee (`&&label` in cond) that the caller does not have.
12. The test reads no volatile pointee (the call repeats the test, so a volatile read would be done twice).

**Checked by.**
1. 2045 (`{ ... }` spans all), 2052-2081 (prefix shapes), 2083-2090 (`if (` cond `) {` ... no else), 2093-2119 (tail).
2. 1929 (default rejects `=`, `++`, `--`, `,`, `?` aside), 1905 (call), 2057 (braces), 2067/2077 (only `local = expr;`); volatile *variables* only by function.c:1759 (`!ir->func_has_volatile_access`), not here.
3. 2021-2023.
4. 2039 (`t == self`), 2021, 1868.
5. 1873-1878 (free names recorded), 2007-2010 (typedef test), caller guard_head_captures_local (analysis.c:2183) and call.c:2873.
6. 1960.
7. 2100-2119 (`seen` rejects a backward goto, `npending` must be 0).
8. 2021 (nparams), 2039 (n), 1876 (free), 1960 (locals), 2102/2109 (labels), 2083/2100 for tk bounds; tk[cond_close+1] relies on guard_match(…,0)==n-1 (2045).
9. NOTHING here; caller inline_body_guard_head (analysis.c:2159).
10. 1992 (only `*` and type keywords between names), 2057, 2071.
11. NOTHING in this function (`&&` is TOK_LAND, accepted by TOK_ISCOND at 1899, the label name becomes a free name); call.c:2873 has `has_addr_of_label`/`func_has_label_addr` which I did not trace.
12. NOTHING here; function.c:1759 covers it through the IR flag.

**Tried.**
- 2 (pointer-to-volatile read twice): not tried as a program; a double read is unobservable on the host/QEMU judge.
- 5 (shadowing by the caller's locals, enum, typedef, struct tag, head local names equal to caller names, params named like caller locals): a2/a4/a5/a6/c1/c3 same, replay ran (lines 2125-2153).
- 3 (narrow/bool params, args with side effects, 7 params, args in `?:`, `for` increment, comma): a1, c1, c2 same.
- 7/8 (forward goto chains, `else ;` etc.): a3, a5 same.
- 11 (`&&done` in cond, caller with and without its own `done`): a7, a8 same (head built, no miscompile; presumably the call site refuses).
- A pointer-to-VLA parameter (`int (*a)[n]`) is not excluded by 2021 (VT_VLA is tested on the parameter, not its pointee) but tcc -O0 already miscompiles such a function (b1.c HardFaults, a2.c wrong output; judge `o0`): docs/bugs/vla-pointer-parameter-row-size-never-computed.md (row-size slot of a pointer-to-VLA parameter never written), not guard-head specific.

**Open.**
- Weak: the checks all held; no new bug. Never reached by any program: 2023 (param rejection), 2040, 2046, 2058, 2062, 2068, 2074, 2077-2079, 2084, 2087, 2090, 2097, 2118, 2121 (the rejection paths), so the NULL returns of the scanner are untested by my programs; only the accepting path ran.
- Whether the pointee-volatile pointer param with an exact volatile double read is exposed was not tested (not observable on the judge).
- Not traced: how call.c refuses a head with `&&label`; yasc `TOK_PACK_REPLAY` handling at 2037.

## `auto_inline_sig_ok`

- hash: 35479c2540
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Reports whether a function's return and parameter types are safe for token-replay auto-inlining (1, or 2 for `void` returning with a 64-bit integer parameter, else 0).

**Needs.**
1. `func_sym->type.ref` is non-NULL and the symbol is not weak.
2. Return type is a supported scalar, pointer, or struct (not `_Complex`, `double` on ARM, `long double`, `_Float16`, or `__bf16`).
3. Vector return types (`VT_VECTOR` with `VT_STRUCT`) are either rejected or handled by the inline return path.
4. `_BitInt(N)` return and parameter types are either rejected or handled by inline parameter/return binding.
5. Parameters are named (`p->v != 0`) and have supported scalar, pointer, or struct types (`VT_COMPLEX`, `double` on ARM, `long double`, `_Float16`, `__bf16`, and `VT_VECTOR` params rejected).
6. VLA parameters (`VT_VLA`) are not auto-inlined without evaluating bounds.
7. Non-static struct parameters are <= 16 bytes and free of pointer members; static struct parameters > 16 bytes or with pointer members are safely copied on entry.
8. `void` return with a `long long` parameter returns `2` so callers apply the stricter body-length cap.
9. K&R (`FUNC_OLD`) parameter conversions and `volatile` qualifiers are preserved if allowed.

**Checked by.**
1. `analysis.c:86`, `92`.
2. `analysis.c:98-105` via `auto_inline_type_ok` (`analysis.c:54-78`).
3. NOTHING (`ref->type.t & VT_VECTOR` is unchecked; `call.c:3129` + `block.c:479` handle `VT_STRUCT | VT_VECTOR` returns via `vstore`/slot redirect).
4. NOTHING (`VT_BITINT` masks down to `VT_BYTE`/`VT_SHORT`/`VT_INT`/`VT_LLONG` in `auto_inline_type_ok`).
5. `analysis.c:110-128`, `141`.
6. NOTHING in `auto_inline_sig_ok` (`decl.c:1184`, `1292` check `func_has_vla_param_exprs` and `call.c:2771` checks `auto_inline_param_count`; `decl.c:2760` nested and `cleanup.c:91` do not check `func_has_vla_param_exprs`).
7. `analysis.c:134-137` (`!(func_sym->type.t & VT_STATIC)` exempts static functions; `call.c:3033-3042` copies via `vstore()`).
8. `analysis.c:143-147`.
9. NOTHING in `auto_inline_sig_ok` (`call.c:2987` converts `FUNC_OLD` args; `volatile` parameter drop is `call.c:2944`, open `inline-expansion-drops-volatile-parameter.md`).

**Tried.**  `out/vec_ret.c` (16/8/4/2-byte vectors), `out/bitint_sig.c` (`_BitInt(5/12/24/48)`), `out/struct_alias.c` (static > 16B and pointer-aliasing struct params), `out/sig_edge.c` (alias reread, K&R `signed char`/`short`/`float`, `weak`, `_Complex`, `double`, vector param, unnamed param, non-static big/ptr struct), `out/sig_struct_ret.c` (packed/aligned/two-return structs, `struct { long long }` void cap), `out/sig_nonstatic.c` (non-static `(void)`, `double`, `_Complex`, unnamed param, struct return) — all `same`.

**Open.**  `analysis.c:87` (`!ref` unreachable for valid `FUNC` syms) and `VT_VLA` on `cleanup.c:91` / `decl.c:2760` (nested) were not tested.

## `inline_body_has_large_local_array`

- hash: 951576dd63
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial heuristic predicate returning 1 if the token stream declares a local array of at least `limit` bytes, used only by `called_once_body_ok` (`emit.c:810`) to avoid growing a caller's frame (returning 0 is always semantically safe).

**Needs.**
1. None beyond the types.

**Checked by.**
1. `analysis.c:1024-1093`.

**Tried.**  -

**Open.**  nothing

## `inline_body_asm_is_machine`

- hash: 07981bd032
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if every `asm` statement in `func_str` is accepted by `asm_machine_call_name` (system instructions with at most one `"=r"`/`"r"` operand, no register clobber, no `asm goto`), allowing auto-inlining at `-O1+`.

**Needs.**
1. On non-ARM or without `CONFIG_TCC_ASM`, returns 0.
2. Rejects malformed `asm` syntax, templates >= 256 bytes, `asm goto` (`section > 3`), > 2 operands, constraints > `sizeof(op->constraint)`, non-`memory`/`cc`/`flags` clobbers, and non-machine templates/constraints.
3. Rejects or safely skips `TOK_LINENUM` / split string literals inside an `asm` statement.
4. Any `asm` statement accepted here whose operand C type (`vt`) is later rejected by `tccasm.c:3227` (`long long`, `float`/`double`, `regvar`) stays valid when emitted as `INLINE_ASM` in the caller.

**Checked by.**
1. `analysis.c:1530, 1614-1617`.
2. `analysis.c:1545-1612` and `arm-thumb-asm.c:1323-1413` (`asm_machine_call_name`).
3. `analysis.c:1545, 1591, 1595, 1611` (any `TOK_LINENUM` in those positions causes `return 0`).
4. NOTHING in `inline_body_asm_is_machine` (`ops[i].vt == NULL` here; `tccasm.c:3227` re-checks `asm_machine_call_name` with real `vt` and falls back to `INLINE_ASM`).

**Tried.**  `out/asm_machine.c` (`nop`/`yield`/`sev`/`isb`/`dsb`/`dmb`, `mrs [ret], control`, non-machine `add`, `regvar` operand `"r"(r)`) and `out/asm_machine2.c` (`mrs`/`msr` `primask`, `"memory"`/`"cc"`/`"flags"`, `r4` clobber, `asm goto`) — both `same`. `out/always_bitfield_asm.c` hit `o0` (`0` vs `21`) due to known open `asm-output-narrow-lvalue-stored-as-word.md` in `tccasm.c` at `-O0`, not `inline_body_asm_is_machine`.

**Open.**  `extern int x __asm__("nop");` local declaration inside an auto-inlined body was not tested (harmlessly returns 1).
