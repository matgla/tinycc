# source/frontend/gen/decl/attribute.c

## `inc`

- hash: 2a588e3eb4
- status: draft
- report: narrow-param-assign-not-truncated.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Rewrites `++`/`--` (pre or post) on an lvalue into dup, add of 1 in the operand's type, store, and leaves the old (post) or new (pre) value on the vstack.

**Needs.**
1. The operand is an lvalue (and a modifiable one), evaluated once.
2. The constant has the operand's type, so pointers scale, floats add 1.0 and bit-precise ints keep their width.
3. Post: the saved copy is the value before the add and is not changed by the store.
4. Pre: the value left is the stored (converted/truncated to the object's type) value, and dereferencing it (`*++p`) is a read of the pointer's new value, not of the slot.
5. The store truncates to the object's type (char, short, _Bool, bitfield).
6. Captured variables of nested functions (vr == -1): the saved new value replaces the destination lvalue.
7. The reload's stack offset is the variable's own, not the c.i left on vtop by a sanitized add.
8. Volatile operands are read and written once each.

**Checked by.**
1. predicates.c: test_lvalue (only "is an lvalue"; const is not checked here, not tried).
2. attribute.c:39 vpushi_of, gen_op('+').
3. attribute.c:33-35, 64.
4. attribute.c:88-106 (reload into a fresh temp, only for VAR vregs).
5. vstore (other function; narrow locals, globals, bitfields right; a narrow PARAMETER is not: open report).
6. attribute.c:49-53, 65-70.
7. attribute.c:58, 96.
8. NOTHING in this function (left to vstore/gv_dup).

**Tried.**
- 5: char/short/_Bool/bitfield (3, 5, 7, 40 bits) locals, globals and via pointers, ++/-- pre and post: a1.c, c2.c, c3.c right at every level except narrow parameters (known report).
- 3, 4: `*++p`, `*p++`, `(++q)->v`, `*++pp` with local/global/struct-member pointers, `++*p++`, `++*--p`: c1.c, d1.c same.
- 2: pointers (int, char), long long, float, double, uint64: a1.c, c2.c, d1.c same. _BitInt(5), (7): d2.c same.
- 6: nested-function captured int, array element, long long, pre and post, with the nested function also incrementing: c4.c same (stated output).
- 7: -fsanitize=undefined with pre/post on int, unsigned, pointee, signed char local: c3.c same.
- 8: volatile int/uchar pre and post through pointers: d1.c p3 same.
- VLA element, pointer-to-pointer, address-taken local increment next to a read through the pointer: d1.c same.

**Open.**  Line 69 (the `vpop` after the `else if` is not the one at 69; the line ran in no program) and 51-52 in the plain judge's coverage report of non-nested programs. Not tried: `++` on a const-qualified lvalue (the diagnostic is outside this function), complex `++` (known report complex-float-postincrement-value-as-address.md), _BitInt wider than 64 (rejected by design: width 1 to 64), x86_64 build. Weak-ish: 12 programs, all same apart from the known narrow-parameter bug.

## `parse_attribute`

- hash: 1aa6655d43
- status: draft
- report: enum-mode-attribute-ignored.md, attribute-cleanup-non-ident-segfault.md, attribute-mode-non-ident-segfault.md, mode-attribute-ignored-on-member-and-parameter.md, mode-qi-int-takes-plain-char-unsignedness.md, mode-before-long-or-typedef-name-lost.md, attribute-empty-list-entry-rejected.md, attribute-empty-parentheses-rejected.md, naked-attribute-underscore-spelling-ignored.md, returns-twice-attribute-ignored-name-list.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-15
- kind: reports

**Says.**  Reads a run of `__attribute__((...))` lists at the current token and records each attribute's meaning in `*ad`; unknown ones are warned about and their parenthesised arguments skipped.

**Needs.**
1. Every attribute that changes the type (`mode`, `vector_size`, `aligned`, `packed`) reaches the type it names, whichever way it is spelled or placed.
2. `mode(QI|HI|SI|DI)` yields the signedness of the type it rewrites.
3. A repeated attribute combines as GCC does (`aligned`: the largest).
4. `cleanup(f)`, `mode(x)` take an identifier; anything else is a diagnostic, not a crash.
5. Argument constants are in range before they are used as shift counts or bitmasks (`aligned`, `nonnull`, `format`, `access`).
6. Unknown attribute arguments are skipped to the matching `)`, strings and nested parentheses included.
7. Empty list entries and empty `()` are accepted as GCC does.
8. Every consumer of `ad` (members, parameters, enum bodies, post-declarator) reads what was set.
9. Both spellings (`x`, `__x__`) of a handled attribute are handled.

**Checked by.**
1. NOTHING (btype.c:524 and decl.c:2558 only; members, parameters, enum bodies have none)
2. NOTHING
3. 745 (`if (a > ad->a.aligned)`: the larger alignment stays)
4. NOTHING (lines 661, 833-854 test no token class)
5. 732 (aligned positive power of two), 742-743 (shift), 256/281/318/392 in parse_checked_attribute
6. 905-916 (paren depth count; strings are single tokens)
7. NOTHING (650 rejects a non-identifier entry)
8. NOTHING
9. NOTHING for `naked` (only TOK_NAKED1, line 756)

**Tried.**
1. Prefix `mode(QI)` on member and parameter with `int` (m1.c, m2.c, m3.c, m4.c): same. After `enum {}` (q2.c, mode_enum.c, d.c second line): o0, enum-mode-attribute-ignored.md (the enum type keeps 4 bytes; an object declared with it is retyped). `long`/typedef-name prefix (mode_long.c): o0, mode-before-long-or-typedef-name-lost.md.
1. `char *p __attribute__((mode(SI)))` (c.c, mode_ptr.c with `// expect: 5`; typedef form g.c): tcc refuses ("pointer expected": decl.c:2558 replaces the pointer type by `int`). clang rejects pointer modes too (judge `rejected` for c.c, g.c); a GCC-only extension, not reported.
2. q1.c, q3.c, mode_qi_neg.c, d.c first line: `int mode(QI)` is unsigned char: o0, mode-qi-int-takes-plain-char-unsignedness.md. mode_qi_sign.c (`extern s8 v; signed char v;`): `error`, incompatible redefinition, the same cause.
3. Not run: line 745 keeps the largest.
4. Not run: covered by two open reports.
7. Not run: covered by two open reports.
8. q2.c (new), mode_long.c, a.c (hosts disagree: unclean).
Also: padded programs with ~40 attribute spellings (pad.inc) run clean (misc.c, m1-m4.c same); vec_arr.c, vec_ptr.c invalid (rejected). r2.c (cleanup order at return): o0, cleanup-attribute-runs-before-return-value-is-read.md. r1.c (local `aligned(32)` char array): o0, `&buf % 32` is 8, overaligned-local-slot-not-aligned.md.

**Open.**  Lines 797-820 (i386 only) not reviewed. Not reached by any program: 650 (non-identifier entry), 664-666 (cleanup of undeclared name), 669, 676-683, 701-708, 722, 733 (alignment error), 738, 744, 756-762 (naked), 787-800, 825-833, 855-859, 864-867, 871-874 (scalar_storage_order beyond one case), 880, 884, 900-901, 905. `naked`, `dllexport`/`dllimport` not tried. Carried over: which transformation produces the wrong value in the `returns_twice` report is not known; `noipa` sets only noinline and whether IPA passes respect it was not looked at; section, alias, visibility, constructor/destructor, `fallthrough`'s global flag were not attacked.

## `parse_checked_attribute`

- hash: 7e5356c5e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  If T names an attribute the frontend applies or checks, consumes its arguments, records the fact in `ad` and returns 1; otherwise consumes nothing and returns 0.

**Needs.**
1. A name matches only as `N` or `__N__`.
2. Returning 0 consumes no token.
3. Every argument form GCC accepts for these attributes, empty `()` included, is consumed completely.
4. An argument number that is out of range is not truncated into a bit or a byte field as another number.
5. `access` records at most FORTIFY_MAX_ACCESS entries.
6. Repeating an attribute does not weaken or corrupt what was recorded.
7. `tcc_ir` bodies, and ssp-attributed functions under -fstack-protector*, are not inlined.
8. A `malloc` deallocator name is accepted when it is an identifier.

**Checked by.**
1. attr_named, lines 198-202.
2. Line 470; every branch that consumes returns 1.
3. NOTHING. Lines 246-251 call expr_const on `)`; lines 323-327 and 464-469 (and the other argument-less branches) leave `()` unconsumed.
4. Lines 252, 277, 288, 314, 361, 388, 405.
5. Line 316.
6. Lines 253, 289, 362 (OR); 466 (does not lower nodiscard). For `malloc(d)`, `alloc_size` and `format` the last one wins: NOTHING.
7. Lines 454, 460-461.
8. Line 230 (`tok < TOK_UIDENT` rejects keywords only, as far as read).

**Tried.**
- 3: `nonnull()`, `returns_nonnull()`, `warn_unused_result()` (out/b.c): gcc and clang accept it with -Wall, tcc -O0 stops with "expression expected before ')'" and "')' expected". The judge verdict is "error", not "hit"/"o0", so no report file was written. This is a real rejection of a program the hosts accept.
- 6: `alloc_size(1)`, then `(1, 2)`, then `(1)` on redeclarations (out/c.c): unclean (hosts disagree on __builtin_object_size), proves nothing.
- 8: `malloc(__builtin_free)` (out/a.c): same.
- `[[gnu::format, gnu::nonnull]]`, and conflicting stack_protect / no_stack_protector (out/d.c): same.
- Most branches at once: malloc(d, 1), alloc_size, access, nonnull list, tainted, format_arg, deprecated (out/e.c): same.

**Open.**
- Empty `()` (condition 3). `deprecated()` and `malloc()` take the same kind of path by reading, but were not run.
- The consumers of the recorded facts (objsize.c, fortify.c, taint.c, attr_checks.c, c_api.c) were not reviewed. The effects are mostly diagnostics, so runtime programs say little about them.
- Not run: yasc_* branches, tcc_ir, ssp with -fstack-protector, and the out-of-range warnings.

## `parse_mult_str`

- hash: bd876a38d4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Concatenates the adjacent string tokens at the current token into the global `initstr` and returns it NUL-terminated; errors "MSG expected" if the current token is not a string.

**Needs.**
1. The current token is TOK_STR (narrow); otherwise an error (not a wide or empty result).
2. `initstr` is not live for another user (string initializer, format capture) while the result is used.
3. The result is used before the next call (it is one shared buffer).

**Checked by.**
1. line 113-114 (`expect` aborts).
2. NOTHING in this function; the other users (init/alloc.c:99-138, attr_checks.c:496) fill and consume it without parsing an attribute in between, as far as read.
3. Callers: attribute.c section/alias/visibility/scalar_storage_order use `astr` before the next parse; attr_message copies via `tok_alloc_const` at once; declarator.c parse_asm_str callers not read.

**Tried.**  Read alloc.c's string path including the `unget_tok` / `do_init_array` branch: the string is consumed at once. An embedded `\0` cuts the string (`cstr_cat` with -1 uses strlen; the XXX comment) – GCC takes the whole string, but nothing observable differs for section/alias/visibility. A section with initialised data read as 0 in out/b1.c (and a1.c's 4th line, `g4`) even for a plain name: a linker-script effect, not this function. Verifier: GNU ld (arm-none-eabi-ld, same mps2-an505 script) places the orphan `.mydata` WA at 0x80000004, after `.data` and outside `__data_start__..__data_end__`, exactly as tcc does, so the startup copy skips it there too: not a tcc bug (the hosts are not linked with that script). d1.c, d2.c (verifier): same, 8 of 9 lines ran.

