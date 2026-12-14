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
