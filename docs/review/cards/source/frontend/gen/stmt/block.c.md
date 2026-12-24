# source/frontend/gen/stmt/block.c

## `gen_return_emit`

- hash: 470877cf19
- status: draft
- report: vla-struct-return-copied-after-sp-restore.md, cleanup-attribute-runs-before-return-value-is-read.md, vla-complex-return-loses-imaginary-part.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  Emits a `return`: fixes the operand in some cases, runs the scope exits (cleanups, defers, VLA restore), then
emits RETURNVALUE / the struct copy, or inside an inline expansion writes (or redirects) the inline return slot.

**Needs.**
1. A scalar lvalue operand is read before SP is restored past a VLA it may lie in.
2. A struct or `_Complex` operand is copied out before SP is restored past a VLA it may lie in.
3. The early load of (1) keeps the whole value for every type that reaches it.
4. The value is fixed before `__attribute__((cleanup))` calls run (lvalue read first).
5. The value is fixed before defer bodies run.
6. VT_CMP / VT_JMP operands survive the code emitted by cleanups.
7. The inline struct redirect happens only on the first return, with no earlier copy.
8. The redirect target is a plain local whose bytes stay intact until the caller reads them.
9. The inline scalar path materialises flags and lvalues, and writes a narrow type as a whole extended word.
10. The inline scalar path keeps the whole value for `_Complex`.
11. Under -b, the value is read before the regions are deleted.
12. At an error exit, the RETURNVALUE just emitted is the one recorded.

**Checked by.**
1. 437-455
2. NOTHING (437 excludes struct): bug, see report (hit at -Os, out/k.c)
3. NOTHING for `_Complex`: out/c.c differs already at -O0 (judge "o0", imaginary part lost); the fixed-array control
   out/c2.c is "same". Bug, see report vla-complex-return-loses-imaginary-part.md
4. NOTHING: `defer_settle_return_value` skips entries with `type.t == 0`, which are the cleanup attribute (defer.c).
   Wrong from -O0: out/a.c (global and the cleaned variable itself), out/h.c (struct and scalar, inline functions),
   out/l.c. Bug, see report cleanup-attribute-runs-before-return-value-is-read.md
5. 457-458 (`defer.c: defer_settle_return_value`)
6. NOTHING
7. 486-487
8. 486 (`vtop->vr == -1`, local lvalue) only
9. 527, 534-545, 559-563
10. NOTHING
11. 470-471 (scalar); structs rely on bcheck deletion not changing bytes
12. 578-579 (`lifetime.c: tcc_ir_lt_error_return` checks the op)

**Tried.**
- 1: int, long long, double, signed char from a VLA, one in an inline function (out/o.c): same, 447-454 ran.
- 6: inline and noinline `return a > b;`, `a && b`, `*p + 1` with a cleanup call (out/m.c): same.
- 6: `return a > b;` and `return a && b;` with a cleanup call (out/b.c): judge "missed", but output did not differ; out/l.c
  `return g > 3;` showed only the problem of (4).
- 8: by-value and const params returned, array element, compound literal, packed member, nested expansions
  (out/f.c, out/g.c, out/i.c): same.
- 10: `static inline` functions returning `_Complex` (out/e.c, out/n.c): same, but 527-571 did not run, so the
  condition was never reached. Not attacked.
- 9: narrow, bool, bitfield and 64-bit returns (out/j.c), inline `return *p;` and narrow return (out/m.c): same.

**Open.**
- o0 programs: out/a.c, out/h.c, out/l.c are (4), report cleanup-attribute-runs-before-return-value-is-read.md;
  out/c.c is (3), report vla-complex-return-loses-imaginary-part.md (its struct half prints right). All four
  confirmed wrong at -O0 and -O1.
- A cleanup that modifies the returned struct local itself: the hosts disagree (out/d.c), not judged.
- Not exercised: defer / errdefer and error exits (yasc, no host), -b (463-473).

## `block`

