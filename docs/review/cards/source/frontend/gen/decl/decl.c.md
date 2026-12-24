# source/frontend/gen/decl/decl.c

## `decl`

- hash: 06eb3ed150
- status: draft
- report: tentative-incomplete-object-never-defined.md, auto-vla-array-and-pointer-to-vla.md, auto-initializer-statement-expr-label-duplicate.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites+reports

**Says.**  Parses one declaration list at a scope (file, block, K&R parameter list, for-init): for each declarator it builds the type, then defines a typedef, an extern/prototype symbol, a function (or saves a nested one) or an object with storage and initializer, and for `auto`/`__auto_type` infers the type from a replay of the initializer.

**Needs.**
1. A name's type and linkage are the declaration's: each declarator starts from the specifiers only (type = btype, ad = adbase).
2. A file-scope tentative definition (incomplete struct, unsized array) still gets storage once the type is complete.
3. `auto`/`__auto_type` takes exactly the initializer's decayed, unqualified type, and the two parses of the initializer leave no state behind (labels, VLA sizes).
4. A declarator's scope starts after its declarator (`char x = sizeof(x)` sees the new x; `T T = ..`).
5. Each VLA bound/typedef bound is evaluated exactly once, in declarator order.
6. A block-scope extern names the file-scope object (also a static one); an inline definition plus `extern` redeclaration is an external definition.
7. K&R parameter declarations land on the right parameter, only once, with the arrival type converted.
8. Old-style/nested function definitions are saved and registered with the right captures.
9. The `mode` / `vector_size` post-declarator attributes rewrite only the base type.

**Checked by.**
1. 2497-2498 (type = btype; ad = adbase).
2. NOTHING (3112 and 3116-3117 only send it to external_sym as extern; nothing defines it later) — NEW: tentative-incomplete-object-never-defined.md
3. NOTHING for the type of a VLA name or `&vla` (2160 decays only VT_ARRAY; a VLA type is VT_VLA|VT_PTR, declarator.c:686): NEW auto-vla-array-and-pointer-to-vla.md; NOTHING for labels in the first parse (2144-2158): NEW auto-initializer-statement-expr-label-duplicate.md
4. NOTHING seen; a2.c f3 (`char x = sizeof(x)` with outer int x, `T T2`) same.
5. 2525 type_decl evaluates the bound once; a2.c f1/f2 same.
6. NOTHING proved; b4.c (static + block extern, inline + extern) same.
7. 3003-3017 (lookup, redefinition check, convert_parameter_type); not run by any program (the hosts take `f()` as `f(void)`: gcc defaults to C23).
8. NOT REVIEWED (2718-2958 never ran; hosts clang lacks nested functions).
9. NOTHING for arrays/pointers at 2558-2562: the replacement of VT_BTYPE on an array/pointer type would clobber it; the hosts do not accept `mode` on arrays (clang) so no program was judged.

**Tried.**
2. a1.c, b1.c and b2.c: undefined symbol (error; new bug).
3. a3.c: duplicate label (error); d1.c: VLA cannot be initialized (error); d2.c, d4.c: garbage through `*r` (o0, every level); d3.c (written `int (*q)[n]`): same.
4/5. a2.c: `int a[n++], b[n++]`, `typedef int V[n++]; V a, b;`, `char x = sizeof(x)`: same.
6. b4.c: same. c2.c: for-init lists with pointers/anonymous struct, shadowing typedef, block extern: same.
c3.c: typedef'd function declarators, block-scope prototypes, mixed declarator lists, static locals: same. c4.c: file-scope lists, tentative repeats, `extern int e1 = 4;`: same.
c1.c: `__auto_type` of short sum, unsigned char, (char), const volatile, int: same.

**Open.**  Lines 2718-2958 (nested function definition, captures, non-local goto) and the yasc paths (2365-2412, 2508-2533, 2585-2597, 2643-2662, 3083-3097) never ran: no judge program reaches them. K&R definitions (3000-3017) not run: hosts (gcc C23) reject unprototyped calls. A bit-field `__auto_type` is refused by clang (judge rejected), so line 2167 was not exercised. Second-review card not read.

## `define_global_function`

- hash: e56f9489ca
- status: draft
- report: const-eval-inline-body-addr-of-label-fails.md
- by: Sonnet 5.5 (Claude Code), verified by qwen4-35b-a3b, 2026-12-07
- kind: fact

**Says.**  It compiles a function definition now or saves its tokens for later, and marks which bodies call sites may replay or const-evaluate.

**Needs.**
1. A weak definition (also one made weak after the body) is not replayed.
2. A replayed body's names bind as they did at the definition (objects, typedefs, tags, enumerators).
3. A body with a `static` local or `__func__` is not copied into a caller.
4. A body using `__builtin_apply_args`, `setjmp` or `longjmp` is not replayed.
5. A body taking `&&label` is not parsed inside a caller.
6. VLA parameter size expressions are still evaluated.
7. A replayed body sees the `#pragma pack` state of its definition.
8. A body with nested functions keeps their meaning when replayed.
9. A deferred (VT_INLINE) body that is still needed is emitted; a compiled one is not emitted twice.
10. The saved body is compiled under the options of its definition.
11. A body using `alloca` or `__builtin_frame_address` is not replayed.