**Open.**  asm-label callers (declarator.c) with an embedded `\0` not run.

## `exact_log2p1`

- hash: c57698d693
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns log2(i)+1 for a power of two (also the floor for any i), 0 for 0.

**Needs.**
1. i is unsigned, so the shift loop works at the top bit.
2. For a power of two the result fits `a.aligned : 5` (max 31).
3. The caller checks `n == 1 << (aligned-1)` (non-powers are rejected before).

**Checked by.**
1. line 130 parameter type; 2. the caller accepts n <= 2^30 (negative n and 0 rejected at line 728), giving 31; 3. attribute.c:728 and 737.

**Tried.**  Hand-traced 2^30 (31), 2^8, 1, 256; the 8-then-4-2-1 steps are correct for every nonzero 32-bit value. Alignment attributes at 256/512/4096 ran fine in out/a1.c via `__attribute__`.

**Open.**  Nothing.

## `warn_unchecked_attribute`

- hash: b69ae0664b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Warns once per attribute in `unchecked_attributes` (counted_by) that tcc does not check it, unless it comes from a system header.

**Needs.**
1. `name` (with `__x__` stripped) fits `base[32]`.
2. The `1u << i` bit index is < 32 (list length).
3. The file walk ends at the first real file (skips `:` pseudo files).
4. The set of names agrees with `attribute_carries_check`.