- hash: dc5ea081c3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: rewrites+reports

**Says.**  Parses one C statement and emits its IR: jumps and backpatch chains for if/while/for/do/switch/goto/labels/return, case tables, scope entry and exit, and the reachability (CODE_OFF) and diverge facts the caller uses.

**Needs.**
1. Every forward jump chain (if-else, loops, break, continue, goto) is patched to the right instruction; an empty chain is -1.
2. Code after a statement is marked unreachable (CODE_OFF) only when no path reaches it, and a label, case or default that is entered by a jump turns it on again.
3. A switch value is evaluated once at entry and the dispatch uses that value, whatever the body writes (a param or temp vreg reused without a copy, a bitfield extracted before the table).
4. The case values are converted and ordered by the type of the dispatch compare (case sign of an unpromoted type).
5. A jump table's default entries and its bounds check are resolved against the real default label, or the end of the switch.
6. break, continue and goto leave the scopes they cross (VLA restore, cleanups) and the value of a statement expression is settled first.
7. `while(1)`, `for(;;)` and `do{}while(const)` end reachability only when there is no break (a == -1) and the condition is a true constant.
8. Fall-through state (stmt_ft) and stmt_diverges follow the last statement of a block, not a nested one.
9. A computed or asm-goto entry to a label is a basic-block start (basic_block_start, is_jump_target).

**Checked by.**
1. 829, 847, 857, 894-895, 1155-1156, 1178, 1193-1195, 1346; empty chain -1 at 1466 (a goto with cleanups). The label case at 1531-1536 patches pending chains.
2. 830, 858 CODE_ON; 850-853 both arms; 897, 1161, 1197 CODE_OFF; 1350 for switch_exits_all. A label does not call CODE_ON in block() itself (1542-1550): NOTHING at this line, it rests on gind() or label_note.
3. 1273-1278 (reuse only for a full-width TEMP or non-local PARAM), 1286-1287 (bitfield).
4. NOTHING in block(): value64() at 1366 converts by the switch type, and the ordering is in case_sort (open report switch-case-sign-of-unpromoted-type.md).
5. 1319-1327, 1306-1312.
6. 1062-1064, 1074 leave_scope; the statement-expression value read after the cleanups is an open report (stmt-expr-value-read-after-cleanup.md). VLA freed before block-end cleanups: open report.
7. 891, 1159-1161, 1187-1197.
8. 965 for the end of a compound block. The catch block case is an open report.
9. 1543-1547.

**Tried.**
- 1: if/else with gotos into dead arms (if(1) else, while(0), for(;0;), dead switch): out/p1.c; same.
- 1, 2, 7: while(1)/for(;;)/do-while(const) with break, continue, goto out and a nested switch: out/p1.c, p3.c, p12.c; same.
- 2: switch whose last arm returns, with a label reached by an outside goto (f7 in p1.c), Duff's device (p12.c d1), goto into a switch (d2); same.
- 3: switch on a param, a temp, a pointee, a volatile, `x++`, a bitfield, `?:`, `<` and `&&` values, with the body writing the value; dense (jump table) and sparse, in loops: out/p2.c, p7.c, p8.c, p12.c; same.
- 4: unsigned char/short/unsigned int cases with negative or wide labels, case ranges, long long cases: p2.c s1, s7, s9; p12.c d9; same (the known report did not show on these).
- 5: dense tables with a default in the middle, holes, -32768, 0xfffffffe and 0xffffffff: p7.c, p8.c; same.
- 6: cleanup attribute and VLAs with break, continue, goto, switch, statement expression: out/p4.c; same. Statement expressions holding if, switch, for, goto: out/p5.c; same.
- 9: `goto *tab[i]`, asm goto, label chains: out/p6.c, p10.c; same.
- Nested function with non-local `goto` to `__label__` (p11.c): o0 on my own wrong expected line; the tcc output is right, so not a bug. (Verifier: n1(2)+2 = 103, the mark was corrected from 3 to 103; p11.c now judges same and runs 914-933 except 916, and 1416-1437.)
- Statement attributes `[[fallthrough]]` and `__attribute__((fallthrough))` in switch (p10.c): the lines at 797-802 never ran, since decl() reads them.

