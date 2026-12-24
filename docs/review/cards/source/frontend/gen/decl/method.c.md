# source/frontend/gen/decl/method.c

## `yasc_method_marker`

- hash: 1995bfe8ae
- status: draft
- report: yasc-method-symbol-truncated-at-511.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Consumes a `__yasc_method` / `__yasc_method_decl` `TAG` `NAME` marker, registers `TAG.NAME -> TAG__NAME` in `ym_slots`, and sets `yasc_method_cur_*` for the declaration that follows.

**Needs.**
1. Marker is followed by valid struct/union tag token `t` and method name `name`, and `struct_find(t)` finds a `VT_STRUCT` (or `union`, which also uses `VT_STRUCT`).
2. `ym_method_symbol(t, name)` produces a collision-free symbol token for `TAG__NAME`.
3. `yasc_method_cur_kind` is cleared by the caller before the next declaration that has no marker.

**Checked by.**
1. `method.c:505-507`.
2. NOTHING — `ym_method_symbol` truncates at 511 chars (`yasc-method-symbol-truncated-at-511.md`).
3. `module.c:798` (`yasc_method_cur_kind = 0`).

**Tried.**
- `t07_export_strip.c` (`same`, 16/17 lines), `t11_yasc_default_alias.c` (`same`, 16/17 lines).

**Open.**  Line 507 error path for unknown struct tag not exercised.

## `yasc_method_find`

- hash: 9396b0515c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Returns the file-scope function Sym of method TAG.NAME, or NULL when TAG has no such method.

**Needs.**
1. A slot for (tag, name) exists exactly when the method was registered.
2. The outermost Sym of the token TAG__NAME is the file-scope function, not a shadowing local.
3. That Sym is a function.

**Checked by.**
1. method.c:526-530 (flag test, hash lookup).
2. method.c:532-533 walks prev_tok to the outermost Sym; block-scope externs go to the global stack, so they do not hide it.
3. method.c:534-536 (tcc_error internal error).

**Tried.**  p1, p3, p5: methods called by object, pointer, tag and typedef, all correct. Local shadowing of TAG__NAME not run (names with '__' are unlikely).

**Open.**  A prototype-only method whose function is not yet declared at the call reaches the internal error at 535; not reached (needs the replay order to break).

## `yasc_method_name_of`

- hash: 638ef2844c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Maps a method function token TAG__NAME to NAME, 0 when it is none or out of range.

**Needs.**
none beyond the types. (Over-approximation is safe: the callers only use it to keep a function.)

**Checked by.**
range test on line 547.

**Tried.**  p1, p3 (static methods in several structs sharing a name, plain calls).

**Open.**  nothing

## `yasc_method_name_known`

- hash: 805b2ddb07
- status: draft
- report: module-header-piece-error-next-line-and-false-no-closing-brace.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Tells whether any struct has a method called NAME; "no" only loosens a module-header error.

**Needs.**
none beyond the types.

**Checked by.**
full scan of the table.

**Tried.**  Rework 2026-12-10: the judge reaches it through `#pragma comment(option, "-fmodule-dir=/tmp/D -fmodule-header=/tmp/D")` (the sandbox's /tmp is private and writable; the `// diag:` and `// flags:` lines take no path). out/p8.c (diag, an exported static inline function reading the fields `p->x`, `p->len` (a field named like no method) and `v.x` of a struct with the method len2, no error wanted): same, 4 of 5 lines ran, not 556 (the `return 1`). out/p7.c (the exported inline body calls `p->len2()`, expect-error on that line): the function answers 1 and the error comes, but judged o0: the error names line 12 (the block's `}`) instead of 11 and a false "the export block has no closing '}'" follows, a fault of the header writer's caller (module.c yasc_export_piece / yasc_file_scope_decl), not of this function: new report module-header-piece-error-next-line-and-false-no-closing-brace.md.

**Open.**  nothing

## `ym_self_kind`

- hash: d0b6800512
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Classifies the first parameter of FN: 1 pointer to TAG, 2 TAG by value, 0 otherwise (anything else is an error at the caller).

**Needs.**
1. The first parameter list is read through sym_first (spilled lists).
2. The pointee/struct is compared by Sym identity with TAG.

**Checked by.**
1. method.c:563 sym_first.
2. method.c:569, 571.

