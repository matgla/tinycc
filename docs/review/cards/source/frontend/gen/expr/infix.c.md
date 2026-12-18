# source/frontend/gen/expr/infix.c

## `expr_cond`

- hash: e4d9b1d5b7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses `lor [? ... : ...]` via expr_cond_ternary and records the -Wunused-value state (uv_last) afterwards.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  Value correctness lives in expr_cond_ternary (cond.c), not in this function.

## `nrvo_rhs_is_direct_call`

- hash: d53b296a5d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 only if the RHS tokens are a function (or function pointer) name, a balanced parenthesised argument list, and then one of ; , ) ] } :; it reads tokens ahead and replays them.

**Needs.**  1. The token stream is replayed unchanged (pragma, line numbers, EOF).
2. 1 is returned only when the call is the whole RHS: no operator, member access, subscript, `?` or postfix follows the ')'.
3. The first call parsed is the outermost (callee name is a function, so no earlier call).
4. Aliasing of the destination by the callee is excluded elsewhere.

**Checked by.**  1. tok_str_add_tok / begin_macro(str,1) / tok = ident (lines 594-599).
2. line 592: the follow-token whitelist, level==0 test.
3. lines 559-567: tok must be a function or function-pointer identifier.
4. NOTHING here; tcc_ir_sret_dealias (opt/flat/memory/sret_nrvo.c) per the comment at 554-556.

**Tried.**  Programs p1.c, p2.c (judge: same). p1: `x = f(base)` where f reads x through a global pointer after writing its result, `t.in = g()`, `x = h(x, k)` with a 40-byte struct passed by value. p2: the same through a function pointer, through `h->fn(b)`, in a comma `(c++, x = fp(b), x)`, in both arms of `?:`, and `*p = fp(b)`. All agree at every level. Condition 4 only reached through the IR pass, not in this function.

**Open.**  A `]` or `}` follow token was not tried with a struct destination; statement-expression and yasc `catch` followers (tok TOK_catch is not in the list, so 0).

## `expr_eq_objsize_rhs`

- hash: 192d10f0df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wraps expr_eq() in objsize_rhs_begin/end so the pointer value assigned is recorded.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  Only a -Warray-bounds helper; p3.c ran it (judge: same).

## `expr_eq_assign_store`

- hash: 842e1193c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs vstore() and notes the emitted IR range [from,to) for the yasc lifetime check, with the left side's name and deref flag.

**Needs.**  1. next_instruction_index is read before and after vstore.
2. lval encodes tok<<2|kind (same encoding as expr_eq_assign line 639).

**Checked by.**  1. lines 626, 628.
2. expr_eq_assign line 639 and 714 (-t).

**Tried.**  out/p4.c (verification, 2026-12-09: `// diag: -Wlifetime`, `#pragma yasc`, `gtab[i & 1] = gbuf;` and `*pp = &gbuf[1];` into view pointers) ran all 6 lines, no diagnostic at any level (same).

**Open.**  Only reached from yasc code (yasc_store_flow_wanted); affects only a diagnostic (lifetime), not code. A store the check should report (null into a non-'?' element) was not tried.

## `expr_eq`

- hash: fea5b2e217
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses a conditional-expression, yasc `catch` clauses, and an optional assignment; sets expr_eq_assigned to whether it was a plain `=`.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  Lines 728-729 (yasc catch) never ran: no yasc program was written.

## `gexpr_comma`

- hash: f7ce91a1f7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Handles the `, expr` tail of a comma expression: discards each left value, parses the right one, and marks volatile access / array decay on the result.

**Needs.**  1. Each left operand is dropped (vpop_discarded) before the next is parsed.
2. The final value is converted (array/function to pointer).

**Checked by.**  1. lines 746-747.
2. line 761.

**Tried.**  -

**Open.**  Ran in p2/p3 (13 of 15 lines); lines 760 and 765 (volatile comma, constant comma with nocode_wanted) not reached.

## `gexpr`

- hash: 3943651631
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses expr_eq and, at ',', hands off to gexpr_comma with the starting effect count and line.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `expr_const1`

- hash: 78c40d7d45
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses expr_cond with CONST_WANTED_BIT added to nocode_wanted.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  The bit is not removed on a longjmp'd error; irrelevant after tcc_error.

## `expr_const64`

- hash: a9301b0be3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses a constant expression, requires vtop to be a plain constant, and returns its c.i.

**Needs.**  1. vtop is a plain integer constant (no lval/sym/nonconst).
2. c.i is the integer value, so a floating constant must not get here.

**Checked by.**  1. line 791-792.
2. NOTHING (the type of vtop is not checked).