**Checked by.**
1. analysis.c: auto_inline_sig_ok (weak at definition time); weak added later: NOTHING
2. call.c: inline_body_has_unsafe_shadowed_ident (call site); not by this function
3. 1203 (static inline); call.c: call-site test for the rest
4. 1202, 1335, 1425, 1471; call.c: call-site test
5. call.c: has_addr_of_label for expansion; const_eval.c: try_inline_const_eval: NOTHING (report)
6. 1184, 1292
7. 1145, 1312, 1632 (save_function_body)
8. 1395-1399 (auto path), 1424, 1658 (DSE path); static inline path 1180-1210: NOTHING
9. 1209, 1369-1370, 1447-1448, 1547-1549; emit.c: gen_inline_functions
10. NOTHING (open report deferred-body-ignores-option-pragma.md)
11. NOTHING (open report inline-alloca-body-in-caller-frame.md)

**Tried.**
- 1 (late weak): not run; one translation unit cannot observe the override.
- 2: caller shadows typedef, struct tag, enumerator, global with a local (a.c, c.c, f.c): same.
- 7: pack(1) around static, static inline and extern bodies with local structs (b.c): same.
- 8: nested functions in static, static inline and extern bodies, gcc as the host that nests (u.c, e.c): same. Not checked whether the static inline body was replayed at its call sites.
- 3, 6, 9: static locals, K&R parameters, VLA parameter side effects, large and DSE bodies (c.c, d.c, g.c, h.c, i.c, v.c, x.c): same.
- 5: constant-argument calls (m.c, s.c, j.c): hit, compile error (report).
- va_arg_pack scan, with string, floating and long long tokens before the builtin (y.c): same.

**Open.**
- Weak declared after the definition (`int f(void){...} int f(void) __attribute__((weak));`): read only, no call-site test found; needs a two-file program.
- Lines no verdict showed as run: 1149, 1192, 1329, 1583-1591, 1600-1602, 1614-1615, 1689.
- The explicit `section` attribute is not applied on the static inline path by this function; whether gen_inline_functions applies it was not checked.

## `yasc_const_decl`

- hash: 6f7bf26fbb
- status: draft
- report: constexpr-int-float-initializer-bits.md, constexpr-bool-value-not-converted.md, constexpr-int-min-macro-is-long-long.md, constexpr-spelling-from-wrong-source-text.md, constexpr-float16-takes-integer-path.md, constexpr-bitint-range-by-storage-size.md, constexpr-signed-accepts-huge-unsigned.md, yasc-constexpr-int-float-initializer-bits.md, yasc-constexpr-bool-value-not-converted.md, yasc-constexpr-int-min-macro-is-long-long.md, yasc-constexpr-float16-takes-integer-path.md, yasc-constexpr-bitint-range-by-storage-size.md, yasc-constexpr-signed-accepts-huge-unsigned.md, yasc-constexpr-spelling-from-wrong-source-text.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.** Turns `constexpr T NAME = value` at file scope into an object-like macro (and a C header line), dispatching strings, pointers, aggregates and floats to helpers.

**Needs.**
1. File scope, not a typedef.
2. Each type goes to the path that can represent it.
3. The initializer is a constant expression.
4. `c.i` is read only from an integer-typed value.
5. The value fits the declared type (bool, _BitInt, signed from unsigned included).
6. The macro's value equals the checked value.
7. The macro's C type matches the declared type (after promotion).
8. The kept spelling is the text that was evaluated.
9. Names kept in the spelling keep their meaning.
10. The name is not already another declaration or a different macro.
11. In a skipped `constexpr if` arm nothing is defined and the text is the arm's own.

**Checked by.**
1. decl.c:747, 753
2. decl.c:760-803, incomplete: _Float16/__bf16 (report)
3. decl.c:869
4. NOTHING (report)
5. decl.c:875-889, incomplete: bool, _BitInt, huge unsigned (reports)
6. NOTHING (reports: spelling)
7. decl.c:893-896, 907, incomplete: type minimum (report)
8. NOTHING (report)
9. decl.c:721-722 only tests that the name exists now (by design, see Tried)
10. decl.c:811; tccpp.c: yasc_const_define_body
11. tccpp.c: yasc_const_define_body; text found by decl.c:836-851, same first-match search

**Tried.**
- Every NOTHING has a report. unsigned _BitInt(4) = 15 / 3 (out/bitint.c): same.
- 9: out/scope.c (o0): a kept enumerator / #define name is re-read at the use. This is the intended name-keeping spelling (int constexpr bodies keep constexpr, macro and enumerator names on purpose); constexpr-spelling-names-rebound-later.md was rejected as a bug at verification and stands as a design question.

**Open.** The str, ptr, float and aggregate helpers were not attacked. Not run: skipped-arm text (824-865) with two declarations on one line, exported constants and the C header, long long minimum, __bf16, name clashes (10), local-scope errors.

## `defer_function_body`

- hash: d7a3137a04
- status: draft
- report: called-once-loses-section.md, inline-alloca-body-in-caller-frame.md, deferred-body-ignores-option-pragma.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Saves a file-scope function body as tokens for replay at the end of the TU (returns 1), or returns 0 to let the caller compile it now; a body calling an unprototyped function is compiled immediately from the saved tokens.