**Checked by.**
1. line 165-166 (longer names return, they are never in the list); 2. NOTHING, but the list has one entry; 3. line 169-170 (null-safe); 4. same strip rule at 163 / 185, same list.

**Tried.**  The C23 path calls it for every skipped name, so most calls find no match and return silently. Not run with a long list.

**Open.**  The gnu:: names dropped by `parse_c23_attribute` never reach a diagnostic: see c23-gnu-aligned-packed-ignored.md (found through the caller, not a fault here).

## `attribute_carries_check`

- hash: 4e425c9c44
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Whether the attribute name (either spelling) is in `unchecked_attributes`.

**Needs.**  Same strip rule and list as `warn_unchecked_attribute`; `n` after stripping is compared by length and content.

**Checked by.**  Lines 185-189; both functions use the identical test.

**Tried.**  Read; trivial predicate, a wrong "no" only gives "ignored" instead of "not checked". d2.c (verifier, `counted_by` and an unknown attribute in `__attribute__`): same, 7 of 8 lines ran.

**Open.**  Nothing.

## `attr_named`

- hash: 46f334cbc9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if token T spells N or `__N__`.

**Needs.**  `get_tok_str` returns a string for identifier tokens; for a non-identifier token (e.g. a number or punctuation) the text must not match a name.