**Tried.**  Not tried: `int a[1.5]` is invalid C, so the judge would reject it; it is a missing diagnostic, not a miscompile.

**Open.**  Float-typed constants in an integer context: see open report yasc-constexpr-int-float-initializer-bits.md for the sibling issue.

## `expr_const`

- hash: f31ad978a0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Calls expr_const64 and narrows to int, erroring if the value fits neither as signed nor as unsigned 32 bit.

**Needs.**  1. A value in [-2^31, 2^32) is accepted and a value outside is an error.

**Checked by.**  1. line 805: `c != wc && (unsigned)c != wc`.

**Tried.**  -

**Open.**  p3.c ran enum values 0xFFFFFFFF and INT_MIN, case labels at 0x80000000 (judge: same). Line 806 (the error) not reached, valid programs only.

## `rhs_looks_boolean`

- hash: cbe5c287e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when the right operand (vtop, operator R) looks like a truth value: comparison/&&/||/! operator, VT_CMP/JMP/JMPI, a _Bool, or (with_one) the integer constant 0 or 1.

**Needs.**  1. vtop is the right operand just parsed (not yet consumed by gen_op).
2. R is the top operator of the right operand, or '!'/0 for a unary one.
3. The constant test sees a plain integer constant only.

**Checked by.**  1. infix.c: check_parentheses is called before gen_op_checked (lines 448-452).
2. lines 444-447 set r.
3. line 248 masks VALMASK|LVAL|SYM and tests is_integer_btype.

**Tried.**  out/p1.c: f1 f3 f7 f8 warn like gcc; f2 `!p == (int*)0` warns, gcc is silent (its integer_zerop accepts a null pointer); line 262 needs an integer type. Only an extra warning next to the pointer/integer mismatch. Opus verification: f2 is not a valid program (int compared with `(int*)0`, which is not a null pointer constant: a constraint violation, C11 6.5.9p2), so its extra warning (p1.c `o0`, line 4) is no bug.

**Open.**  `!x == (1 != 2)` (constant-folded comparison) is a plain constant: not run.

## `check_logical_not`

- hash: a33a852c48
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns for `!a CMP b` (-Wlogical-not-parentheses) and `!a & b`, `!a | b` (-Wparentheses) unless the right side is a truth value or, for ==/!=, the constant 0.

**Needs.**  1. L is an unparenthesised '!' (guaranteed by the caller).
2. vtop is the right operand.
3. the once-per-line key tells operators apart.

**Checked by.**  1. infix.c: check_parentheses line 285.
2. infix.c: expr_infix_l lines 445-449.
3. lines 268 and 275 (tcc_diag_first key).

**Tried.**  out/p1.c f1 f3 f7 f8: warnings equal gcc's.

**Open.**  multi-line expressions: the reported line is the last operand's; not run.

## `check_parentheses`

- hash: a4cdeaaf32
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Emits the -Wparentheses suggestions for operator T with the operands' top operators L and R, delegating the `!` cases.

**Needs.**  1. l and r are top operators of unparenthesised operands, else 0.
2. every gcc case is in the switch.

**Checked by.**  1. infix.c: expr_infix_l lines 444-449 (r from `!` or the nested return, l from the previous iteration or the argument).
2. switch lines 295-331.

**Tried.**  out/p1.c f4-f6 (`a || b && c`, `a && b || c`, `a << b + c`) warn as gcc.

**Open.**  not every combination of the table was compared with gcc.

## `operand_start`

- hash: 9b44617c0d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Snapshots the token hash, token count and side-effect counter at the current position.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  Opus verification: out/p4.c (-Wsizeof-pointer-memaccess): same, 5 of 5 lines.

**Open.**  nothing

## `tokfp_span`

- hash: 810af953c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Hash of the tokens between two snapshots: e.h - s.h*K^n.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  Opus verification: out/p4.c: same, 6 of 6 lines.

**Open.**  nothing

## `fe_span_begin`

- hash: fe44d64b58
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Starts a span at the current token.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  Opus verification: out/p4.c (`memset(s->p, 0, sizeof(s->p))`): same, 4 of 4 lines.

**Open.**  nothing

## `fe_span_end`

- hash: ba666d0928
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Closes the span: replaces h with the span hash and n with its length.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  Opus verification: out/p4.c: same, 6 of 6 lines.

**Open.**  nothing

## `fe_span_paren`

- hash: 5259bf4e55
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Hash the span X would have when wrapped in one pair of parentheses.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  Opus verification: out/p4.c m2 (`memset((s->p), 0, sizeof s->p)`, the operands differ by one pair of parentheses): warns as gcc, same, 6 of 6 lines.