**Open.**
Weak: no new bug and no known bug was hit; the open reports named in Checked by were not reproduced (not tried). p9.c was rejected by clang (nested function), so it proves nothing. Never ran in the 12 programs (lines named by the judge): the yasc-only paths (defer, errdefer, unsafe, error-union return 998-1002, 1489-1509), debug_modes/tcov, the -W check paths (dangling else 864-865, empty body, fallthrough placement), `return` in a void function 1023-1025, objsize hooks, and the switch of an error union (1217-1219). Condition 2 (the label turns code on) and 4 have no line in this function. Not tried: tcc -g, -fsanitize and -format, the tir round trip, float-abi hard.

## `vla_restore`

- hash: 45d50eb1fb
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Emits a VLA stack-pointer restore from frame slot `loc` via IR (`tcc_ir_gen_vla_sp_restore`) or legacy backend (`gen_vla_sp_restore`), doing nothing when `loc == 0`.

**Needs.**
1. Returns immediately when `loc == 0`.
2. Dispatches cleanly between IR mode (`tcc_state->ir != NULL`) and direct backend mode.

**Checked by.**
1. block.c:31 checks `if (!loc) return;`.
2. block.c:34-41 branch on `tcc_state->ir`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 6 lines of vla_restore ran; not: 40.

**Open.** Nothing.

## `vla_leave`

- hash: cf67d946c4
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Walks active scopes inward-out from `cur_scope` down to (excluding) `o` and restores SP from the outermost scope carrying a VLA (`locorig`).

**Needs.**
1. Loop stops at `c == o || !c` and tracks the outermost VLA-owning scope in `(o, cur_scope]`.
2. Only calls `vla_restore(v->vla.locorig)` when `v != NULL`.

**Checked by.**
1. block.c:47-51 assign `v = c` across `c = c->prev` up to `o`, restoring outermost `v->vla.locorig`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 8 of 8 lines of vla_leave ran.

**Open.** Nothing.

## `new_scope`

- hash: 7a0fcd6cd8
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Links a new lexical scope `o` onto `cur_scope`, zeroes per-scope VLA slots and `kind`, records symbol/label/IR positions, and increments `local_scope`.

**Needs.**
1. Clears `cur_scope->vla.{num,loc,locorig}` after `*o = *cur_scope` so parent VLA slots are not reused on scope exit.
2. Null-guards `tcc_state` / `tcc_state->ir` before reading frame/insn/var counters.

**Checked by.**
1. block.c:59-67 copy `*cur_scope` and reset `vla.num/loc/locorig`.
2. block.c:77-84 guard `tcc_state && tcc_state->ir`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 17 of 17 lines of new_scope ran.

**Open.** Nothing.

## `prev_scope`

- hash: b608d341cf
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Closes scope `o`: restores VLAs, runs scope cleanups and frees defers, notifies `-Wlifetime` scope end, pops labels/symbols/nested functions, records frame object liveness, and restores `cur_scope`.

**Needs.**
1. Restores VLAs before running cleanups and pops lifetime before popping `local_stack` symbols.
2. Skips `tcc_ir_frame_scope_block` for statement-expressions (`is_expr`) and inline expansions (`in_inline_expansion`), whose objects may outlive braces.

**Checked by.**
1. block.c:89-121 order `vla_leave(o->prev)` -> `block_cleanup`/`defer_free_entries` -> `tcc_ir_lt_scope_end` -> `label_pop` -> `pop_local_syms` -> `nested_*`.
2. block.c:130-131 guard `!is_expr && !tcc_state->in_inline_expansion`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 21 of 21 lines of prev_scope ran.

**Open.** Nothing.

## `block_declared_in_loop`