**Checked by.**  Line 198 NULL test; the `strcmp(s+2+len, "__")` is reached only after `strncmp` proved `len` chars match, so it stays inside the string.

**Tried.**  Read. `get_tok_str` of a non-ident (e.g. `access`' mode loop at line 301 guards with `tok >= TOK_UIDENT`) returns a temporary buffer; a keyword token named like N (e.g. `const` as `__const__`) is the same as an attribute name: intended.

**Open.**  Nothing.

## `attr_message`

- hash: f70dc827ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  If the current token is `(`, reads `("text")` and returns the text's token; else 0.

**Needs.**  After `(` a string (else error); `)` follows; the token is allocated before `initstr` is reused.

**Checked by.**  parse_mult_str's `expect`, `skip(')')`, and `tok_alloc_const` at line 212 copies the text at once.

**Tried.**  `deprecated("old" " api")` in out/a1.c: concatenation works, same at all levels. Empty `("")` gives an empty-name token (non-zero), message kept as empty.

**Open.**  `deprecated()` with empty parentheses is an open report (attribute-empty-parentheses-rejected.md) - not pursued.

## `parse_decl_attributes`

- hash: de5d2c7fd0
- status: draft
- report: c23-gnu-attribute-aligned-packed-ignored.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Consumes any number of `__attribute__((..))` and C23 `[[..]]` attribute groups into AD.

