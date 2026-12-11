# source/frontend/gen/decl/declarator.c

## `post_type`

- hash: 990d3e7bb9
- status: draft
- report: vla-bound-evaluated-in-unevaluated-operand.md, vla-param-bound-binds-later-parameter.md, vla-param-bound-side-effect-dropped-when-folded.md, vla-pointer-param-bound-never-evaluated.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: reports

**Says.**  Parses a `(...)` or `[...]` declarator suffix, rewrites `type` into the function or array/VLA type (emitting or saving the bound's code), and returns 0 if the `(` opened a nested declarator.

**Needs.**
1. Every variably modified parameter dimension, at any depth and declarator shape, is saved where function entry finds it.
2. A VLA bound is evaluated only where C evaluates it (not in dead ?: / && arms, the unchosen builtin arm, sizeof(sizeof), _Alignof).
3. A saved parameter bound resolves names in the scope where it was written, not with later parameters in scope.
4. A parameter bound with side effects is evaluated even if its value folds to a constant.
5. The bounds of a function pointer parameter's own list are never evaluated at entry.
6. A local VLA's size is captured once, at its declaration; later changes of the bound variable do not move it.
7. An array's element type is complete and not a function.
8. A constant array size is a non-negative integer.
9. Names, tags and enumerators declared in a parameter list end at `)` in a declaration, but stay visible through the body in a definition.

**Checked by.**
1. 698 / 713, wrong for `(*q)[n]`: TYPE_NEST is not set there, so the pointee's bound is filed as an outermost dimension (FAILS, e1.c)
2. NOTHING: 618 sets nocode_wanted = 0 unconditionally (FAILS)
3. NOTHING: 555-557 save raw tokens, 700 and 715-723 keep them for replay at entry (FAILS)
4. NOTHING: 622-627 take a folded result as constant, so t1 gets no VT_VLA from this bound; with a non-VLA element 698 and 713 are false and 725-726 free the tokens (FAILS)
5. function.c: func_vla_arg matches only Syms of the function's own parameters; post_type still saves the inner list's bound (713-723)
6. 664-675
7. 642-648
8. 625, negative only; the integer-type test at 630 covers non-constants only
9. 435 pops at `)` for declarations and definitions alike; NOTHING restores tags or enumerators for the body (FAILS)

**Tried.**  All paths are under out/. "o0" means tcc -O0 differs from all hosts, so none of these is a judge "hit".
- 1: e1.c `int (*q)[n]`, sizeof *q: host 12, tcc -2130706440 (o0). e2.c with n++: n is not incremented either (o0). e3.c (o0).
- 1: e4.c `int q[][n++]`: same.
- 2: b3.c g `0 ? sizeof(int[n++]) + n : n`: host 4, tcc 5 (o0). d1.c __builtin_choose_expr: 501 / 601 (o0). d2.c sizeof(sizeof(int[i++])), _Alignof: 501 / 701 (o0). a1.c: 502 / 702 (o0). c1.c _Generic: same.
- 3: a2.c `int n; f(int a[][n], int n)`: host 810, tcc garbage (o0). c3.c `[k + N]` with enum N and a later parameter N: 1207 / 3207 (o0).
- 4: a3.c `a[(i++, 3)]`: 61 / 51 (o0). c2.c `a[0 * i++ + 3]`: 61 / 51 (o0).
- 5: f1.c function pointer and function-typed parameters with `[n++]`: same. b1.c g output also matched.
- 6: f2.c bounds changed after the declaration: same.
- 7: not run; a violation is an invalid program, which the judge cannot compare.
- 8: f4.c valid constant sizes of several types: same. Invalid sizes not run.
- 9: g2.c `f(enum { K = 9 } e)` using K in the body: tcc "'K' undeclared". f5.c, with an outer K: "redefinition of enumerator". g1.c, tag with an outer tag: "already defined". f3.c: "'K' undeclared". All are rejections (judge "error"), no wrong output seen. f6.c prototype names ending at `)`: same.
- other: a4.c `static int (*p)[n]`: same. b2.c: rejected, then unclean (hosts disagree), proves nothing.

**Open.**
- 9 rejects valid programs; it is not a miscompile, so no report.
- Each o0 program is a front-end bug at every level (confirmed -O0 and -O1, reproducers also -O2/-Os), reported in the pack:
  - a1.c, b1.c (f), b3.c (g), d1.c, d2.c: vla-bound-evaluated-in-unevaluated-operand.md (failure 2).
  - a2.c, c3.c: vla-param-bound-binds-later-parameter.md (failure 3).
  - a3.c, c2.c: vla-param-bound-side-effect-dropped-when-folded.md (failure 4).
  - e1.c, e2.c, e3.c, d3.c (g): vla-pointer-param-bound-never-evaluated.md (failure 1).
  The out/draft-*.md write-ups are superseded by these.
- Causes are from reading the code; no patched build confirmed them. For failure 1 the -O0 disassembly of e1.c g shows the size slot loaded but never stored.
- Not attacked: yasc paths (qualifiers in [ ], `[:0]`, deferred bounds, defaults, parameter access), struct-in-parameter VLA members (586-603), struct_has_vla_member (654), K&R definitions.

## `type_decl`

- hash: ed9d26c1a6
- status: draft
- report: paren-declarator-array-suffix-wraps-inner-array.md, vla-pointer-parameter-row-size-never-computed.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: reports

**Says.**  Parses one declarator, rewrites `*type` in place into the declared type, sets `*v` to the name, and returns
the innermost pointed-to type (where a caller's suffix goes).

**Needs.**
1. A suffix after `( declarator )` goes inside every derivation of the inner declarator, pointers AND arrays/functions.
2. `post_type` gets TYPE_PARAM (array decays, outer VLA size not kept) only for the parameter's outermost derivation.
3. The pointer whose target is rewritten later is a private Sym, not a shared interned node.
4. Each `*`'s qualifiers land on that pointer only.
5. Everything C allows between two `*` (qualifiers and attributes in any order) is consumed.
6. Storage bits are removed during construction and restored on the outermost type only.
7. yasc words are keywords only in yasc code; regular C keeps them as names.
8. yasc per-pointer facts (borrows, takes, dealloc, view default) go to the intended pointer; none is dropped silently.

**Checked by.**
1. NOTHING for an inner declarator without `*`: 1807 gets back `type` itself as `post`, so the outer suffix wraps the inner
   array. BROKEN, see Open A. With `*`: 1726-1729, 1784.
2. NOTHING: 1862 strips DIRECT/ABSTRACT/NESTDECL, keeps TYPE_PARAM even when `post != type`. BROKEN, see Open B.
3. 1726-1729.
4. 1494, 1770.
5. NOTHING for attributes: 1623 `break` leaves the loop's qualifier reading. BROKEN, see Open C.
6. 1466-1467, 1862, 1937.
7. 1502, 1516, 1523, 1560 (`tcc_state->yasc`), 1497, 1533, 1542, 1550 (`star_yasc && !star_c`).
8. 1491-1492, 1525-1526, 1588-1589, 1894-1900, 1926-1928. A repeated `takes(a) takes(b)` (1508-1510) or
   `owned(f) owned(g)` (1577): NOTHING, the last one wins (read only, not run).

**Tried.**
- 3: `int (**)[3]`, `(* const * volatile)`, two block-scope externs of a function returning `int (*)[3]`: same (c.c).
- 4, 6: restrict/volatile/_Atomic pointers, parenthesised function names and typedef, static inline: same (d.c).
- 2 controls: local `int (*m)[n]`, `int (*(m))[n]`, parameters `int v[][n]`, `int v[2][n]`: same (i, j, n, o.c).
- 8: nothing run; the judge needs host compilers, which cannot build yasc.
- 1: out/a.c o0, out/g.c error (A). 2: out/l.c, m.c, h.c o0, and out/e.c, f.c o0 (they fault in `par2` first) (B). 5: out/b.c error (C).

**Open.**
Three defects, all visible at -O0 already. A and B have reports in this pack (verification 2026-12-07, confirmed at every
level): A = paren-declarator-array-suffix-wraps-inner-array.md, B = vla-pointer-parameter-row-size-never-computed.md.
C (a compile error of a valid program) has no report.

- A. `int (a[2])[3];` is built as `int a[3][2]` (host prints `2 3`, tcc `3 2`): out/a.c, verdict o0. Also
  `int *(b[2])[3]`, `int (*(c[2])[3])`. Via a `#define NAME(x) (x)` wrapper a valid initializer is rejected with
  "too many initializers": out/g.c. Missing condition: an inner declarator that derived an array or function without
  a `*` must hand back its innermost element type as the place for the outer suffix. Fix M.
- B. Parameter `int (*v)[n]`: the row size is never computed at function entry; `sizeof *v` and `v[1]` read an
  unwritten stack slot (`ldr r2, [sp, #4]` with no store) and the program fails at run time: out/l.c (host `16`),
  out/m.c, out/h.c, verdict o0. Missing condition: TYPE_PARAM goes to `post_type` at 1862 only when `post == type`.
  Likely fix: clear TYPE_PARAM there when `post != type` (check `[static]`/qualifier handling and the inner-VLA branch
  in `post_type`, which also needs `func_param_decl_depth`). Fix S. The fix was not tried.
- C. `int * __attribute__((unused)) const p = &x;` is rejected ("';' expected"): out/b.c. `const` is taken as the
  name. Missing condition: after `parse_attribute` at 1622 go on reading qualifiers. Fix S.

Weak: lines 1497-1720 (yasc words and view defaults), 1764-1768, 1870-1935 did not run in any judged program;
they were read, not attacked.

## `convert_parameter_type`

- hash: 918d2ce96c
- status: draft
- report: chk-builtin-fixed-args-not-converted-to-parameter-types.md, chk-builtin-variadic-args-no-default-promotion.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Turns a parameter/argument type into what is passed: drops const/volatile, array/VLA into a pointer (yasc: carries the brackets' owned/view/restrict note), function into function pointer.
**Needs.**
1. qualifiers cleared only at top level (pointee keeps them).
2. a decayed array's pointer Sym is not the shared array Sym (yasc: new pointer node, VLA keeps its own).
3. promotions (float, bitfield) are not done here; callers must.
**Checked by.**  1: line 34. 2: line 52 (sym_pointer_node_q); VLA lines 47-49 write to the array's own Sym. 3: NOTHING here (callers in builtin/chk.c; known reports).
**Tried.**  modf with `const volatile double` and array-decayed pointer argument (out/g2.c): same at all levels; yasc branch lines 41-52 not reached (g2 is plain C); the yasc array branch is only reached through function declarators, not tried further.
**Open.**  yasc branch with `[restrict]` on a VLA parameter.

## `parse_asm_str`

- hash: 831a693d69
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: skips '(' and returns the concatenated string literal.
**Needs.**  none beyond the types.
**Checked by.**  skip / parse_mult_str.
**Tried.**  (verifier, claude-opus-5-5) out/d_asm.c: `__asm__("label")` on a declaration and an extern alias: same (3 of 3 lines).

## `asm_label_instr`

- hash: 76ba3c3d15
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: parses `asm("name")` after a declarator and returns the token of the name.
**Needs.**  none beyond the types.
**Checked by.**  skip checks ')' ; astr points to initstr which tok_alloc_const copies before reuse.
**Tried.**  (verifier, claude-opus-5-5) out/d_asm.c: same (6 of 6 lines).

## `decl_param_names`

- hash: 99dbdefc24
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Gets or sets (nb_param_names, param_names_base), freeing the stack when set to empty.
**Needs.**
1. a set with nb 0 happens only when no outer user of param_names remains.
**Checked by.**  1: callers (recover.c saves and restores around error recovery); base is not reset on free, but is restored with the pair.
**Tried.**  nothing beyond one run of the function by g2.
**Open.**  stale param_names_base after free when nb is 0 and base is nonzero (not reached).

## `yasc_readonly_gone`

- hash: ed90e36b00
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Trivial: emits a fixed error.
**Needs.**  none beyond the types.
**Checked by.**  caller guard at line 495.
**Tried.**  (verifier, claude-opus-5-5) out/d_diag.c: `int f1(int a[readonly 4]);` gives the error: same.

## `yasc_maybe_gone`

- hash: 668c1dae4f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Trivial: emits a fixed error with WHERE in it.
**Needs.**  none beyond the types.
**Checked by.**  caller guard at line 497.
**Tried.**  (verifier, claude-opus-5-5) out/d_diag.c: `int f2(int a[maybe 4]);` gives the error: same.

## `param_list_has`

- hash: cc52cd89ee
- status: draft
- report: yasc-param-bound-constant-rejected-undeclared.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if V is a parameter name already declared in the current list.
**Needs.**
1. "no" must not mean "the name is nothing seen so far" for a caller that then defers it: a name that is an enumerator or global is not "declared later".
**Checked by.**  1: NOTHING (the caller at line 564 does not look the name up).
**Tried.**  out/g3.c, g5.c, g6.c: a global or an enum constant as the lone bound is rejected with "'N' undeclared" at every level: new bug (yasc-param-bound-constant-rejected-undeclared.md). (verifier) out/d_bound.c: `int sum(int n, int a[n])` and the later-parameter `int sum2(int a[k], int k)`, stated output, every level: same (5 of 5 lines).

## `single_ident_tokens`

- hash: ef0bbd16c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The identifier token if the saved string is exactly one identifier (line markers aside), else 0.
**Needs.**
1. a first token with a value word (number, string) is not mistaken for an identifier.
2. an identifier followed by anything but end gives 0.
**Checked by.**  1: line 154 returns at the first token below TOK_UIDENT. 2: line 154 `|| v`.
**Tried.**  g2 ran it on non-identifier bounds; `a[N+0]` returns 0 correctly.
**Open.**  a typedef/enum name is also a lone identifier (see param_list_has).

## `param_bounds_apply`

- hash: 7902500b8a
- status: draft
- report: yasc-param-bound-constant-rejected-undeclared.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Resolves each noted bound name against the parameter list and records fortify access attributes.
**Needs.**
1. a deferred name resolves to a later parameter, else it is a global/enumerator and is accepted.
2. bound is an integer parameter, not the parameter itself.
3. indices fit the byte slots.
**Checked by.**  1: line 178 errors for any unresolved deferred name: NOTHING for the global case (new bug). 2: line 182. 3: line 184.
**Tried.**  g1/g3/g5/g6 (rejected, the bug above). (verifier) out/d_bound.c ran it for an earlier and a later parameter bound: same (12 of 16 lines; 178-180 run only on the failing programs, 183 not reached).

## `yasc_plain_spell`

- hash: 4bb8856e0c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: writes the type "pointer to TARGET" into BUF (copy, no shared Sym write).
**Needs.**  none beyond the types.
**Checked by.**  mk_pointer on a local copy.
**Tried.**  (verifier, claude-opus-5-5) out/d_diag.c: plain `char *` in sizeof, a plain result pointer and `int (*pa)[4]`: the errors name the types right: same.

## `yasc_plain_error`

- hash: 12414d2c2c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Diagnostic: reports (or holds for the body) a plain pointer; returns 1 when a local's pointer waits.
**Needs.**  none beyond the types (diagnostic only; no code rewrite).
**Checked by.**  the held cases are decided in plain_param.c.
**Tried.**  (verifier, claude-opus-5-5) out/d_diag.c: the `(type)` path (sizeof(char *)), the function-result path (`char *g4(void);`, with its note) and the nested-declarator path: same (18 of 20 lines).

## `yasc_paren_type_begin`

- hash: 044fe5e619
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: nests a `(type)` and returns the mark.
**Needs.**  none beyond the types.
**Checked by.**  pairs with yasc_paren_type_end in unary.c.
**Tried.**  (verifier, claude-opus-5-5) out/d_diag.c: `sizeof(char *)`: same.

## `yasc_paren_type_end`

- hash: 64bcef204e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Closes a `(type)`: reports the held plain pointers unless a compound literal.
**Needs.**
1. only entries below YASC_PAREN_MAX are read (bounded at line 832).
**Checked by.**  1: line 832. The `nb` count above MAX is not clamped on assignment elsewhere (not seen here).
**Tried.**  (verifier, claude-opus-5-5) out/d_diag.c: `sizeof(char *)` (not a compound literal) reports the plain pointer: same.

## `yasc_plain_reset`

- hash: 1c5bb57dde
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: clears the waiting-pointer counters after an error.
**Needs.**  none beyond the types.
**Checked by.**  recover.c.
**Tried.**  (verifier, claude-opus-5-5) out/d_diag.c: error recovery after each error ran it: same.

## `yasc_plain_check`

- hash: a2a6647c44
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reports every waiting pointer from FROM on whose target is not a function.
**Needs.**
1. `from <= nb` and nb within YASC_PLAIN_MAX.
**Checked by.**  1: NOTHING here (the producer is outside this group).
**Tried.**  (verifier, claude-opus-5-5) out/d_diag.c: `int (*pa)[4];` (a plain pointer in a nested declarator, checked once the suffix is on): reported: same (7 of 7 lines).

## `yasc_gborrow_of`

- hash: 84e3f7b53f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear lookup of the borrows record of global Sym S, or NULL.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a (trivial)

**Open.**  nothing

## `yasc_gborrow_is_owner`

- hash: d8ecfab827
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if S is an owner in some global's borrows record.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  out/b1.c (global `ztrans` borrows(zfile), read in peek): runs under -Wlifetime, judge `same`.

**Open.**  nothing

## `yasc_gborrow_clear_pending`

- hash: 225fde5db5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Empties the pending owner list.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a (trivial)

**Open.**  nothing

## `yasc_gborrows_free`

- hash: 9f3ce79849
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the borrows table and resets the pending list at unit end.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a (trivial)

**Open.**  nothing

## `yasc_gborrow_names`

- hash: 2fbf71970a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Resolves borrows(NAMES) of a global into the pending owner list, erroring on a name that is not an earlier static owned-pointer object.

**Needs.**  1. nb <= 4 (pending array).
2. each name is a declared non-typedef non-function object.
3. it has static storage.
4. it is an owned pointer.

**Checked by.**  1. line 903 (before the writes).
2. lines 910-911.
3. lines 913-914.
4. lines 915-916.

**Tried.**  out/b1.c: a valid borrows(zfile) global is accepted (judge `same`). A name of a local static of an enclosing function that went out of scope: sym_find does not find it, error is right.

**Open.**  Duplicate names are accepted (harmless, same owner twice).

## `yasc_gborrow_bind`

- hash: 95db4f73fc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Binds the pending owners to SELF's Sym, creating, keeping or rejecting a record.

**Needs.**  1. pending list is the one of this declarator (cleared by decl.c before type_decl).
2. pending owners without a self Sym are an error.
3. a redeclaration with different owners is an error; the same ones is a no-op.
4. table growth is sized for n <= 4.

**Checked by.**  1. decl.c: yasc_gborrow_clear_pending (2524) and yasc_gborrow_names.
2. 929-931.
3. 932-935; a redeclaration written without borrows after one with borrows is also an error (had && !n) - stricter, not unsound.
4. yasc_gborrow_names line 903.

**Tried.**  Not run: redeclaration without borrows, judged on reading only.

**Open.**  Whether `extern T *p;` re-declaring a borrowing global should be accepted.

## `yasc_parse_borrows`

- hash: 9cc5a075ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Parses `borrows(a, b, static)` after a '*', filling token names and returning the static bit.

**Needs.**  1. at most 27 names.
2. only identifiers or `static` appear.
3. a closing ')' follows.

**Checked by.**  1. 957-958.
2. 953-962.
3. 968 skip(')').

**Tried.**  none

**Open.**  Trailing comma / empty list: line 962 expect() errors on ')' as first token; fine.

## `yasc_result_sources`

- hash: f9f1aad9fc
- status: draft
- report: yasc-borrows-source-past-27th-param-dropped.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Writes the borrows(...) code (named parameter bits, STATIC, FRAME, or elision over view/slice parameters) into the pointer node of a view result.

**Needs.**  1. each named parameter exists (or is `frame`)
2. a named source is a pointer, slice or handle
3. a named source is not owned
4. the source index fits the mask (k < YASC_BORROWS_MAX)
5. elision with no source is an error
6. elision treats a slice parameter as a source

**Checked by.**  1. 985-995
2. 998-999
3. 1000-1001
4. NOTHING (1002-1003 silently drop; open report)
5. 1016-1017
6. 1011-1012

**Tried.**  4 is the open report, not re-run. out/c2.c (Opus verification): `const char *borrows(s) skip2(int n, const char *s)` and the slice elision `const char *view last([]const char s)` ran 22 of 28 lines (not the error lines 991-992, 995, 999-1001, 1017): same.

**Open.**  nothing beyond the report

## `yasc_const_deep`

- hash: 81055e10ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Makes the type and every pointed-to level const, stopping at functions.

**Needs.**  1. functions are left alone.
2. the rebuilt pointer node keeps yasc bits, restrict and borrows code.

**Checked by.**  1. 1027, 1029.
2. 1034-1035 passes t->ref->yasc, restrict from ymod, vreg.

**Tried.**  Not run: deep pointer chains with other node flags (e.g. YASC_VIEW with out); only read.

**Open.**  ymod bits other than restrict are not copied; not examined for a user.

## `yasc_param_is_in`

- hash: d7298e7618
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a read-only view pointer parameter (not owned, unchecked, out, drop, inout, nor to a function).

**Needs.**  1. same notion of view as yasc_param_access / yasc_result_access.

**Checked by.**  1. the predicate is shared by its two callers; yasc_result_access has its own copy of the test without the adq part.

**Tried.**  none

**Open.**  The two copies could drift.

## `yasc_redundant_const`

- hash: b53ef71c09
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns (-Wredundant-const) about `const` written on a level of an in parameter, with fix-its.

**Needs.**  1. only diagnostic; no code depends on it.
2. level walk and bit index match what the declaration wrote.
3. found[] has room (nb <= STARS).

**Checked by.**  1. warning only.
2. 1064-1074: bails when the walk does not reach i < 0.
3. 1060 pc->nb > YASC_PC_STARS.

**Tried.**  none (diagnostic only)

**Open.**  Fix-it columns not exercised.

## `yasc_result_access`

- hash: 0d8724e0f1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Makes a function's view result read-only on all levels unless `inout`, and rejects `inout` on non-views.

**Needs.**  1. skipped for function pointer parameters.
2. borrows(frame) alone stays writable.
3. rebuilt node keeps yasc bits and borrows code.

**Checked by.**  1. 1106.
2. 1114.
3. 1119 passes q, vreg (restrict bit from ymod is not passed here, unlike yasc_const_deep's inner levels).

**Tried.**  Ran under the judge programs only on the common path.

**Open.**  Whether q drops a restrict flag on the result pointer; not tested.

## `yasc_type_owns`

- hash: c80807026e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if the type owns an owned pointer or handle by value, through structs and arrays.

**Needs.**  1. recursion depth bound does not hide a real owner.
2. incomplete struct owns nothing.

**Checked by.**  1. 1127: depth > 16 returns 0 (a false 'owns nothing' for owners nested more than 16 levels; only yields an error message for drop).
2. 1133.

**Tried.**  out/b1.c: `drop struct box *` (owned member) and `drop struct outer *` (owner inside an array of structs) are accepted (judge `same`).

**Open.**  Depth cutoff would turn a valid `drop` into an error only for >16 nesting; not tried.

## `yasc_drop_target_check`

- hash: 293c0434ed
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Errors on `drop T *p` (not owned) when *p owns nothing the type shows.

**Needs.**  1. only applies to drop on a plain pointer.
2. yasc_type_owns is right.

**Checked by.**  1. 1148-1150.
2. see yasc_type_owns.

**Tried.**  none

**Open.**  Message formatting with buf[256] and type_to_str: bounded by size argument.

## `yasc_param_access`

- hash: 34861a95af
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Rejects in/inout on a non-view and rewrites an in parameter's target to deep const.

**Needs.**  1. in/inout only on views.
2. the rewrite happens only for in views.

**Checked by.**  1. 1183-1185.
2. 1186 via yasc_param_is_in.

**Tried.**  none

**Open.**  Restrict flag on the outer node is passed as q only; same question as yasc_result_access.

## `yasc_tb_pending_free`

- hash: 47e9618eac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the pending out-parameter borrows table and zeroes its counters.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `yasc_node_with_borrows`

- hash: 73c301c11d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rebuilds pointer node REF with borrows code CODE, keeping its qualifiers and restrict.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing (trivial) out/c1.c (Opus verification) ran it (out-parameter target borrows): same.

**Open.**  nothing

## `yasc_set_target_borrows`

- hash: e99d3b7cf8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Gives the pointer targeted by parameter type PT (pointer to pointer) the borrows code, rebuilding both nodes.

**Needs.**  1. PT->ref exists and is a pointer-to-pointer node
2. the outer node keeps its qualifiers, restrict and vreg (pending index)

**Checked by.**  1. declarator.c: yasc_param_target_sources 1237-1239 (only caller)
2. 1224-1225 copies yasc, restrict and vreg

**Tried.**  Sonnet's programs did not reach it; reading only. out/c1.c (Opus verification): `out const char *borrows(s) *res` ran all 6 lines: same.

**Open.**  nothing

## `yasc_param_target_sources`

- hash: 205c3f3a68
- status: draft
- report: yasc-borrows-source-past-27th-param-dropped.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Turns the pending names on out-parameter targets (`T *borrows(a) *p`) into parameter-position bits.

**Needs.**  1. the named parameter exists
2. it is not the out parameter itself
3. it is a pointer, slice or handle
4. it is not owned
5. the index fits YASC_BORROWS_MAX
6. yasc_tb_open reaches 0 only after every pending entry is consumed

**Checked by.**  1. 1252-1253
2. 1254-1255
3. 1256-1257
4. 1258-1259
5. NOTHING (1260-1261, same as the open report)
6. 1264-1265

**Tried.**  Sonnet's programs did not reach it; 5 is the open report. out/c1.c (Opus verification) ran 24 of 30 lines (not the error branches 1251-1259): same.

**Open.**  Whether an early tcc_error leaves yasc_tb_open stale for the next declaration; not examined.

## `yasc_struct_result`

- hash: 3993003193
- status: draft
- report: yasc-borrows-source-past-27th-param-dropped.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Computes the borrows code of a borrowing struct result (explicit borrows(...) or elision over view parameters) and binds it to the function name.

**Needs.**  1. named parameter exists
2. named source is not owned
3. named source is a pointer, slice or handle
4. index fits YASC_BORROWS_MAX
5. elision counts the same sources as yasc_result_sources (view pointers and slices)

**Checked by.**  1. 1284-1286
2. 1287-1289
3. NOTHING
4. NOTHING (report)
5. NOTHING (1297 tests only YASC_VIEW; yasc_result_sources 1011-1012 also takes slices)

**Tried.**  out/b2.c: `struct tok borrows(n) mk(int n, ...)` is accepted (3: a missing diagnostic, output unchanged, verdict same). out/a1.c: `struct tok mk([]const char s)` is rejected with "a 'struct tok' result borrows: write borrows(static), or take a view parameter" although a view-pointer result with a slice parameter is accepted (5: a false error, not a miscompile). b1.c, explicit borrows(s) on the slice, works. out/a2.c (`borrows(n)` after the parameter list) is a syntax error (";" expected), a placement yasc does not have: not a bug.

**Open.**  3 and 5 are inconsistencies with yasc_result_sources; no wrong code found, so no NAME.md.

## `yasc_result_takes`

- hash: ca34d6c4e0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Validates takes(NAME[, ok: ...]) on a function result and marks the named owned parameter as taken (and its ok-status kind).

**Needs.**  1. with ok: the result is a signed plain int
2. without ok: the result is owned or an error union
3. the parameter exists
4. it is owned and not drop

**Checked by.**  1. 1313-1315
2. 1317-1322
3. 1326-1327
4. 1328-1330

**Tried.**  Sonnet: not exercised (read only). out/c1.c (Opus verification): the prototype `void *?@(owned(free), takes(v)) grow(void *?owned v, size_t n)` ran the accepting path (10 of 18 lines): same.

**Open.**  the error branches (1314-1315, 1319-1322, 1327-1329) and the ok: form not run.

## `yasc_result_select`

- hash: e422a51429
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Validates `p ? borrows(p) : ...` on a result and marks parameter P as the selector (YASC_PARAM_SEL).

**Needs.**  1. result is a pointer, owned or borrows(static)
2. P exists
3. P is a pointer, not owned/unchecked
4. P is maybe-null

**Checked by.**  1. 1345-1347
2. 1350-1351
3. 1352-1353
4. 1354-1356

**Tried.**  Sonnet: not exercised (read only). out/c1.c (Opus verification): the prototype `char *?@(buf ? borrows(buf) : owned(free)) fill(?out char buf[?size], size_t size)` ran the accepting path (11 of 15 lines): same.

**Open.**  the error branches (1347, 1351-1355) not run.

## `yasc_sel_cond`

- hash: 1507c64c24
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Parses `NAME ? borrows(NAME) :` at a result star, returning 1 and setting *takes, or ungets NAME and returns 0.

**Needs.**  1. not combined with takes
2. the borrows name equals the selector name
3. tokens are restored when there is no '?'

**Checked by.**  1. 1374-1375
2. 1381-1383
3. 1371

**Tried.**  out/b1.c, b2.c ran the no-`?` path (6 of 22 lines; a1.c does not compile). out/c1.c (Opus verification) ran the `?` path (18 of 22 lines, not the error lines): same.

**Open.**  the error lines 1375, 1378, 1382, 1387 not run.

## `yasc_param_name_ends`

- hash: bd2d7adeb7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Peeks one token past the name at `tok` (next, unget_tok) and returns whether it is the end of a parameter declarator (`,` `)` `=` or attribute).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `yasc_member_name_ends`

- hash: 97b14f3237
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Peeks one token past the name at `tok` (next, unget_tok) and returns whether it is the end of a member declarator or an array of pointers.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `yasc_local_array_name`

- hash: 81d06c3c53
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Peeks one token past the name at `tok` (next, unget_tok) and returns whether it is `[`.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing (trivial) out/c1.c (Opus verification) ran it (`const char *dirs[2]` local): same.

**Open.**  nothing

## `yasc_global_name_ends`

- hash: b06c386a75
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Peeks one token past the name at `tok` (next, unget_tok) and returns whether it is the end of a global declarator or `[`.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing (trivial) out/c1.c, c2.c (Opus verification) ran it (`static const char *gname`, `const char *gtab[2]`): same.

**Open.**  nothing