- hash: 5132e045ef
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Returns 1 iff `Sym *s` lies on `local_stack` above `lt_loop_lstk` (i.e. declared inside the innermost loop body).

**Needs.**
1. Stops walking at `p == NULL` or `p == lt_loop_lstk`.

**Checked by.**
1. block.c:146-149 terminate cleanly on `p && p != lt_loop_lstk`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.** Nothing.

## `leave_scope`

- hash: 04d8010174
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Runs scope cleanups down to `o->cl.s`, unwinds nested VLAs inside `o`, and ends `-Wlifetime` owned vars above `body_lstk` when jumping via `break`/`continue`/`goto`/`return`.

**Needs.**
1. Null-checks `o` and checks `body_lstk && tcc_state->ir && tcc_state->ir->lt_nb_vars` before `tcc_ir_lt_scope_end`.

**Checked by.**
1. block.c:155-160 check `if (!o) return;` and `body_lstk && ...`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 6 of 7 lines of leave_scope ran; not: 156.

**Open.** Nothing.

## `new_scope_s`

- hash: 5adf66b8e7
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Opens a lightweight tag-only scope for `if`/`while`/`switch` control headers by recording `local_stack` and incrementing `local_scope`.

**Needs.**
1. Must be paired with `prev_scope_s(&o)` before leaving the construct.

**Checked by.**
1. Callers in `block.c` (`TOK_IF`, `TOK_WHILE`, `TOK_SWITCH`) balance `new_scope_s`/`prev_scope_s`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 4 lines of new_scope_s ran.

**Open.** Nothing.

## `prev_scope_s`

- hash: aac1eec530
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Pops any symbols/tags pushed during a lightweight header scope (`sym_pop` to `o->lstk`) and decrements `local_scope`.

**Needs.**
1. Paired with `new_scope_s`.

**Checked by.**
1. block.c:173-174 pop back to `o->lstk` and decrement `local_scope`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 4 lines of prev_scope_s ran.

**Open.** Nothing.

## `lblock`

- hash: 00079cc3ad
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Compiles a loop or `switch` body `block(0)` with saved/restored break/continue chains and `-Wlifetime` loop/switch stack marks (`lt_loop_lstk`, `lt_switch_lstk`).

**Needs.**
1. Updates `loop_scope`, `csym`, and `lt_loop_lstk` when `csym != NULL`, else updates `lt_switch_lstk`, and always restores prior values afterwards.

**Checked by.**
1. block.c:182-202 save and restore `co->bsym`, `co->csym`, `loop_scope`, `lt_loop_lstk`, `lt_switch_lstk`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 18 of 18 lines of lblock ran.

**Open.** Nothing.

## `yasc_mark_unused_ok`

- hash: f4dad00c82
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Marks `SYM_UNUSED_OK` on local/parameter `s` and, when `s` is a parameter (`sym_scope(s) == 1`), on its matching prototype parameter in `f->type.ref`.

**Needs.**
1. Masks `& ~SYM_FIELD` when comparing parameter names in `f->type.ref`.

**Checked by.**
1. block.c:228-237 check `sym_scope(s) == 1 && f && f->type.ref` and compare `(p->v & ~SYM_FIELD) == s->v`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 8 of 8 lines of yasc_mark_unused_ok ran.

**Open.** Nothing.

## `yasc_unused_stmt`

- hash: b9d7760f77
- status: draft
- report: none
- by: Antigravity
- kind: reports

**Says.** Parses yasc `unused(a, b);` and marks listed local variables or parameters intentionally unused via `yasc_mark_unused_ok`, erroring on non-locals/functions/enums/typedefs.

**Needs.**
1. Rejects identifiers that are not scoped variables/parameters (`!s || !sym_scope(s) || IS_ENUM_VAL || VT_TYPEDEF || VT_FUNC`).

**Checked by.**
1. block.c:246-249 enforce full identifier validation before `yasc_mark_unused_ok`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 13 of 16 lines of yasc_unused_stmt ran; not: 245, 249, 254.