**Needs.**  A `[` that is not the start of `[[` is left unchanged (`parse_c23_attribute` ungets it); the loop terminates because each iteration consumes at least one token.

**Checked by.**  `parse_c23_attribute` returns 0 and restores `[` via `unget_tok` (line 487-489); parse_attribute returns after consuming.

**Tried.**  out/a2.c, a3.c, a4.c, c1.c run through it. The consumed `[[gnu::aligned]]`/`packed` are then dropped: new bug (c23-gnu-aligned-packed-ignored.md), whose fault is in `parse_c23_attribute`, not in this loop.

**Open.**  Abstract declarators starting with `[` in yasc syntax not looked at.

## `attr_requalify`

- hash: abf26a845c
- status: draft
- report: attr-requalify-drops-dealloc.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Replaces the pointer node of PTR with one that has the same pointee and PTR's yasc qualifiers, minus "unchecked", plus ADD.

**Needs.**
1. PTR is a pointer type with a node (ptr->ref non-NULL).
2. Only an "unchecked" pointer (plain C) is requalified; a pointer written with yasc qualifiers keeps them.
3. The dealloc token / borrows(...) source in the old node's vreg survives.
4. Restrict (kept in ymod) survives or is intentionally dropped.
5. The node is shared, so a new one is looked up, never the old one written.

**Checked by.**
1. attribute.c:1000 and 1017 (callers test VT_PTR); line 961 same.
2. NOTHING at 1002 and 1019; only attr_apply_member_facts:971 tests YASC_UNCHECKED.
3. NOTHING: symtab.c:708 passes borrows = -1; 1004-1005 and 1020 put a token back only with malloc(dealloc, i).
4. type_yasc (tcc.h:1022) folds ymod restrict into the int, so it is kept (same).
5. symtab.c:706 sym_pointer_node_b shared lookup (same).

**Tried.**
- 3: out/a1.c (o0): the same missing line 15 diagnostic; it also states `expect-warning` where tcc rightly gives an error at line 11.
- 2/3: out/attr_requalify_drops_dealloc.c: `FILE *?owned(fclose) mk(void) __attribute__((malloc))`, `free(mk())` gives no diagnostic; without the attribute it does. Bug 3, reported.
- 2: out/a2.c, out/b2.c `view` result with malloc: both give o0 only because tcc rejects the declarations (a2: a view result needs borrows(...); b2: `*view borrows(static)` is wrong yasc syntax), so their stated outputs never apply: not bugs. The overwrite of a declared view at 1002 is not shown.

**Open.**  Condition 2 (overwriting a declared view/owned qualifier by malloc) not shown with a working program. Parameter path (line 1019) not tried. The judge's first builds failed (shared coverage build) and passed on a retry.

## `attr_apply_member_facts`

- hash: 95c7a06670
- status: draft
- report: yasc-maybe-on-non-pointer-member-warns-yasc-view.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  For a struct member declared with yasc_view / yasc_maybe it warns if the member is no pointer or has maybe without view, else (in a yasc unit, for a regular-C unchecked pointer) swaps the outer pointer node for `view` / `view maybe`.

**Needs.**
1. Nothing happens when no yasc attribute was written on this declarator (q == 0), and the attribute of one declarator does not leak into the next.
2. Only a real pointer is requalified: arrays of pointers, scalars and bitfields are refused with a warning.
3. yasc_maybe without yasc_view is refused.
4. Requalification happens only in a yasc unit and only on a regular-C (unchecked) pointer; yasc-written pointers keep their own qualifiers.
5. Only the outer pointer changes (`T **p`), and the node is a copy: a shared typedef (`typedef T *IP`) or another member of the same type is untouched.
6. The warning names the attribute that was written and the member.
7. Pointer to function / void / array / struct members are handled like any other pointer.