**Open.**  nothing

## `fe_span_same`

- hash: 6566e49a43
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when two spans have the same tokens or differ by one enclosing pair of parentheses.

**Needs.**  1. equal hash over equal length means the same tokens (collisions ignored).
2. the paren form matches tokfp_add's values.

**Checked by.**  1. lines 392-395.
2. fe_span_paren line 386, checked by algebra against tokfp_add (h*K + tok+1).

**Tried.**  algebra by hand; no failing program. Opus verification: out/p4.c m1/m2 warn as gcc, m3/m4 stay quiet: same, 8 of 10 lines.

**Open.**  hash collisions not tried.

## `check_same_operands`

- hash: e1015a9768
- status: draft
- report: tautological-one-sided-paren.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Calls fe_check_same_operands when left and right operands read the same tokens with no side effect in between.

**Needs.**  1. identical tokens.
2. equal effects counter.
3. operands differing by one pair of parentheses count as the same.

**Checked by.**  1. line 410.
2. line 409.
3. NOTHING: line 409 demands equal lengths.

**Tried.**  3: see tautological-one-sided-paren.md (out/p3.c: `p->a == (p->a)`, `x + y == (x + y)` get no warning; gcc and clang warn).

**Open.**  hash-collision false positives not tried.

## `expr_infix_l_fp`

- hash: 6634b93fd0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Operator-precedence loop with operand-hash bookkeeping; returns the top operator.

**Needs.**  1. le/rs snapshots are taken around the operator.
2. check calls get the right l/r.
3. ls NULL disables the compare check.

**Checked by.**  1. lines 439-443.
2. lines 444-449.
3. line 450.

**Tried.**  out/p1.c, p2.c, p3.c. Opus verification of the p2.c `o0`: line 7 (g4 `x + y == (x + y)`) is tautological-one-sided-paren.md; line 10 (g7 `x & y == y`) is a true self-comparison `y == y` that gcc and clang also report (the program lacks the expect comment); line 13 (g10 `x == x + 0`) is an extra but true warning (inference: tcc folds `x + 0` to `x` before the simple-symbol check, op.c fe_self_compare_simple), gcc and clang are silent; not filed.

**Open.**  callers that pass ls NULL get no same-operand check (missing warning only); not run.

## `expr_infix_l`

- hash: 96ff5431db
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Plain operator-precedence loop returning the top operator for -Wparentheses; hands over to the _fp copy when hashing is on.

**Needs.**  1. same behaviour as the _fp copy.
2. a pragma turning the hash on mid-expression is handled.

**Checked by.**  1. the loops are copies (470-498 vs 424-457).
2. line 481.

**Tried.**  out/p1.c.

**Open.**  pragma switching mid-expression not run.

## `expr_infix`

- hash: 1b88987495
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Entry: expr_infix_l with no known left start.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  Opus verification: no caller in the tree (only the prototype in gen_priv.h:150), so no program runs it.

**Open.**  nothing

## `expr_unary_infix_fp`

- hash: b5df7946f5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses unary() recording the left start, then expr_infix_l.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  Opus verification: out/p4.c: same, 7 of 7 lines.

**Open.**  nothing

## `expr_unary_infix`

- hash: 588b3952d4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  unary() then the operators from precedence p, choosing the fp variant when the hash is on.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  Opus verification: out/p4.c: same, 3 of 6 lines.

**Open.**  nothing

## `precedence`

- hash: 922a95c4af
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the binary-operator precedence level (1 `||` … 10 `*/%`) of a token, 0 for anything else.

**Needs.**  1. Every binary operator the lexer can yield maps to its C level; relational tokens ULT/UGE/ULE/UGT/LT/GE/LE/GT all give 7, EQ/NE 6.
2. Non-operators (identifiers, EOF -1, assignment tokens) give 0.
3. The 0x98..0x9b gap tokens (Nset, Nclear, unused) are never lexed.

**Checked by.**  1. infix.c:147-173 and 174-176 (the range ULE..GT through `goto relat`); TOK_SHL '<' and TOK_SAR '>' at 164-166.
2. line 177 default 0; callers' macro at :187 sends negative/>=256 to 0.
3. NOTHING (Nset/Nclear are internal IR tokens; no lexer path found).

**Tried.**  p1.c (judge diag: -Wparentheses on << + | == & < != || && ^ -): same, all 27 lines ran, all expected warnings given.

**Open.**  Whether TOK_Nset/TOK_Nclear could reach parsing through some yasc path was not looked at.

## `init_prec`