**Open.** Nothing.

## `yasc_unsafe_suppress_stmt`

- hash: 0775c27c61
- status: draft
- report: none
- by: Antigravity
- kind: reports

**Says.** Parses yasc `unsafe_suppress(leak, a, b);`, verifies `leak` selector and owned/`drop` variable kind, suppresses leak checking via `tcc_ir_lt_suppress_leak`, marks variables used, and logs a `-funsafe-report` note.

**Needs.**
1. Requires `'leak'` as first argument and `(type_yasc(&s->type) & (YASC_OWNED | YASC_DROP)) != 0` for each variable.
2. Suppresses leaks on active IR and marks `yasc_mark_unused_ok` so unused warnings do not fire.

**Checked by.**
1. block.c:272-285 validate `"leak"`, local var, and `YASC_OWNED | YASC_DROP`.
2. block.c:286-296 call `tcc_ir_lt_suppress_leak`, `yasc_mark_unused_ok`, and `tcc_unsafe_note`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 21 of 26 lines of yasc_unsafe_suppress_stmt ran; not: 273, 277, 281, 285, 292.

**Open.** Nothing.

## `check_fallthrough`

- hash: 95a9edba88
- status: draft
- report: none
- by: Antigravity
- kind: reports

**Says.** Emits `-Wimplicit-fallthrough` warning at `stmt_ft_line` with note at `line` when `ft_entry == FT_FALLS`, warnings are active, no fall-through comment marks `line`, and not already diagnosed.

**Needs.**
1. Suppresses when annotated by a fallthrough comment (`DIAG_KEY_FALLTHROUGH_COMMENT`) or already reported (`!tcc_diag_first`).

**Checked by.**
1. block.c:305-313 guard `FT_FALLS`, `fe_check_on`, comment marker, and `tcc_diag_first`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 3 of 9 lines of check_fallthrough ran; not: 308-313.

**Open.** Nothing.

## `check_fallthrough_placement`

- hash: bc607bbdd7
- status: draft
- report: none
- by: Antigravity
- kind: reports

**Says.** Warns when `fallthrough;` attribute precedes something other than `case`, `default`, `else`, or the closing `}` of the enclosing `switch` body.

**Needs.**
1. Exempts `}` at `compound_depth == cur_switch->body_depth` as well as `TOK_CASE`, `TOK_DEFAULT`, `TOK_ELSE`.

**Checked by.**
1. block.c:325-331 check switch context, token/depth exceptions, `fe_check_on(WARN_ON)`, and `tcc_diag_first`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 3 of 8 lines of check_fallthrough_placement ran; not: 327-331.

**Open.** Nothing.

## `check_switch_enum`

- hash: c6b0a57daf
- status: draft
- report: none
- by: Antigravity
- kind: reports

**Says.** For `switch` over an `enum` when `-Wswitch` is active, warns on single `case` values absent from the enum and (if no reachable `default`) on unhandled enumerators (deduplicating equal numeric values).

**Needs.**
1. Uses type-width conversion `value64(..., t)` consistently and compares signed vs unsigned ranges according to `t & VT_UNSIGNED`.
2. Skips missing-enumerator warnings when a reachable `default:` exists (`sw->def_sym && !sw->def_unreachable`).

**Checked by.**
1. block.c:352-375 handle `value64`, `VT_UNSIGNED` range comparisons, and duplicate-value check `e2 != e`.
2. block.c:361-362 return early on reachable `default:`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 26 of 33 lines of check_switch_enum ran; not: 344, 348, 353, 358-359, 362, 376.

**Open.** Nothing.

## `check_switch_tagged`

- hash: 394c8d5598
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Checks that a yasc `switch` on a tagged union's tag with no reachable `default` handles every tag value used by union members, reporting missing tag names/values once.