**Checked by.**
1. attribute.c:957/959 (q from this declarator's ad1); tests/ir_tests/test_yasc_member_view.py "next_declarator" (not judged)
2. attribute.c:961 (VT_ARRAY excluded); f2.c warned for int and bitfield
3. attribute.c:966
4. attribute.c:971 (tcc_yasc_unit + YASC_UNCHECKED)
5. attribute.c:946 (new node via sym_pointer_node_q on the local type copy, ref only replaced in `type1`)
6. NOTHING: line 963 always says "yasc_view" (see yasc-maybe-on-non-pointer-says-yasc-view.md)
7. attribute.c:961 (VT_PTR test only)

**Tried.**
- f1.c (plain C: typedef'd pointer, pointer to array, function pointer, void *, array of pointers, int, maybe, view+maybe, anonymous struct, `*a V, *b`): same, 12 of 13 lines.
- f2.c (-Wignored-attributes): bitfield, int, maybe-only on int in anonymous struct: warns; wording bug above.
- Programs with a regular-C struct in a yasc unit (#pragma yasc, -Wunchecked): `#pragma yasc` marks the whole file, so the struct is yasc code; the requalify path is not reached.
- out/a3.c (judge `o0`): not a bug. Its expectations are wrong: in a yasc file `int *b` is already a `view` (declarator.c:44), so `*s->b` is fine, and `c` is yasc-written, so the attribute is not applied (Needs 4, line 971). Only the prototype warnings come out.
- out/g1.c (verifier, `#pragma yasc` then `#pragma tcc c_begin` ... `c_end` around the struct): same, lines 971-972 ran; `*s->q` (yasc_view, yasc_maybe on a regular-C pointer) gives "may be null", `*s->p` (yasc_view) compiles. Covers Needs 4.

**Open.**
The requalify (972) ran only in out/g1.c, through `#pragma tcc c_begin`. Typedef sharing (5), union members, `T **p`, and the `view maybe` semantics are unjudged; I only read them (tests/ir_tests/test_yasc_member_view.py covers some).

## `attr_apply_pointer_facts`

- hash: 067024d284
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Marks pointer parameters `nonnull` and, in a yasc unit, applies `malloc(dealloc, i)` to the result and to the deallocator's i-th parameter.

**Needs.**
1. TYPE is a function type built by this declarator (a typedef's is shared).
2. The deallocator `d`'s parameter list is not shared with another declaration.
3. `attr_dealloc_arg` is a valid index.
4. nonnull indices > 32 are ignored consistently (parser drops them).

**Checked by.**
1. line 985 (`own_functype`); 2. NOTHING (`d->type.ref` is edited in place at line 1015-1016, even if `d` was declared through a function typedef, whose Sym is shared by other declarations); 3. line 1011-1013 (index beyond the list gives p == NULL, <= 0 gives the first); 4. line 990 and parse_checked_attribute:252.

**Tried.**  a2.c ran 6 of 26 lines (the nonnull part); d1.c (verifier, yasc unit with <stdlib.h>) ran 15 of 26 including the malloc requalify: same. No diag program was spent on the shared-typedef case.

**Open.**  Condition 2 (a `typedef void fn(void *); fn release;` deallocator naming `release` would mark every `fn` parameter `owned maybe drop`); `attr_dealloc_arg <= 0` takes parameter 1 while objsize.c normalises it to 1 the same way (agree).

## `attr_apply_decl_facts`

- hash: c5ad531746
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to `attr_apply_decl_facts_at(s, ad, 0)`.

**Needs.**  none beyond the types.

**Checked by.**  Trivial.

**Tried.**  Ran in every program (3 of 3 lines).

**Open.**  Nothing.

## `yasc_discardable_check`

- hash: 24e66745ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Rejects `@discard` on a non-function, an owned/handle result, an error-union result, a function with a takes-status parameter, or one also marked nodiscard / warn_unused_result.

**Needs.**
1. S is a function with a type ref.
2. Every kind of result whose loss matters is covered.
3. A `nodiscard` from an earlier declaration of the same function is also seen.

**Checked by.**
1. line 1037; 2. lines 1043-1054; 3. NOTHING: only `ad->attr_unused_result` of this declaration is read (the merged `f->unused_result` is not).

**Tried.**  d1.c (verifier: `__attribute__((yasc_discard))` on a plain int function in a yasc unit, `@discard(bump(3))`): same, 10 of 19 lines ran (the accepting path); the rejecting paths need a diag program, not run. Line 1043's second operand is redundant with the first.

**Open.**  Condition 3: `[[nodiscard]] int f(void); @discard int f(void);` probably passes silently; not tested.

## `parse_c23_attribute`

- hash: 37ef952f2a
- status: draft
- report: c23-gnu-attribute-aligned-packed-ignored.md, c23-attribute-after-array-function-declarator-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Consumes a run of C23 `[[...]]` attribute lists at the current `[`, applying fallthrough, nodiscard, deprecated, maybe_unused and the gnu:: checked attributes and skipping the rest; returns 1 if any was consumed, else 0 with the token stream unchanged.

**Needs.**
1. A `[` not followed by `[` is restored exactly (token and value) and 0 returned.
2. Every `[[` list is closed by exactly `]]`; commas, empty lists and an EOF do not loop or overrun.
3. The attribute name and `prefix::name` are read correctly (`::` as two ':' tokens), `__name__` spellings accepted.
4. fallthrough / nodiscard / deprecated / maybe_unused / gnu::unused set the right AttributeDef fields.
5. A skipped attribute's arguments are skipped balanced (parens and brackets) to the closing `]]`.
6. Applied attributes consume their own arguments entirely (done = 1 only when parse_checked_attribute consumed them).
7. A gnu:: attribute that __attribute__ implements is applied (not dropped).
8. Callers invoke it wherever C23 allows an attribute (after declarator suffixes too).

**Checked by.**
1. 485-490 (unget_tok restores tok; tokc kept by tok_str_add2).
2. 494-501, 554-555 (skip errors on a missing `]`).
3. 502-516 (tok < TOK_IDENT check; two skip(':') steps), attr_named for spellings.
4. 517-536.
5. 542-551.
6. parse_checked_attribute: each branch consumes its own arguments.
7. NOTHING (known: c23-gnu-attribute-aligned-packed-ignored.md).
8. NOTHING (declarator.c:1849 only after the identifier; new report c23-attribute-after-array-function-declarator-rejected.md).

**Tried.**
- 7: not tried further, covered by the open report.
- p1.c: macro-split `[ [`, empty `[[]]`, trailing/doubled commas, vendor::x(1,(2),[3]), `__unused__`, arrays after attribute, switch fallthrough: same (52 of 56 lines).
- p2.c enumerator/type/for-init attributes, nodiscard on struct: same; p3.c `[[noreturn]]`, `[[gnu::noinline]]`: same; q1.c gnu::/__gnu__:: fallthrough: same.
- r1.c-r5.c: attribute after an array `]` / function `)` declarator: `error` at every level, gcc/clang accept (c23-attribute-after-array-function-declarator-rejected.md).

**Open.**  Lines 507, 516 (`::` prefix followed by a non-identifier error), 535 prefixed gnu::unused only partly, 548-554 (EOF inside an argument list) never ran. Whether `[[noreturn]]` and `[[gnu::noreturn]]` take effect was not checked (the output has no observable difference). Judge runs were made with a coverage compiler build that failed twice before succeeding (shared builds).