- hash: b4ee3bbfee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Fills the 256-entry prec[] table from precedence() once at start-up.

**Needs.**  1. Called before any expression is parsed.
2. precedence is the real function here (the macro is defined after).

**Checked by.**  1. gen/core/state.c:203 in tccgen_init, under the always-defined precedence_parser.
2. macro at infix.c:187 is below the loop at 185.

**Tried.**  p1.c ran all 4 lines.

**Open.**  nothing

## `expr_precedence`

- hash: 3073dae76d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Out-of-line wrapper returning the table-driven precedence of a token.

**Needs.**  1. prec[] initialised (init_prec) before use.
2. tok any int: the macro range-checks it.

**Checked by.**  1. state.c:203.
2. infix.c:187 `(unsigned)i < 256`.

**Tried.**  Used by expr_landor_next in cond.c; not separately attacked.

**Open.**  Callers' `+1` uses and cond.c not read.

## `is_comparison_op`

- hash: 32fb423f9d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  True when the token has precedence 6 or 7, i.e. is == != < <= > >=.

**Needs.**  none beyond the types

**Checked by.**  precedence() is 6/7 only for those tokens (see precedence).

**Tried.**  Warning-only use (check_parentheses, rhs_looks_boolean); p1.c covers it.

**Open.**  nothing

## `op_name`

- hash: 36fddca70b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Spelling of + - & ^ | << >> == != && || for -Wparentheses text, "?" otherwise.

**Needs.**  none beyond the types

**Checked by.**  Callers pass only operators in that set: lines 301 (t SHL/SAR, o +/-), 310/312/324 (t | ^ & == !=), 317 (o +/-); so "?" is never printed.

**Tried.**  p1.c: 12 of 26 lines ran; message texts matched.

**Open.**  Lines 208-211,218-221,224-229 not run (diagnostic text only).

## `expr_eq_assign`

- hash: 32d3b258ff
- status: draft
- report: yasc-errunion-assignment-statement-rejected-as-discard.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Deciding: lowers `=` and compound assignments (`op=`), tagging yasc indirect pointer stores, updating `-Wunused-but-set-variable` and `objsize` RHS state, and hinting NRVO for direct `sret` calls (`dest = f(...)`).

**Needs.**
1. LHS must be an lvalue (`test_lvalue()`), and yasc `a[i] = v`/`*p = v` shape must be captured before `next()` advances `tok`/`fe_lval_*`.
2. Compound assignments (`op=`) must evaluate LHS once (`vdup`) and track RHS for `-Wconversion`/`-Wsign-conversion`.
3. NRVO hint (`dest = f(...)`) is sound only if `dest` is a non-volatile composite (`lhs_is_local` or `lhs_is_reg_deref`), `nrvo_rhs_is_direct_call()`, `dest` meets the callee's `sret` alignment (`!vtop->underaligned`), no byte-swapped `sso_reversed` applies, and saved `nrvo_target_*` state is restored around `expr_eq()`.
4. `expr_eq_objsize_rhs()` runs only for local non-array pointer LHS when evaluated.

**Checked by.**
1. Lines 638-640 (`yasc_store_flow_wanted`, `test_lvalue`).
2. Lines 706-711 (`vdup`, `fe_compound_pending`, `gen_op_checked`).
3. Lines 658-702 check `tcc_state->ir`, `!nocode_wanted`, composite `!VT_VECTOR`, `!VT_VOLATILE`, `lhs_is_local || lhs_is_reg_deref`, `nrvo_rhs_is_direct_call()`, and save/restore `nrvo_target_*`. NOTHING checks `!vtop->underaligned` (packed member) or `!vtop->sso_reversed` (`sso_reversed` is only set for scalar sizes, not structs/complex), and lines 687-690 leave `nrvo_target_loc`/`nrvo_target_vreg` unreset (safe because `call.c:1692` checks `nrvo_target_ptr_vreg >= 0` first).
4. Line 693.

**Tried.**  `out/nrvo_local.c`, `out/nrvo_packed.c`, `out/nrvo_packed2.c`, `out/nrvo_packed_cd.c`, `out/nrvo_packed_vfp.c`, `out/assign_more.c`, `out/yasc_err2.c` all `same` (55 of 55 lines covered across the suite). Packed-member NRVO passed on Cortex-M33 QEMU because `make_inner` stores did not emit unaligned-faulting `STM`/`VSTR` on `sret`.

**Open.**  Packed-member NRVO (`!vtop->underaligned` missing at line 674) could still fault if an `sret` callee emits `LDM`/`STM`/`STRD`/`VSTR` directly on a 1-byte-aligned `p->s = f()` destination.