**Needs.**
1. Handles signed vs unsigned case ranges via `t & VT_UNSIGNED` and keeps formatted list bounded in `char missing[256]`.

**Checked by.**
1. block.c:393-404 format with `snprintf(..., sizeof missing - l, ...)` where `l = strlen(missing)` after guaranteed-terminated buffer.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 15 of 21 lines of check_switch_tagged ran; not: 399-403, 407-409.

**Open.** Nothing.

## `check_empty_body`

- hash: d962312057
- status: draft
- report: none
- by: Antigravity
- kind: reports

**Says.** Emits `-Wempty-body` warning once for an `if` or `else` whose immediate body is an empty `;` statement at `line`.

**Needs.**
1. Checks `fe_check_on(tcc_state->warn_empty_body)` and `tcc_diag_first(..., DIAG_KEY_EMPTY_BODY)`.

**Checked by.**
1. block.c:415-417 guard both checks before warning.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.** Nothing.

## `check_cond_assign`

- hash: 4c27d37dd6
- status: draft
- report: none
- by: Antigravity
- kind: reports

**Says.** Emits `-Wparentheses` warning once when the condition just parsed was an unparenthesized assignment (`expr_eq_assigned != 0`).

**Needs.**
1. Guards `expr_eq_assigned`, `fe_check_on(tcc_state->warn_parentheses)`, and `tcc_diag_first`.

**Checked by.**
1. block.c:424-427 enforce all three guards.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 3 of 5 lines of check_cond_assign ran; not: 425-427.

**Open.** Nothing.

## `yasc_sel_return_cast`

- hash: dc6afca17b
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** For functions returning a pointer with a `YASC_PARAM_SEL` (`? borrows(p) :`) parameter, classifies `vtop` (null / parameter borrow / owned / static other) and casts borrow/other returns to the corresponding `YASC_VIEW` borrow set.

**Needs.**
1. Only runs in yasc mode outside C headers and inline expansion, for `VT_PTR` return types with selector parameter index `< YASC_BORROWS_MAX_PARAMS`.
2. Wraps `gen_assign_cast` in `yasc_returning = 1`/`0` after computing `kind`.

**Checked by.**
1. block.c:602-616 check `yasc`, `!pp_in_c()`, `!in_inline_expansion`, `VT_PTR`, `YASC_PARAM_SEL`, `k < YASC_BORROWS_MAX_PARAMS`, and `body` parameter lookup.
2. block.c:628-639 skip cast for null/owned and cast with `yasc_returning = 1` for borrow/other.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 30 of 35 lines of yasc_sel_return_cast ran; not: 612, 616, 619, 623, 629.

**Open.** Nothing.

## `return_falls_into_cleanups`

- hash: 8ca324d98f
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Returns 1 iff active scope cleanups exist (`cur_scope->cl.s != root_scope->cl.s`) and the last emitted IR instruction is not `TCCIR_OP_RETURNVALUE`.

**Needs.**
1. Must guard `!ir || !cur_scope->cl.s || cur_scope->cl.s == root_scope->cl.s` and `ir->next_instruction_index > 0`.

**Checked by.**
1. block.c:647-650 guard all pointers and bounds before indexing `compact_instructions[next - 1]`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 6 lines of return_falls_into_cleanups ran; not: 649-650.

**Open.** Nothing.

## `gen_return_jump`

- hash: 9091852c3a
- status: draft
- report: none
- by: Antigravity
- kind: rewrites

**Says.** Notifies `-Wlifetime` of a return (outside inline expansion) and emits a `TCCIR_OP_JUMP` chained onto `rsym`.

**Needs.**
1. Only calls `tcc_ir_lt_return` when `lt_nb_vars && !in_inline_expansion` and resets `gen_return_line` afterwards.

**Checked by.**
1. block.c:658-665 check guards, reset `gen_return_line = 0`, and chain `rsym`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 10 of 10 lines of gen_return_jump ran.

**Open.** Nothing.

## `block_jump`