**Needs.**  1. A function with a `section` attribute must not be deferred (or must keep it).
2. A body that calls alloca/__builtin_frame_address must not be replayed in a caller's frame.
3. The option state (#pragma comment(option)) at the definition must be what the replay compiles under.
4. The immediate-replay path restores every piece of lexer/file state the replay changed (tok, tokc, line, yasc, file->yasc, file->sys, file->filename).
5. Old-style, variadic, inline, VLA-param and nested-func definitions are left alone.

**Checked by.**  1. NOTHING (no ad->section test, line 1831-1832; known report called-once-loses-section.md)
2. NOTHING (known report inline-alloca-body-in-caller-frame.md)
3. NOTHING (known report deferred-body-ignores-option-pragma.md)
4. lines 1847-1854 restore tok, tokc, line_num, tcc_state->yasc; file->yasc and file->sys, set by tccpp_setfile_replay in define_deferred_function, are NOT restored (NOTHING for those two; only affects the dialect/system-header flag of the rest of the same file).
5. line 1831-1832 (func_has_vla_param_exprs, VT_INLINE, func_type != FUNC_NEW, a.nested_func).

**Tried.**  Cond 4: judged only a long-name nested-function program (defer path ran, unprototyped replay lines 1847-1857 not reached: hosts reject unprototyped calls under C23, so such a program cannot be judged). No observable difference found.

**Open.**  file->yasc / file->sys leak after the unprototyped immediate replay; needs a yasc file with `#pragma tcc c_begin` or a system_header pragma inside a header, not buildable as one file under the judge. body_calls_unprototyped's "mentioned before" scan treats a struct member of that name as a local (conservative direction only in valid programs).

## `define_deferred_function`

- hash: 4e61370eab
- status: draft
- report: deferred-body-ignores-option-pragma.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Replays a saved body's tokens through define_global_function under the saved file name, pack state, diag anchor and budget, then frees the tokens unless save_function_body adopted them, and restores all the state it changed.

**Needs.**  1. d->body non-NULL, d->sym/section as at the definition.
2. Body tokens freed exactly once: not adopted -> here; adopted and dropped (2) -> here; adopted and kept (1) -> owned by the InlineFunc.
3. deferred_sym/call_sites/body/adopted/pack/anchor/budget restored on exit.
4. Option state at the definition (known gap).

**Checked by.**  1. callers gen_deferred_function_bodies / defer_function_body
2. line 1888 (!= 1) with inline_fn_drop_tokens setting 2
3. lines 1890-1896 (every field saved at 1867-1883 is restored; tcc_state->yasc / file->yasc / file->sys are not, see defer_function_body)
4. NOTHING (deferred-body-ignores-option-pragma.md)

**Tried.**  none (all 29 lines ran in the judged programs; no difference)

**Open.**  A tcc_error inside define_global_function longjmps past the restores (compile ends, so harmless unless recovery continues: the body is not under replay_recovering here, unlike define_deferred_data).

## `tok_str_clone`

- hash: 1a4debe183
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a heap copy of a token string's tokens and system ranges.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  dropfn.c (an unsized static array, deferred): same, 6 of 6 lines.

**Open.**  nothing

## `size_array_from_saved_init`

- hash: 5527499e8c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Completes an unsized array type from a saved initializer by running a size-only decl_initializer over a clone, restoring tok, tokc, line and nocode_wanted.

**Needs.**  1. type is an unsized array (caller `unsized`).
2. type->ref is unshared before decl_initializer writes the size into it.
3. State changed by the size pass is restored; no code/data emitted.
4. init stays whole for the replay.

**Checked by.**  1. defer_static_data (decl.c:1978-1980)
2. line 1920 sym_push of a fresh ref
3. lines 1927-1930 (nocode_wanted, tok, tokc, line); DATA_ONLY_WANTED at 1922
4. the clone at 1914

**Tried.**  dropfn.c (`static int tbl[] = {...}` read with sizeof): same, 17 of 17 lines.

**Open.**  Size pass may emit diagnostics (e.g. an initializer error) twice: once here, once in the replay; `tcc_state->check_only` is not raised here.

## `define_deferred_data_replay`

- hash: 90a21cd75e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Replays a deferred static's initializer tokens through decl_initializer_alloc and requires the stream to end at EOF.

**Needs.**  1. d->init non-NULL, consumed once (set to NULL).
2. Tokens fully consumed (tok == TOK_EOF).
3. The type/ad/sym in d are those at the definition.

**Checked by.**  1. line 2019
2. line 2023-2024
3. defer_static_data (decl.c: 1986) builds the record

**Tried.**  judged a few static-data programs (unusedstat.c: same).

**Open.**  nothing

## `define_deferred_data`

- hash: 9908ee5152
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wraps the data replay with the saved diag anchor and file name under replay_recovering so an error ends only that object.

**Needs.**  1. diag anchor restored after.
2. file name/dialect set for the replay.

**Checked by.**  1. line 2035
2. line 2033 (file->yasc/sys again not restored; same remark as defer_function_body)

**Tried.**  none

**Open.**  nothing

## `check_dropped_deferred_data_replay`

- hash: 966a29dcae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses a dropped static's initializer into the scratch section for diagnostics only.

**Needs.**  1. Scratch section has room for the object (size/align from type_size, <=0 guarded).
2. init_ovr freed.
3. Stream ends at EOF.

**Checked by.**  1. lines 2051-2054
2. line 2058
3. line 2059-2060

**Tried.**  none

**Open.**  nothing

## `check_dropped_deferred_data`

- hash: 554ea84a58
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the replay above with check_only and DATA_ONLY nocode_wanted, restoring both and the anchor.

**Needs.**  1. check_only decremented and nocode_wanted restored even if the replay errors.

**Checked by.**  1. replay_recovering returns normally after an error (core/recover.c); lines 2073-2075

**Tried.**  none

**Open.**  nothing

## `check_dropped_function`

- hash: 97c2fb15a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Replays a dropped function body for diagnostics only (gen_function_check_only) under its pack state and anchor.

**Needs.**  1. pack state and anchor restored.
2. body freed by end_macro (kept borrow).

**Checked by.**  1. lines 2089-2090
2. begin_macro_kept alloc 3

**Tried.**  dropfn.c (an unused static function): same, 11 of 11 lines.

**Open.**  no replay_recovering here (check_dropped_data has it): an error in a dropped body is handled by the caller; not examined.

## `unused_decl_var`

- hash: d9f1ca49c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Registers a just-declared local or file-scope static with the unused-variable tracker, honouring unused/used/cleanup attributes.

**Needs.**  1. Only for variables (not typedefs/functions): caller condition.
2. cleanup/used/unused attrs make it exempt.
3. A static with section/alias is not reported.

**Checked by.**  1. decl.c:3169 caller context
2. lines 2101, 2104
3. line 2106 (!ad->section && !ad->alias_target)

**Tried.**  unusedstat.c (-Wunused-variable: static unused/section): same at -O0 and levels.

**Open.**  nothing

## `nested_func_label`

- hash: a53a840e09
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the token number of the unique assembler name "name.N" for a nested function.

**Needs.**  1. Distinct names per nested function in the unit.
2. Name fits the 256-byte buffer, else the suffix is cut (snprintf truncates).

**Checked by.**  1. static counter nested_func_uid++
2. NOTHING (a >255-char name loses '.N')

**Tried.**  Two nested functions with identical 300-char names in different parents (longnest.c, expected 11/20): same. The symbol is a local ELF symbol so equal names do not collide. A 254-char name + suffix (longnest2.c): same.

**Open.**  A truncated name could still matter for a debugger/symbol-table dedup; not observable in output.

## `nested_func_slot`

- hash: 032b9d14fc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the next reusable NestedFunc slot, zeroed, growing the pointer array by doubling.

**Needs.**  1. Capacity grows before indexing; new tail zeroed.
2. Slot pointers never move.
3. Slot content released then cleared.

**Checked by.**  1. lines 2217-2225
2. array of pointers, slot malloc'ed once (2226-2227)
3. lines 2229-2230

**Tried.**  longnest.c ran all 15 lines: same.

**Open.**  nothing

## `nested_func_sym`

- hash: 083e58b3e1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Makes the static Sym for a nested function on global_stack, tagged nested_func, with the unique asm label and a placeholder extern symbol.

**Needs.**  1. Storage forced to static.
2. Sym bound to the parent block (sym_copy_ref when inside a local scope).
3. Unique asm_label.
4. s->type shares type->ref with the declaration.

**Checked by.**  1. lines 2242-2243
2. lines 2248-2249
3. nested_func_label
4. line 2247

**Tried.**  longnest.c: same.

**Open.**  nothing

## `nested_auto_proto`

- hash: 33747ae0a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Handles a block-scope `auto` function prototype: reuses the pending NestedFunc of that name if compatible, else creates one.

**Needs.**  1. Re-prototype compatible with the pending one.
2. New slot registered and counted before nested_auto_declare.
3. Behaviour in reports for the nested-function family.

**Checked by.**  1. line 2263
2. lines 2267-2272
3. see reports

**Tried.**  nauto.c (two block-scope `auto int sq(int);` prototypes, then the definition after a use; output stated with `// expect:` as clang rejects nested functions): same, 12 of 13 lines.

**Open.**  attributes of the re-prototype are not merged into the existing sym.

## `nested_auto_adopt`

- hash: 6346d255d6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Applies the definition's type and attributes to the Sym made by the `auto` prototype.

**Needs.**  1. Definition compatible with the prototype.
2. Function and symbol attributes merged (merge_funcattr/merge_symattr).
3. Sym marked nested_func and bound to the block.

**Checked by.**  1. line 2283
2. lines 2285-2286
3. lines 2289-2291

**Tried.**  nauto.c: same, 14 of 15 lines.

**Open.**  nothing

## `tok_is_static_assert`

- hash: 025db4ff92
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for `_Static_assert`, or `static_assert` when C23 is on.

**Needs.**  none beyond the types

**Checked by.**  trivial: a one-line predicate.

**Tried.**  trivial

**Open.**  nothing

## `yasc_one_operand`

- hash: 8b0c03c0bf
- status: draft
- report: yasc-constexpr-name-e-plus-digit-not-parenthesized.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when [p,end) is prefix operators on a name, pp-number, char constant, or one parenthesised group, i.e. safe to paste unparenthesised.

**Needs.**  1. A 1 means the text is a single operand at any macro use (no binary operator at top level).
2. In the `(` case, depth counting sees only real parentheses, not those inside char constants or strings.
3. A sign belongs to a pp-number only when the token began with a digit or '.'.
4. Prefix chars followed by a char constant or paren group do not fuse into other tokens.

**Checked by.**  1. name/number loop (l.59-62) rejects every other char; char constant branch requires closing quote at end-1; paren branch requires the matching ')' last.
2. NOTHING: the loop at l.51-55 counts `(` and `)` inside `'('`. `('(') + 1` ends at depth 1, p reaches end, returns 1 (no parens). Callers: the yasc_int_spelling_ok path (l.936) rejects quotes, so only the `constexpr if` skipped-arm path (l.860) passes unvalidated source text. Its macro only goes to the generated C header.
3. Line 60: `p[-1]` only (open report). 
4. `- -1`, `+-1` stay separate tokens only through the blank/the lexer; not exercised.

**Tried.**  Program with `e+1` is the open report. Did not run a program for 2: the skipped arm's macro is not usable inside the unit, only in generated header text, which the judge cannot compare.

**Open.**  Condition 2 (quote-blind paren counting) on the skipped-arm path: reachable only by `constexpr int X = ('(') + 1;` in a not-taken arm; the effect would be a header macro with wrong precedence. Not confirmed by a program.

## `yasc_operand_text`

- hash: dbdcbba3b5
- status: draft
- report: yasc-constexpr-name-e-plus-digit-not-parenthesized.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a malloc'd copy of [p,end), wrapped in parentheses when yasc_one_operand says no.

**Needs.**  1. Buffer holds n + 2*paren + 1 bytes.
2. Result is the same text as the source, parenthesised iff needed.

**Checked by.**  1. malloc(n+3) covers n+2+1 (l.70); NUL at own[n+2*paren] (l.74).
2. Delegates to yasc_one_operand (see it); for paren=0 own[0]='(' and own[n]=')' are overwritten by memcpy/NUL (n+0 index is NUL, own[0] overwritten by memcpy at +0). Checked on paper: paren=0, memcpy at own, own[n]=')' then own[n]=0. OK.

**Tried.**  Arithmetic only.

**Open.**  Correctness is that of yasc_one_operand (known report).

## `yasc_const_name_free`

- hash: 86de2e4d5a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Errors when the constexpr's name is already declared as a symbol; an existing macro or a skipped constexpr-if arm is accepted.

**Needs.**  1. A macro of the same name is accepted only when it has the same body.
2. A declared object or function of that name is refused.
3. A skipped arm does not hide a clash in the taken arm.

**Checked by.**  1. NOTHING here: delegated to yasc_const_define_body / define_push, which are outside the group.
2. decl.c:89-90.
3. decl.c:81 skips the check on purpose.

**Tried.**  1: not run (the callee is outside the group); no new report written. Verification (Opus): d1.c ran 4 of 7 lines (the define_find accept path), judged same; the error path 88-90 did not run.

**Open.**  Whether the sym_find test sees a name declared in an enclosing block scope (sym_find returns scoped symbols too).

## `yasc_const_str_decl`

- hash: b9bae95b16
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Parses `constexpr char NAME[] = "text"` and defines NAME as a macro with the literal, or with the joined-constants spelling.

**Needs.**  1. NAME is free.
2. The initializer is only string literals / constexpr strings.
3. The array is large enough for the text.
4. The macro text escapes quotes, backslashes and unprintables.
5. The CStrings and the token string are freed on every path.

**Checked by.**  1. decl.c:253.
2. decl.c:258-267.
3. decl.c:268.
4. decl.c:281-296.
5. decl.c:277 and 302 free `text`; NOTHING for `body` on the spelling path (handed to yasc_const_define_body, ownership not read).

**Tried.**  (Sonnet) not run: no program targeted this function. Verification (Opus): d1.c (`S[] = "hi\"x"`, `T[] = S "yz"`) ran 34 of 42 lines, judged same.

**Open.**  Ownership of `body`; embedded NULs in the literal (written as \000, length via s->size).

## `yasc_one_char_constant`

- hash: 7a33eb3923
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when [p,end) is exactly one quoted character constant, escapes allowed.

**Needs.**  1. Text starts and ends with a quote.
2. No unescaped quote or newline inside.
3. A trailing backslash cannot swallow the closing quote.

**Checked by.**  1. decl.c:686.
2. decl.c:695.
3. decl.c:692.

**Tried.**  (Sonnet) none. Verification (Opus): d1.c (`'a'`, `'\n'`) ran 7 of 10 lines, judged same.

**Open.**  Multi-character constants such as `'ab'` are accepted: the type is int in C too.

## `yasc_int_spelling_ok`

- hash: 97339c8d46
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when [p,end) uses only numbers, operators, parentheses and names that are macros or enumerators, so C reads it as the same integer constant.

**Needs.**  1. Every name is a known constant.
2. No `M.X` member access.
3. Operators allowed do not change meaning in C (no `?:`, casts, sizeof).

**Checked by.**  1. decl.c:720-723.
2. decl.c:727.
3. decl.c:730 allows only the listed characters; names with sizeof/cast types fail test 1.

**Tried.**  none; the sibling yasc_one_operand fault (`e+1`) is in the caller's next step. Verification (Opus): d1.c (`(E3 + 2) * 3`, `-E3`) ran 19 of 21 lines, judged same.

**Open.**  A function-like macro name used bare passes test 1.

## `do_Static_assert`

- hash: f4a8c3e99f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Parses `_Static_assert(expr[, msg]);` and errors with the message when expr is 0.

**Needs.**  1. The expression is an integer constant.
2. The message is a string literal.
3. Parentheses and ';' are present.
4. The declaration is also valid inside struct bodies.

**Checked by.**  1. decl.c:956 expr_const.
2. decl.c:961 parse_mult_str.
3. decl.c:955,963,966.
4. callers struct.c:983 and decl.c:2431.

**Tried.**  (Sonnet) not run: not a target of the program budget. Verification (Opus): d1.c, d2.c (file, struct and block scope) ran 12 of 13 lines, judged same.

**Open.**  Whether the C23 form without a message is accepted only from C23 on.

## `inline_fn_drop_tokens`

- hash: 8b7fdf0096
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees an inline function's saved tokens, or marks them adopted-then-dropped when the deferred replay still reads them.

**Needs.**  1. No double free.
2. A body being replayed is not freed under the reader.

**Checked by.**  1. decl.c:979-982: either a mark or one free; the caller clears func_str.
2. decl.c:979.

**Tried.**  (Sonnet) none. Verification (Opus): d2.c (an unused static inline) ran 5 of 5 lines, judged same.

**Open.**  Whether deferred_adopted can be 2 twice for the same body.

## `save_body_error`

- hash: ad6392905c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores the lexer's error message and line for the saved body and longjmps out of the save.

**Needs.**  1. save_body_jmp is set.
2. A previous message is freed.
3. The message is heap-owned.

**Checked by.**  1. libtcc.c:1931 tests save_body_jmp before the call.
2. decl.c:989.
3. libtcc.c:1935 tcc_strdup.

**Tried.**  (Sonnet) none. Verification (Opus): d5.c (diag program, unterminated string in a deferred body) ran 5 of 5 lines; the error matched at every level (same).

**Open.**  nothing

## `save_body_raise`

- hash: 4bf580687d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Raises the stored lexer error as fatal when the parse reaches the marker; does nothing when there is none.

**Needs.**  1. A message exists.
2. The error is fatal so the compile ends.

**Checked by.**  1. decl.c:999.
2. decl.c:1001.

**Tried.**  (Sonnet) not run; open report area (deferred body handling). Verification (Opus): d5.c ran 4 of 5 lines, same.

**Open.**  nothing

## `save_body_cut`

- hash: 4c9fe1d172
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  After a save of a body stopped, parses the part saved, then raises the lexer's error or `unexpected end of file`; never returns.

**Needs.**  1. The marker token is added so next() reaches it.
2. The parse of the saved part runs in check-only mode.
3. The scratch state is balanced.

**Checked by.**  1. decl.c:1015-1025.
2. decl.c:1029.
3. NOTHING visible: tcc_check_scratch_begin has no end here; the compile ends by error.

**Tried.**  (Sonnet) not run. Verification (Opus): d5.c ran 11 of 14 lines, same.

**Open.**  nothing

## `func_has_vla_param_exprs`

- hash: 55e2ed4eed
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when a parameter of SYM is a pointer to a VLA type or has a recorded vla param expression.

**Needs.**  1. Only SYM's own parameters count, not earlier prototypes' expressions.
2. Missing ref pointers are handled.

**Checked by.**  1. decl.c:1126 compares the pointed-to Sym with the table entries.
2. decl.c:1119,1121.

**Tried.**  (Sonnet) none. Verification (Opus): d2.c (`int a[n]` parameter) ran 9 of 10 lines, judged same.

**Open.**  The late-reopt VLA report is about a different path.

## `tok_ends_decl_specifiers`

- hash: ddaa17b61a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when token T is a type keyword, qualifier or typedef name, i.e. ends decl specifiers before a name and '('.

**Needs.**  1. All type keywords tcc has are listed.
2. A typedef shadowed by a local variable is not treated as a type.

**Checked by.**  1. decl.c:1720-1724; NOTHING for `_Complex`, `_BitInt`, `__int128`-style words or a struct/enum tag identifier before the name.
2. decl.c:1729 sym_find returns the innermost symbol.

**Tried.**  1: read only; a false answer only means the declaration is treated as a call, which the caller's other checks (decl.c:1788-) soften. Verification (Opus): d3.c (block-scope prototypes after `int`, a typedef name and `const`) ran 8 of 8 lines, judged same.

**Open.**  Which language words are missing and what the caller does then.

## `definition_prototype_checks`

- hash: 779eb06830
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns for a definition with no prior prototype: strict-prototypes for old-style, missing-prototypes for global non-main.

**Needs.**  1. Only global-scope earlier declarations count.
2. Only functions count as a prototype.
3. main, static, inline and module exports are exempt.

**Checked by.**  1. decl.c:1817.
2. decl.c:1819.
3. decl.c:1824-1825.

**Tried.**  (Sonnet) not run. Verification (Opus): d4.c (diag `-Wmissing-prototypes`; a prototyped, a static, a static inline and an unprototyped definition) ran 10 of 12 lines; the one expected warning matched at every level (same).

**Open.**  A prior declaration through a typedef function type.

## `decl_list_push`

- hash: 082292a596
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Takes a node from the free list or mallocs one, zeroes it, links it on the recovery stack with btype, adbase and l, and returns it.

**Needs.**  1. Free list nodes are not on the stack.
2. Node is fully reset before reuse.

**Checked by.**  1. unwind moves nodes off the stack before putting them on decl_list_free (l.2328-2330).
2. memset l.2313.

**Tried.**  Read only; trivial.

**Open.**  nothing

## `decl_list_unwind`

- hash: 9464d5143b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pops recovery-stack nodes onto the free list until MARK (NULL: all) is the top.

**Needs.**  1. MARK is on the stack or NULL, otherwise everything is popped (safe, only over-pops).
2. A popped node is not used again by its decl() frame.

**Checked by.**  1. Loop stops at NULL stack (l.2325).
2. decl() returns via the macro at l.2350 with `decl_list_unwind(dl->outer)`, and recover.c:238 unwinds on error; after an error longjmp the frames are gone.

**Tried.**  Read only; no program (sanitizer-free paths, no way to expose a stale `dl` pointer I could find).

**Open.**  Whether a recovery that resumes inside decl() (recover_decl_resume) uses a node unwound to a mark below it; not studied.

## `decl_list_reset`

- hash: 22183e5ba2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Unwinds the whole stack and frees every node of the free list at the end of a unit.

**Needs.**  1. No node is left on the stack or free list afterwards.
2. Nothing keeps a pointer to a freed node.

**Checked by.**  1. unwind(NULL) then drain loop l.2338-2343.
2. recover_decl_list is NULL after unwind; decl_list_free NULL after the loop.

**Tried.**  Read only.

**Open.**  nothing

## `decl_auto_infer`

- hash: d9bf311db5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Rewrites an `auto`/`__auto_type` declaration: parses the initializer once unevaluated for its type, decays arrays and functions, drops top-level qualifiers, applies the declaration's qualifiers and storage, then replays the saved tokens so the declaration goes on as if the type had been written.

**Needs.**
1. The unevaluated parse has no side effect that survives (no code, no labels, no data, no state change).
2. The initializer's token extent is exact (commas, braces and parens nested) and the replay ends where the saved tokens end, with `,` or `;` following.
3. The type is the lvalue-converted type: arrays and functions decay (including VLA), bit-field flags go, void is refused, top-level const/volatile and storage bits go, pointee qualifiers stay.
4. The declaration's own qualifiers and storage class are applied, also through an array type.
5. Typedef, non-plain declarator, second declarator, no `=` and a braced initializer are refused.
6. yasc: a copy of an owned lvalue is refused, a fresh owned value is requalified, and the qualifiers of the pointer travel with the type.
7. Nested use (auto inside the initializer's statement expression) keeps the macro stack and the unget buffer consistent.

**Checked by.**
1. NOTHING (the label case is an open report; nocode_wanted at 2147 guards code only)
2. decl.c:2141 (skip_or_save_block), 2150, 2192
3. 2160-2171; the VLA case is NOTHING (open report)
4. 2184-2186
5. 2130-2140
6. 2174-2182
7. 2158 (end_macro_to), 2142

**Tried.**
- 1: statement expression with side-effect-free declarations and nested for loops (b1.c): same.
- 1: side-effecting initializers (tick(), i++, va_arg, comma, ?:, sizeof) run once at -O0..-O2 (a1.c, b2.c): same.
- 2: commas in calls, compound literals, statement expressions, _Generic, macro-expanded initializers, __COUNTER__ (a2.c, a4.c, b2.c): same.
- 3: arrays, 2-D arrays, function names, strings, struct members, const/volatile objects, pointer-to-array, enums, promotions, float/long long literals, __func__, wide strings, offsetof (a2, a4, b3, b4, d1): same.
- 3: bit-field source with C23 `auto` (c1.c): same, type becomes the declared type.
- 4: const/volatile/static auto, file-scope static auto (a3.c, c1.c): same.
- 6: yasc owned call result, move, borrow, view (c2.c): same (the error branches 2176-2179 were not run).
- Verifier: a1.c and a4.c are judged `o0`, not same: only their sizeof lines differ (a1.c line 4 `8 4 4 4` host vs `4 4 4 4` tcc: sizeof of a `long` result; a4.c line 3 `8 8 24` vs `4 4 24`: sizeof of two pointers). The judge's hosts are x86_64 (LP64) gcc/clang; tcc's 4 is right for ILP32 ARM. Not a bug: the programs print target-dependent sizes. Every other line of them agrees.
- 7: nested `__auto_type` inside a statement expression initializer, `for (__auto_type ...)` (b1.c): same.

**Open.**  Error branches (2131-2140, 2151, 2176-2179) are not run, since the judge cannot expect a refusal. File-scope compound-literal initializers and `_Alignas`/attribute interaction were not tried. I did not look at whether unevaluated parsing of a file-scope compound literal emits data twice. `u8"x"` is undeclared in default mode (not this function).

## `body_calls_unprototyped`

- hash: 5e8a2412aa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when the saved body of a function calls a name with no prototype in file scope (undeclared, or declared old-style), so the caller generates the body at once instead of deferring it; 0 otherwise.

**Needs.**
1. Every call of an unprototyped file-scope function is found: a name declared old-style, followed by '(' (line 1782).
2. Every implicit call (name with no symbol, followed by '(') is found unless the name is truly local.
3. "Local" means only a parameter, a declarator after a type, or an earlier mention that is a local variable, not a member, label or tag.
4. Calls written without the name directly before '(' ((fn)(x), (*fn)(x)) are found too.
5. Tokens that only look like calls (cast<...>, tag after struct/union/enum, member after '.'/'->') are not counted, and nothing else is skipped.
6. The scope seen by sym_find is the file scope at the definition, not a later one.
7. tok_get / TOK_LINENUM skipping keeps the token walk aligned.

**Checked by.**
1. decl.c:1782 (1776-1777 select the name).
2. decl.c:1785-1798.
3. NOTHING: decl.c:1790-1796 counts any earlier token equal to t (a member `s.fn`, a label, a designator all make a later implicit `fn(...)` "local").
4. NOTHING: decl.c:1777 needs '(' right after the name; `(fn)(x)` is not seen. Harmless in the tested shapes, since replay with the same later prototype only differs for invalid programs.
5. decl.c:1757 (cast<), 1776 (prev tests).
6. decl.c:1842 (called right after save_function_body at file scope).
7. decl.c:1753-1754, 1801.

**Tried.**
3. p3.c: member `s.fn` then implicit `fn(v)`, with a later definition: rejected by the hosts (implicit declarations are an error), so it proves nothing.
4. p1.c: `(fn)(v)` and `(*fn)(v+1)` with `int fn();` and a later `int fn(int)`: rejected by gcc (an empty () is (void) in C23).
4. p2.c (float to double), p4.c (signed char, short, float to int, int, double): the same rejection.
1/3/4. q1.c (verifier, claude-opus-5-5): `int fn();` (old-style in tcc, `(void)` in C23, so the hosts take it) with zero-argument calls `fn()`, `(fn)()`, `(*fn)()` and a member `s.fn` before them, defined later as `int fn(void)`: same, 17 of 41 lines (line 1782 ran; 1758-1773, 1785-1798 did not).

**Open.**  The hosts reject every unprototyped call (gcc: `()` means `(void)`; clang: implicit declarations are an error), so the judge can run only zero-argument calls of an `int fn();` declaration (q1.c), never an implicit declaration or an argument-carrying old-style call. The code hardly ran in a comparable way: weak. A miss (needs 3 and 4) only changes behaviour for a program whose later prototype disagrees with the call, which is invalid. The yasc branch (cast<...>) was not exercised. regalloc.c:1298 is the second guard for the same property and was not reviewed.

## `save_function_body`

- hash: 652bd95426
- status: draft
- report: deferred-body-ignores-option-pragma.md, pragma-pack-push-in-saved-body-not-deferred.md, regpair-asm-name-split-across-strings.md, tccpp-pack-capture-leaks-after-pop.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Captures a function body's tokens (`*str`) and `#pragma pack` snapshot (`*pack`) for deferred/inline/reopt compilation, preserving dialect, asm symbol names, and error-recovery state, or adopting the already-spilled buffer when replaying a deferred body.

**Needs.**
1. Lexer/parser state (`save_body_jmp`, `parse_flags`, `pp_subst_depth`, `pp_expr`, `vtop`, `macro_stack`/`macro_ptr`, `pp_pragma_capture`) is restored on `setjmp` cut.
2. The `yasc` dialect and `body_file` are captured before `skip_or_save_block` (since reading past `}` may enter another file) and prepended if they differ from the file's dialect.
3. `#pragma pack` and `#pragma comment(option, ...)` state active at the definition are preserved across deferred replay without leaking into enclosing file-scope state.
4. Inline-asm symbol names in the body are noted before r0/r1 regpair return decisions (`gfunc_regpair_note_asm_names`).
5. Deferred-body adoption (`compiled_now && src && !deferred_adopted`) reuses `src` only when token streams match exactly.

**Checked by.**
1. `decl.c:1038-1061`.
2. `decl.c:1065-1078`.
3. `decl.c:1045,1085-1089` for pack; NOTHING for `#pragma comment(option)` (open `deferred-body-ignores-option-pragma.md`), and open pack bugs `pragma-pack-push-in-saved-body-not-deferred.md`, `tccpp-pack-capture-leaks-after-pop.md`.
4. `decl.c:1084` (open `regpair-asm-name-split-across-strings.md` for split string literals).
5. `decl.c:1094-1102`.

**Tried.**
- `t09_save_body_c_begin.c` (`same`, 34/46 lines): `#pragma tcc c_begin` in a yasc file with `static inline` and deferred `static` C functions, triggering `tok_str_lead_yasc` (line 1078).
- `t02_inc_types.c`, `t07_export_strip.c`, `t11_yasc_default_alias.c` (`same`, 33/46 lines).

**Open.**  Lines 1049-1060 (`setjmp` error cut) and 1087-1088 (`pp_apply_pack_replays`) were not exercised in valid-code tests (covered by existing pack bug reports).

## `defer_static_data`

- hash: 044ea81aa1
- status: draft
- report: defer-static-data-drops-pragma-pack.md, defer-static-data-drops-yasc-dialect.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  When `-fdrop-unused-statics` is enabled, saves a file-scope `static` object's initializer tokens for end-of-TU pruning/emission, completes unsized array types from the saved initializer, and pushes/patches a tentative (`VT_EXTERN`) symbol.

**Needs.**
1. Skips non-`static`, `extern`, `-b` bounds-checked, attributed (`section`, `used`, `alias`, `asm`, `cleanup`), flexible-array-struct, already-defined, or non-braced aggregate initializers.
2. Unsized array types (`static int a[] = ...`) are sized immediately via `size_array_from_saved_init` so `sizeof(a)` works before the end of the TU.
3. The `#pragma pack` stack active at the declaration is saved and restored when the initializer is replayed at the end of the TU.
4. The active `yasc` dialect (`tcc_state->yasc`, e.g. inside `#pragma tcc c_begin`) is preserved when replaying the initializer at the end of the TU.
5. `skip_save_stop_semicolon` only terminates malformed braced initializers at `level == 1`, not nested `struct`/`union` semicolons.

**Checked by.**
1. `decl.c:1943-1973,1984-1986`.
2. `decl.c:1978-1983`.
3. NOTHING — `DeferredData` neither snapshots `pp_pack` nor restores it in `define_deferred_data` (`hit` in `t04_defer_pack.c`, report `defer-static-data-drops-pragma-pack.md`).
4. NOTHING — `defer_static_data` does not record `tcc_state->yasc` (`tok_str_lead_yasc`), so `define_deferred_data` replays `#pragma tcc c_begin` initializers under yasc rules (`hit` in `t15_c_begin_defer_static.c`, report `defer-static-data-drops-yasc-dialect.md`).
5. `initializer.c:61-72` (`level == 1`).

**Tried.**
- `t24_has_attr_defer.c` (`same`, 45/51 lines): unsized arrays, redeclared tentative array, flexible-array struct.
- `t04_defer_pack.c` (`hit` at `-O1`/`-O2`/`-Os`): `#pragma pack(push, 1)` around `static int sz = sizeof(struct { int a; char b; });` outputs `8` instead of `5`.
- `t15_c_begin_defer_static.c` (`hit` at `-O1`/`-O2`/`-Os`): `static int *c_ptr = (int *)0x1000;` inside `#pragma tcc c_begin` fails to compile at `-O1`+.

**Open.**  Lines 1948, 1951 (`-b`), 1966 (already defined), 1972-1973 (error aggregate init without braces), 1982 (unknown type size) are error/`-b` paths not tested here.