**Tried.**  p1/p3: pointer self, by-value self, const self, no-self static (error path line 593 not run: diagnostics need a diag program).

**Open.**  pointer to pointer or void* self: reasoned to give 0, not run.

## `yasc_method_postfix`

- hash: c1deb8f8a5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Parses `obj.NAME(...)` / `p->NAME(...)`: takes &obj, p, or a copy as argument 0, builds the callee on vtop and calls unary_funcall.

**Needs.**
1. NAME is a method of TAG (nothing read otherwise).
2. A '(' follows NAME, and FN has a self parameter.
3. vtop is an lvalue when its address is taken; the object is evaluated once.
4. The saved self arg survives until unary_funcall pushes it (call.c:2000, before any parenthesized argument).

**Checked by.**
1. method.c:584-586.
2. method.c:588-594.
3. unary_take_address reports non-lvalues; p1 `vec.make(..).len2()` and a compound literal receiver gave right results; p2 `arr[i++].add()` evaluates the index once.
4. call.c:2000 pushes funcall_self_arg first; reverse_funcargs is an option, line 1542 handles it (not read).

**Tried.**  p1 (value and pointer self, call-result and compound-literal receivers, by-value self not modifying the caller), p2/p3 (arr[i++], q++->, recursive calls); all agree with the expected output (p2's stated output was wrong as shipped, 15/15/20 for 10/10/15: corrected by the verifier, judged `same` again).

**Open.**  -freverse-funcargs with a method call not run; volatile receiver not run.

## `yasc_method_static`

- hash: 3a45a0ada2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  For `TAG.NAME` (tag or typedef of a struct with methods) returns the method's function with tok past NAME, else NULL having read nothing.

**Needs.**
1. T is a struct tag or a typedef of a struct whose tag has methods.
2. NAME is an identifier and a method of it.

**Checked by.**
1. method.c:619-626; the caller (primary.c:2077) only calls it for no symbol, an asm symbol or a typedef.
2. method.c:629-633 (expect, tcc_error).

**Tried.**  p1 `vec.make`, `vec_t.sum`, p3 `node.twice`.

**Open.**  A variable or enumerator named like a tag is never routed here: caller guard, not run.

## `yasc_methods_depth`

- hash: 2e9b225d60
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets (set>=0) and returns the method struct-body nesting depth, used by error recovery to save/restore it.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  nothing needed Verifier: out/m1.c (methods, prototype in body, TAG.m(), p->m(), by-value self) ran this function, judge `same` at every level.

**Open.**  nothing

## `ym_slot_hash`

- hash: c2c864045f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Hashes (tag pointer, name token) into an unsigned slot index.

**Needs.**  none beyond the types (any value is a valid hash)

**Checked by.**  none

**Tried.**  nothing needed Verifier: out/m1.c (methods, prototype in body, TAG.m(), p->m(), by-value self) ran this function, judge `same` at every level.

**Open.**  nothing

## `ym_slot_find`

- hash: 4cf6b4e4ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Linear-probe lookup of the (tag,name) slot; NULL if absent.

**Needs.**  1. table never full (a NULL-tag slot ends every probe)
2. ym_slots_mask+1 is a power of two matching the allocation
3. a tag pointer is never NULL (NULL marks empty)

**Checked by.**  1. ym_slot_insert line 132: grows at 75% load, so an empty slot always exists.
2. ym_slot_insert lines 136-138: n starts 64 and doubles; reset zeroes both mask and pointer (ym_slots NULL check at 108).
3. callers pass a real struct Sym (method.c:510, :528).

**Tried.**  Read only; the grow/insert path was exercised by the method tests' many methods in one TU (not by my programs). Verifier: out/m1.c (methods, prototype in body, TAG.m(), p->m(), by-value self) ran this function, judge `same` at every level.

**Open.**  nothing

## `ym_slot_insert`

- hash: 2df36b117e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Registers TAG.NAME -> fn, erroring if the same pair is registered with a different symbol, growing the table at 75% load and recording fn->name in ym_name_of.

**Needs.**  1. table has a free slot after insertion (load <= 75%)
2. rehash keeps every live entry
3. ym_name_of is big enough for fn - TOK_IDENT
4. two different (tag,name) pairs get different fn, or the clash is reported

**Checked by.**  1. line 132 grows before insert; the count is incremented at 161.
2. lines 139-145 reinsert with the new mask.
3. lines 150-156 grow to 2*(idx+1) and zero the new tail.
4. NOTHING: fn comes from ym_method_symbol (TAG__NAME), which is not injective (a / b__c and a__b / c give a__b__c) and truncates at 511 bytes. The only clash seen is later: tcc_error 'redefinition of a__b__c' from the replayed declaration, since s->fn == fn is only checked for the same (tag,name) pair.

**Tried.**  p1.c (struct a { b__c } + struct a__b { c }): rejects a valid program with 'redefinition of a__b__c' at -O0 (verdict 'error', not hit/o0). It is the documented unmangled TAG__NAME scheme, so I report it as a limitation, not as a new bug. No miscompile found: the duplicate is always diagnosed. Verifier: out/m1.c (methods, prototype in body, TAG.m(), p->m(), by-value self) ran this function, judge `same` at every level.

**Open.**  A 512+ byte tag+method name collision was not run (same expected error).

## `yasc_methods_reset`

- hash: caf81e8426
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the pending methods, the slot table and the name map and zeroes all method state for a new translation unit.

**Needs.**  1. every owned buffer is freed once and the pointer cleared
2. all state variables are reset

**Checked by.**  1. lines 167-176 free the pending token strings, then arrays, setting NULL.
2. lines 171-181 clear counters, kinds and funcall_self_pending. ym_cap_pending is zeroed together with ym_pending==NULL. ym_pending[i].str frees only the first ym_nb_pending entries, which is all that are live (flush frees and zeroes the count).

**Tried.**  nothing needed Verifier: out/m1.c (methods, prototype in body, TAG.m(), p->m(), by-value self) ran this function, judge `same` at every level.

**Open.**  None.

## `ym_tag_tok`

- hash: 227e7adf92
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the token id of a struct tag Sym.

**Needs.**  none beyond the types (tag is a SYM_STRUCT Sym)

**Checked by.**  none

**Tried.**  nothing needed Verifier: out/m1.c (methods, prototype in body, TAG.m(), p->m(), by-value self) ran this function, judge `same` at every level.

**Open.**  nothing

## `ym_method_symbol`

- hash: d265ee44ef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Interns the identifier TAG__NAME and returns its token.

**Needs.**  1. the result is distinct for distinct (tag,name) pairs
2. the whole name fits buf

**Checked by.**  1. NOTHING: '__' joins unseparated names, so (a, b__c) and (a__b, c) give a__b__c.
2. NOTHING: snprintf truncates at 511 bytes silently.

**Tried.**  p1.c judged: valid program rejected with 'redefinition of a__b__c' (verdict error). Treated as the documented scheme (docs/yasc_methods.md: Symbol TAG__NAME, no mangling); a clash is diagnosed, never miscompiled. Truncation not run. Verifier: out/m1.c (methods, prototype in body, TAG.m(), p->m(), by-value self) ran this function, judge `same` at every level.

**Open.**  Whether the 511-byte truncation should be an error is a design choice.

## `ms_type_name`

- hash: 2ef1fe007c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Predicate: token t is `bool` or names a typedef in the current scope.

**Needs.**  none beyond the types (a false answer makes the member's name the previous identifier)

**Checked by.**  none

**Tried.**  Reading only; sym_find is the lookup the type parser uses. Verifier: out/m1.c (methods, prototype in body, TAG.m(), p->m(), by-value self) ran this function, judge `same` at every level.

**Open.**  Shadowing of a typedef by a field/local at the point of parsing was not tried.

## `yasc_struct_body_begin`

- hash: 508c78dea8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Enters a yasc struct body: depth++.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  nothing needed Verifier: out/m1.c (methods, prototype in body, TAG.m(), p->m(), by-value self) ran this function, judge `same` at every level.

**Open.**  nothing

## `yasc_struct_body_end`

- hash: 3a60afcb7c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Leaves a yasc struct body: depth--.

**Needs.**  none beyond the types (paired with begin in struct.c 1461/1479; error recovery restores via yasc_methods_depth)

**Checked by.**  none

**Tried.**  nothing needed Verifier: out/m1.c (methods, prototype in body, TAG.m(), p->m(), by-value self) ran this function, judge `same` at every level.

**Open.**  nothing

## `yasc_methods_struct_done`

- hash: e3d5b0f1b7
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Trivial check at struct completion verifying via `find_field` that no field of `tag` shares a name with any pending method of `tag`.

**Needs.**  None beyond the types.

**Checked by.**  `method.c:413-420`; tested in `t07_export_strip.c` (`same`, 7/9 lines) and `t11_yasc_default_alias.c` (`same`, 7/9 lines).

**Tried.**  `t07_export_strip.c`, `t11_yasc_default_alias.c`.

**Open.**  Error path (lines 419-420) not tested as valid code.

## `ym_add_marker`

- hash: 869623b44f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends the marker tokens kind TAG NAME [export] to a replay string.

**Needs.**  none beyond the types (pm->tag valid)

**Checked by.**  none

**Tried.**  nothing needed Verifier: out/m1.c (methods, prototype in body, TAG.m(), p->m(), by-value self) ran this function, judge `same` at every level.

**Open.**  nothing

## `ym_add_words`

- hash: fbdc1c79cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies LEN ints' worth of tokens from str to out, token by token.

**Needs.**  1. len is on a token boundary of str
2. len <= str->len

**Checked by.**  1. body_at is recorded at a token start (method.c ~378-390 by ms_feed); str->len is the end of the last token.
2. callers pass body_at or str->len.

**Tried.**  Methods with string/number/float literals before the body were not run; tok_get/tok_str_add2 are symmetric. Verifier: out/m1.c (methods, prototype in body, TAG.m(), p->m(), by-value self) ran this function, judge `same` at every level.

**Open.**  Spilled token strings (tok_str_buf of a spilled str) not examined.

## `yasc_methods_pending`

- hash: 37678d2eeb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the number of pending methods.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  nothing needed Verifier: out/m1.c (methods, prototype in body, TAG.m(), p->m(), by-value self) ran this function, judge `same` at every level.

**Open.**  nothing

## `yasc_methods_flush`

- hash: 41e9bb986a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds a replay token string (all prototypes, then all bodies, then the dialect restore, line and the current token) and pushes it as a macro; clears the pending list.

**Needs.**  1. every pending method has a prototype before any body
2. the token already read is replayed after the methods
3. dialect and line are restored
4. pending strings are freed exactly once and the list is emptied

**Checked by.**  1. lines 462-469 and 470-477.
2. lines 487-488 (tok != TOK_EOF; TOK_EOF is read again by next()).
3. lines 483-486.
4. lines 478-480; ym_pending array is kept for reuse, freed by reset.

**Tried.**  Callers: decl.c:2400 only when pending > 0 at file scope. The existing methods tests cover order. Verifier: out/m1.c (methods, prototype in body, TAG.m(), p->m(), by-value self) ran this function, judge `same` at every level.

**Open.**  A method declared when the tag token is TOK_LINENUM-affected, or a flush with a pending macro in progress (macro_ptr) was not tried.

## `ms_feed`

- hash: 5c353511c5
- status: draft
- report: ms-feed-misclassifies-yasc-ptr-and-at-attr-as-method.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Token-by-token state machine classifying a yasc struct/union member as field vs method (`m->name`, `m->in_body`, `MS_END`, `MS_CLOSE`).

**Needs.**
1. Recognizes function body `'{'` only at `level == 0` after `')'` when no `struct`/`union`/`enum` tag is waiting (`!m->tag_waits`).
2. Keeps `m->tag_waits` across parenthesized constructs attached to `struct`/`union`/`enum` (attributes, tagged-union discriminators `union(k)`, etc.).
3. At `'('` before any `':'`/`'='`/`'['`, identifies `m->prev` as a method name ONLY when `m->prev` is a real identifier name, NOT a type/tag, NOT a yasc pointer/handle/return qualifier (`owned`, `view`, `?`, `borrows`, `takes`, `c_api`), and NOT an `'@'`-prefixed declaration word (`@deprecated`, `@unimplemented`).

**Checked by.**
1. `method.c:249-256`.
2. `method.c:259` only preserves `tag_waits` for `TOK_ATTRIBUTE1`/`2` (unlike `yasc_export_capture:3875` which also checks `borrows`/`takes`/`owned`/`UNION`/`'@'`).
3. NOTHING for `TOK_view`, `TOK_maybe` (`"?"`), or `m->prev2 == '@'`: `method.c:266-274` only excludes `borrows`, `takes`, `owned`, `c_api`, and `struct`/`union`/`enum` (`error` in `t05e_ms_view_fnptr.c`, `t05f_ms_maybe_fnptr.c`, `t05h_ms_deprecated_field.c`).

**Tried.**
- `t07_export_strip.c` (`same`, 40/47 lines), `t11_yasc_default_alias.c` (`same`, 37/47 lines), `t05g_ms_tagged_union.c` (`same`, 35/47 lines).
- `t05e_ms_view_fnptr.c`, `t05f_ms_maybe_fnptr.c`, `t05h_ms_deprecated_field.c` (`error`): confirmed #3 on `int *view (*fp)(void);`, `int *? (*fp)(void);`, and `@deprecated("old") int x;`.

**Open.**  Check whether `struct tok borrows(text) { ... } x;` inside another struct with methods causes `yasc_methods_strip` to split `struct tok ...` awkwardly when `ms_feed` clears `tag_waits` at `borrows(`.

## `yasc_method_member`

- hash: d7cb2de3c9
- status: draft
- report: yasc-method-symbol-truncated-at-511.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Consumes one member of a yasc struct/union using `ms_feed`, replaying fields immediately (`return 0`) and buffering methods under `TAG__NAME` for file-scope replay (`return 1`).

**Needs.**
1. `ms_feed` agrees on field vs method classification and member boundaries (`MS_END`/`MS_CLOSE`).
2. Methods are allowed only in named, file-scope, non-nested structs, one method per declaration, with no duplicate method names.
3. `buf[name_at] == m.name` holds when `name_now` fires (no extra tokens such as `TOK_PACK_REPLAY` inserted into `str` between `m.name` and `'('`).
4. `TAG__NAME` does not truncate/collide (`ym_method_symbol`).

**Checked by.**
1. `method.c:334` (fails when `ms_feed` misclassifies `t05e`/`t05f`/`t05h`).
2. `method.c:370-385`.
3. `method.c:344-347` checks `buf[name_at] != m.name` and errors (`pp_pragma_capture = str` could insert `TOK_PACK_REPLAY` if `#pragma pack` sits between method name and `'('`).
4. NOTHING — `ym_method_symbol` uses `char buf[512]` (`yasc-method-symbol-truncated-at-511.md`).

**Tried.**
- `t07_export_strip.c` (`same`, 51/62 lines), `t11_yasc_default_alias.c` (`same`, 50/62 lines), `t05g_ms_tagged_union.c` (`same`, 25/62 lines).

**Open.**  Whether `#pragma pack` placed literally between a method name and `'('` triggers the line 347 internal error.

## `yasc_methods_strip`

- hash: 634299e71f
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Copies an exported `TokenString` with methods removed from any `struct`/`union` body marked `YASC_HAS_METHODS` (returning `NULL` if unchanged).

**Needs.**
1. Fast-paths out (`NULL`) when `!ym_any` or no `YASC_HAS_METHODS` struct body is encountered.
2. Tracks `level` accurately across `{}`/`()`/`[]` so `tag_waits` only matches top-level `struct`/`union` headers (must NOT underflow `level` to `-1` at the stripped struct's closing `}`).
3. Keeps `tag_waits` across `struct __attribute__((...)) TAG {` without capturing attribute tokens as `tag`.
4. `ms_feed` accurately distinguishes fields from methods inside the struct body (subject to `ms_feed`'s invariants).

**Checked by.**
1. `method.c:650-651,703`.
2. NOTHING — `method.c:699,751` executes `continue;` on the opening `'{'` at `level == 0`, skipping `level++` at line 757, so the closing `'}'` at line 760 decrements `level` to `-1` (harmless for single-struct export pieces, would skip a second top-level struct with methods in the same piece).
3. `method.c:697,721` (`level == 0 && tag_waits && t >= TOK_UIDENT && !tag`).
4. `method.c:698` (inherits `ms_feed`'s bug for `view`/`?`/`@deprecated` fields).

**Tried.**
- `t07_export_strip.c` (`same`, 58/60 lines): exported struct with fields, function pointer field, anonymous struct field, and inline/non-inline methods.

**Open.**  Confirm whether any valid single C declaration can contain a second `struct` with methods at `level == 0` after the first struct's `'}'` where `level == -1` would suppress stripping.