- hash: 4b54e90f8a
- status: draft
- report: none
- by: Antigravity
- kind: rewrites

**Says.** Emits an unconditional `TCCIR_OP_JUMP` to chain head `target` (`-1` for sentinel) and returns its IR instruction index.

**Needs.**
1. Marks `dest` as `VT_CONST` with `vr = -1` and `c.i = target` so IR encodes target in `u.imm32`.

**Checked by.**
1. block.c:676-681 initialize `SValue` cleanly and return `tcc_ir_put` index.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 6 of 6 lines of block_jump ran.

**Open.** Nothing.

## `block_stmt_attributes`

- hash: f9608bb8b6
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Pushes back token `t`, parses any GNU `__attribute__` or C23 `[[...]]` attributes at statement start, sets `attr_fallthrough_seen`, and returns 1 if a statement follows (i.e. `tok != ';'`).

**Needs.**
1. Stops `[[` parsing loop when `parse_c23_attribute` returns 0.

**Checked by.**
1. block.c:690-703 unget `t`, clear `attr_fallthrough_seen`, loop safely, and return `tok != ';'`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.** Nothing.

## `block_label_attributes`

- hash: 91701c2294
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Parses optional `__attribute__` after a label colon and returns whether `unused` was present.

**Needs.**
1. Zero-initializes temporary `AttributeDef` before `parse_attribute`.

**Checked by.**
1. block.c:709-712 zero `ad_tmp` and return `ad_tmp.attr_unused`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 4 lines of block_label_attributes ran.

**Open.** Nothing.

## `block_switch_value_copy`

- hash: 5907b125f4
- status: draft
- report: none
- by: Antigravity
- kind: rewrites

**Says.** Copies the `vtop` switch expression into a fresh typed temporary IR vreg and updates `vtop` to reference that temp.

**Needs.**
1. Copies `vtop->type` onto `dest` so 64-bit `VT_LLONG` switch values allocate 8-byte spill slots.

**Checked by.**
1. block.c:719-726 allocate temp vreg, preserve `dest.type = vtop->type`, emit `TCCIR_OP_ASSIGN`, and clear `vtop->r`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 8 of 8 lines of block_switch_value_copy ran.

**Open.** Nothing.

## `block_nonlocal_goto`

- hash: 28d0b93067
- status: draft
- report: none
- by: Antigravity
- kind: rewrites

**Says.** Emits `TCCIR_OP_NL_LONGJMP` taking a frame-offset `VT_LOCAL` (`vr = -1`) `SValue` representing the parent function's nested-goto capture buffer at `buf_off`.

**Needs.**
1. Must keep `vr = -1` and `!VT_LVAL` so lowering forms a chain-relative address (`MACH_OP_CHAIN_REL` without deref).

**Checked by.**
1. block.c:736-745 set `buf_sv.r = VT_LOCAL`, `c.i = buf_off`, `vr = -1`, and emit `TCCIR_OP_NL_LONGJMP`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 9 of 9 lines of block_nonlocal_goto ran.

**Open.** Nothing.

## `block_recover_get`

- hash: b41d4b2667
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Snapshots current loop/switch stack markers and compound brace depth for parser error recovery.

**Needs.**
1. Writes `*lt_loop`, `*lt_switch`, `*depth` from module globals.

**Checked by.**
1. block.c:1645-1647 copy `lt_loop_lstk`, `lt_switch_lstk`, `compound_depth`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 5 lines of block_recover_get ran.

**Open.** Nothing.

## `block_recover_set`

- hash: 16759ab9c2
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Restores saved loop/switch stack markers and brace depth after parser error recovery and resets fallthrough/dangling-else statement state.

**Needs.**
1. Resets `stmt_dangling`, `stmt_diverges`, `stmt_ft = FT_LABEL`, `stmt_ft_line`, `attr_fallthrough_seen` alongside restoring markers.

**Checked by.**
1. block.c:1652-1659 restore and reset all statement state fields.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.** Nothing.
