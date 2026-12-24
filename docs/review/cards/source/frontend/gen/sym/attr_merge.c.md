# source/frontend/gen/sym/attr_merge.c

## `patch_type`

- hash: 91753b8093
- status: draft
- report: gnu89-extern-inline-replaced-body-still-inlined.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Merges a redeclaration `type` into the existing symbol `sym`: rejects redefinitions and incompatible types, completes array sizes, merges function attributes/static/inline, and keeps K&R, nonnull and c_api facts.

**Needs.**
1. A second real definition is an error, except a replaced gnu89 rewritten extern inline.
2. A replaced rewritten extern-inline definition leaves no trace of its body in the symbol (inline body).
3. Incompatible C types are an error.
4. Function attributes of both declarations are kept (noreturn, const, pure, noinline ...).
5. static/inline of the merged function are right (static from prototype, inline rule).
6. Array size from a later declaration is set without changing a shared typedef's type.
7. nonnull added by one declaration does not leak to other functions sharing a typedef'd type.
8. K&R definition and prototype keep the right parameter types for body and calls.
9. Asm-label symbol takes the C type, static only if both static.

**Checked by.**
1. attr_merge.c:378-393 (lines 386-387 reached only by e1.c)
2. NOTHING (e1.c hit)
3. attr_merge.c:420-429
4. NOTHING for attributes on a later extern declaration: 451-459 merge only for definitions, 460-471 drop the new declaration's func attrs (d2.c: const after definition lost; missed optimisation only, not a miscompile)
5. attr_merge.c:432-447, 462
6. attr_merge.c:511-518
7. attr_merge.c:241-249, 465-470
8. attr_merge.c:489-505
9. NOTHING (401-407 never ran)

**Tried.**
- a1, a3, a4, d1, d2, d4: attribute/static/inline merge across declaration orders: same.
- b1, b2: nonnull on one of two functions sharing a typedef'd type: same.
- c1: K&R definition vs prototype (char/short/float params), both orders: same.
- c3, c4: static/inline/non-static prototype mixtures: same.
- c2, b4, e3: array size completion: missed (18 of 78 lines; the array-completion lines 511-518 never ran). a2.c, e2.c: rejected (C99 extern-inline redefinition, non-static after static: tcc and asan refuse them, as they should).
- e1: gnu89 extern inline replaced by a definition: hit (the report).
- d3: asm label then C declaration: rejected by the host assembler, not tried further.

**Open.**  Lines 401-407 (asm label), 424-428 (c_api / yasc redeclaration), 439-440, 490-507 (K&R merge with knr_proto) never ran; yasc paths not reviewed.

## `merge_symattr`

- hash: 1b03ed49f9
- status: draft
- report: typedef-packed-attribute-packs-members.md, typedef-aligned-applies-to-pointer.md, typedef-aligned-overrides-variable-aligned.md, nested-auto-proto-drops-deprecated-and-attr-facts.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Merges the declaration-level `SymAttr` flags (`aligned`, `packed`, `weak`, `nodebug`, `visibility`, `vis_explicit`, `dllexport`, PE `nodecorate`, `dllimport`, `naked`, `transparent_union`, `used`) from `sa1` into `*sa`.

**Needs.**
1. Every caller only passes attributes that belong to the target declaration itself, not typedef-only attributes (`packed`, `weak`, `used`) or typedef alignments that an explicit variable `aligned(M)` or pointer/function declarator must override.
2. Taking the maximum of `aligned` (`sa1->aligned > sa->aligned`) matches C/GCC rules for every caller (redeclarations and `_Alignas` specifiers keep the strictest alignment; variable declarations with an explicit `aligned` over a typedef do not).
3. `packed`, `weak`, `nodebug`, `dllexport`, `nodecorate`, `dllimport`, `naked`, `transparent_union`, and `used` combine monotonically by bitwise OR without losing an earlier declaration's setting or leaking across unrelated declarations.
4. `visibility` picks the most constrained non-`STV_DEFAULT` visibility (`STV_INTERNAL` 1 < `STV_HIDDEN` 2 < `STV_PROTECTED` 3) and records `vis_explicit` if either declaration set it.
5. Per-symbol analysis/lifecycle flags (`addrtaken`, `nested_func`, `possibly_written`, `tu_no_readers`, `param_volatile`, `tentative`, `tu_unused`, `guard_head`, `regpair_ret`, `proto_own`, `nonnull`, `param_array`, `pure_via_sret`, `attr_facts`) and type-layout flags (`sso_be`) live on `sa` (not `sa1`), so merging `sa1` into `sa` never drops them and callers that inspect `sa` do not miss attributes merged earlier.

**Checked by.**
1. NOTHING for `btype.c:898` (`sym_to_attr`): typedef `packed` leaks into struct members and variables (`typedef-packed-attribute-packs-members.md`), and typedef `aligned` leaks onto pointers/functions (`typedef-aligned-applies-to-pointer.md`) and blocks variable `aligned(M)` (`typedef-aligned-overrides-variable-aligned.md`). `decl/declarator.c:256` (`merge_attr`), `attr_merge.c:536` (`patch_storage`), and `decl/struct.c:1301,1497` pass declaration-level `AttributeDef`s.
2. `attr_merge.c:31-32` keeps the largest `aligned` (matches redeclarations and `_Alignas`); for typedef + variable `aligned(M)`, NOTHING: `btype.c:898` + `attr_merge.c:31-32` + `attribute.c:745` keep the larger typedef alignment (`typedef-aligned-overrides-variable-aligned.md`).
3. `attr_merge.c:33-35,44-51` OR each flag into `*sa`. For typedefs (`btype.c:898`), `packed` leaks (`typedef-packed-attribute-packs-members.md`); `weak`/`used` on typedefs: NOTHING.
4. `attr_merge.c:36-43`: `STV_DEFAULT == 0`, `STV_INTERNAL == 1`, `STV_HIDDEN == 2`, `STV_PROTECTED == 3`, so `vis > sa1->visibility` selects the smaller enum value (more constrained visibility) whenever `sa1->visibility != STV_DEFAULT`.
5. `decl/decl.c:2286-2289` (`nested_auto_adopt`): NOTHING — it calls `merge_symattr(&ad->a, &s->a); s->a = ad->a;`, overwriting `s->a` with `ad->a` and dropping `s->a.attr_facts` and `s->a.addrtaken` (`nested-auto-proto-drops-deprecated-and-attr-facts.md`, compounded by `nested_auto_proto` skipping `attr_apply_decl_facts`). `decl/struct.c:1301,1497`: `struct_layout` (`struct.c:243,375,401`) reads `d->ad->a` rather than `type->ref->a`, and `merge_symattr` does not merge `sso_be`.

**Tried.**
- `out/m6.c`, `out/m6_clean.c` (verdict `o0`): `extern int g1 __attribute__((aligned(16))); int g1 __attribute__((aligned(4))) = 7;` and reverse order agree with GCC and Clang (`16 16`); `typedef int A16 __attribute__((aligned(16))); A16 g_after __attribute__((aligned(4))) = 7;`, `__attribute__((aligned(4))) A16 g_before = 9;`, and `A16 g_a1 __attribute__((aligned(1))) = 11;` print `16 7 16 9 16 11` on tcc -O0 vs `4 7 4 9 1 11` on hosts (`typedef-aligned-overrides-variable-aligned.md`).
- `out/p4.c` (verdict `same`): `struct S_var { char c; A16 x __attribute__((aligned(4))); };` matches hosts (`offsetof == 16`, `sizeof == 32`).
- `out/m7.c` (verdict `same`): `#pragma GCC visibility` combinations (`protected`+`hidden`, `internal`+`protected`, `hidden`+`visibility("default")`), `transparent_union`, `weak`, `used`, `nodebug` compile and execute identically.
- `out/m5.c` (verdict `o0`): `auto int f(int x) __attribute__((deprecated));` loses both `-Wdeprecated-declarations` warnings (`nested-auto-proto-drops-deprecated-and-attr-facts.md`). `out/m8.c` (verdict `same`): `auto` nested function called indirectly before definition prints `11 12`.
- `out/m1.c` (verdict `unclean`): hosts themselves disagree on forward-declared `struct __attribute__((packed)) S1;` / `aligned(16)` (clang applies them to the later definition, gcc ignores them). `out/m2.c` (verdict `same`): `scalar_storage_order("big-endian")` on a forward `struct` declaration matches little-endian hosts (clang ignores `scalar_storage_order`; gcc ignores it on forward decls).

**Open.**
Whether `typedef` with `weak`, `visibility`, `used`, or `naked` triggers a detectable miscompile or link difference when referenced in a single TU.

## `merge_funcattr`

- hash: 1eea4dc74a
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Merges calling-convention/parameter counts (if unset in `fa`) and additive function attributes (`alwinl`, `noreturn`, `ctor`, `dtor`, `pure`, `leaf`, `sys_decl`, `const`, `noinline`, `no_instrument`) from `fa1` into `fa`, omitting `func_rewritten_extern_inline`.

**Needs.**
1. `func_call`, `func_type`, `func_args` only fill when zero in `fa`.
2. `func_rewritten_extern_inline` must not propagate across redeclarations.

**Checked by.**
1. attr_merge.c:55-60 guard with `&& !fa->func_*`.
2. attr_merge.c:81-83 intentionally omit `func_rewritten_extern_inline`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 17 of 28 lines of merge_funcattr ran; not: 56-68, 72-76, 80.

**Open.** Nothing.

## `merge_attr`

- hash: 93943aff9b
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Merges `SymAttr`, `FuncAttr`, and declarator attributes (`section`, `alias_target`, `asm_label`, `attr_mode`, `attr_unused`, `vector_size`) from `ad1` into `ad`.

**Needs.**
1. Calls `merge_symattr` and `merge_funcattr`, then overwrites non-zero field attributes and ORs `attr_unused`.

**Checked by.**
1. attr_merge.c:89-102 delegate to `merge_symattr`/`merge_funcattr` and update fields.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.** Nothing.

## `dp_loc`

- hash: 0a060cd8de
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Looks up or inserts the open-addressed `DeclPlace` hash entry for token identifier `v` in `dp_locs`, growing and rehashing when load exceeds 50%.

**Needs.**
1. Never called with `v == 0` (used as empty-slot sentinel).
2. Rehashes and frees `old` before retrying `dp_loc(v, add)` when `2 * (dp_n + 1) > dp_cap`.

**Checked by.**
1. Caller `decl_place_here` at line 182 rejects `v <= 0`.
2. attr_merge.c:144-160 double `dp_cap`, reinsert non-zero entries, free `old`, and tail-recurse once.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 15 of 30 lines of dp_loc ran; not: 131, 136, 143, 146-159.

**Open.** Nothing.

## `decl_place_here`

- hash: 3e22d3bbd3
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Records the file and source line of the current file-scope declaration of `v`, shifting any prior distinct location into `dp_prev_*` for conflict diagnostics.

**Needs.**
1. Ignores synthetic `':'` files (`:asm:`, `:paste:`), local scope, anonymous/struct/field tokens, and non-positive lines.
2. Re-visiting the exact same `(fn, line)` must not clobber `dp_prev_*`.

**Checked by.**
1. attr_merge.c:180-187 walk past `:` buffers and check `!f || local_scope || v <= 0 || ... || line <= 0 || !fn`.
2. attr_merge.c:189-192 return early when unchanged and save prior `l` into `dp_prev_*`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 15 of 17 lines of decl_place_here ran; not: 181, 187.

**Open.** Nothing.

## `decl_place_free`

- hash: 8b986784c8
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Frees the `dp_locs` table and resets all declaration-location tracking state at end of compilation unit.

**Needs.**
1. Frees `dp_locs` and zeroes pointers and counters (`dp_locs`, `dp_prev_file`, `dp_prev_v`, `dp_prev_line`, `dp_n`, `dp_cap`).

**Checked by.**
1. attr_merge.c:199-203 reset all six globals.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 7 of 7 lines of decl_place_free ran.

**Open.** Nothing.

## `tcc_note_prev_decl`

- hash: 2d34d57f17
- status: draft
- report: none
- by: Antigravity
- kind: reports

**Says.** Arms `tcc_fixit_next` / `tcc_fixit_next_at` with `"previous declaration of '<name>' was here"` pointing at `(dp_prev_file, dp_prev_line)` when matching `v`.

**Needs.**
1. Emits nothing if `dp_prev_v != v || dp_prev_line <= 0 || !dp_prev_file`.
2. Static buffer `prev_note` remains valid until immediately following `tcc_error`.

**Checked by.**
1. attr_merge.c:213-214 guard `dp_prev_*`.
2. attr_merge.c:212,215-217 use static `char prev_note[128]` with `snprintf` and pass before `tcc_error`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.** Nothing.

## `param_nonnull_missing`

- hash: c4418a4b2f
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Returns 1 iff any pointer parameter of function type `dst` lacks `nonnull` while the positional parameter of `src` has it.

**Needs.**
1. Walks both parameter chains with `sym_first(...)` so spilled parameter lists are reloaded safely.

**Checked by.**
1. attr_merge.c:223-226 call `sym_first(dst)` / `sym_first(src)` and check `s->a.nonnull && !d->a.nonnull && (d->type.t & VT_BTYPE) == VT_PTR`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 6 of 6 lines of param_nonnull_missing ran.

**Open.** Nothing.

## `param_nonnull_or`

- hash: c7c604e371
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Copies `a.nonnull` bits positionally from `src`'s parameters to `dst`'s pointer parameters.

**Needs.**
1. Uses `sym_first(...)` and checks `(d->type.t & VT_BTYPE) == VT_PTR` before writing `d->a.nonnull = 1`.

**Checked by.**
1. attr_merge.c:232-235 iterate with `sym_first` and guard `VT_PTR`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 6 of 6 lines of param_nonnull_or ran.

**Open.** Nothing.

## `param_nonnull_merge`

- hash: acbe020c68
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Propagates positional `nonnull` parameter attributes between `old_ref` and `new_ref` without mutating shared typedef function types.

**Needs.**
1. Returns early if either ref is NULL or `old_ref == new_ref`.
2. Only mutates `new_ref` when `new_ref == patch_own_functype` and `old_ref` when `old_ref->a.proto_own` is set.

**Checked by.**
1. attr_merge.c:243-244 guard NULL/equal refs.
2. attr_merge.c:245-248 check `patch_own_functype` and `proto_own` before `param_nonnull_or`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 6 of 7 lines of param_nonnull_merge ran; not: 244.

**Open.** Nothing.

## `yasc_level_diff`

- hash: 2ad6a54973
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Compares two `CType` pointer/handle levels for mismatched checked yasc qualifiers (`owned`/`view`, `?`, `out`, `in`/`inout`, `drop`, `takes`, `restrict`, `borrows`), returning a human-readable difference or NULL.

**Needs.**
1. Ignores pairs where either side has neither `YASC_OWNED` nor `YASC_VIEW` (regular C) or either is `YASC_UNCHECKED`.
2. Checks `in / inout` constness on `VT_PTR` `YASC_VIEW` targets after ownership/nullable/`out` bits.

**Checked by.**
1. attr_merge.c:259-260 check both have `OWNED|VIEW` and neither has `YASC_UNCHECKED`.
2. attr_merge.c:269-271 check `(a->t & ...) == VT_PTR` and `ref->type.t & VT_CONSTANT`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): compiled cleanly (not executed in default probe).

**Open.** Nothing.

## `yasc_contract_diff`

- hash: 70a4ce6bae
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Walks up to 8 nested `VT_PTR` levels of two declared types returning the first `yasc_level_diff` mismatch or NULL.

**Needs.**
1. Stops cleanly when either level stops being a valid `VT_PTR` with non-NULL `ref`, and caps depth at 8.

**Checked by.**
1. attr_merge.c:287-295 bound loop at `< 8` and guard `(t & (VT_BTYPE | VT_ARRAY)) != VT_PTR || !ref`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): compiled cleanly (not executed in default probe).

**Open.** Nothing.

## `yasc_redecl_check`

- hash: 7913fbd4eb
- status: draft
- report: none
- by: Antigravity
- kind: reports

**Says.** Verifies that a redeclaration or definition of function `sym` preserves the return and per-parameter yasc contracts (`borrows`, `?out`/`out`, `takes(..., ok:)`, `? borrows(...) :`).

**Needs.**
1. Skips when `!o || !n || o == n`.
2. Only checks `?out`/`out` mismatch when both params came from yasc (`!((po->yasc | pn->yasc) & YASC_PARAM_C)`).

**Checked by.**
1. attr_merge.c:307-308 check `!o || !n || o == n`.
2. attr_merge.c:312-317 check `YASC_PARAM_C`, `YASC_PARAM_OUTMAYBE`, `YASC_PARAM_OK0|OKGE`, and `YASC_PARAM_SEL`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): compiled cleanly (not executed in default probe).

**Open.** Nothing.

## `yasc_c_param_note`

- hash: 3ff87645a6
- status: draft
- report: none
- by: Antigravity
- kind: reports

**Says.** Attaches a `tcc_note_next` hint when a yasc `in` (const view) parameter conflicts with an earlier regular-C non-const pointer prototype.

**Needs.**
1. Checks only `VT_PTR` pairs with matching base/struct pointee type where `a` has no `YASC_OWNED|VIEW`, `b` has `YASC_VIEW`, and `b`'s pointee is `VT_CONSTANT` while `a`'s is not.

**Checked by.**
1. attr_merge.c:343-351 enforce all three guards before setting `tcc_note_next`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): compiled cleanly (not executed in default probe).

**Open.** Nothing.

## `patch_storage`

- hash: ecbe34bdef
- status: draft
- report: none
- by: Antigravity
- kind: reports

**Says.** Merges a new declaration (`type`, `ad`) onto existing symbol `sym`, validating type/DLL compatibility, regpair contract, attributes, `asm_label`, and ELF storage.

**Needs.**
1. Calls `patch_type` when `type != NULL`, then `merge_symattr(&sym->a, &ad->a)`, `gfunc_regpair_check_redecl(sym)`, `asm_label`, and `update_storage`.

**Checked by.**
1. attr_merge.c:527-542 call each step in order.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 8 of 9 lines of patch_storage ran; not: 541.

**Open.** Nothing.

## `sym_copy`

- hash: 85b7e5f23f
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Duplicates `Sym *s0` onto stack `*ps` and links named identifiers (`v < SYM_FIRST_ANOM`) onto the identifier lookup chain (unparking if parked).

**Needs.**
1. Unparks `table_ident[s->v - TOK_IDENT]` before linking `prev_tok` when `SYM_IS_PARKED`.

**Checked by.**
1. attr_merge.c:551-557 check `v < SYM_FIRST_ANOM` and `SYM_IS_PARKED` -> `sym_unpark`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 8 of 9 lines of sym_copy ran; not: 554.

**Open.** Nothing.

## `sym_copy_ref`

- hash: 0fb0a6a823
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Deep-copies local `type.ref` chains for functions, pointers, and local structs onto persistent stack `*ps` while keeping non-local structs and VLA `vla_array_str` intact.

**Needs.**
1. Reloads spilled function parameter chains via `sym_first(*sp)` before traversing `next`.
2. Keeps global struct references uncopied (`!s->sym_scope`) so type pointer identity stays intact.
3. Breaks immediately after copying the first field when `VT_VLA` so `next`/`vla_array_str` union is not traversed or overwritten.

**Checked by.**
1. attr_merge.c:576-577 call `sym_first(*sp)` for `VT_FUNC`.
2. attr_merge.c:583-588 preserve `!s->sym_scope` structs verbatim.
3. attr_merge.c:574,595-602 handle `is_vla` break cleanly.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.** Nothing.

## `external_sym`

- hash: 7969800142
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Finds or creates a file-scope symbol for external `v`, tracks system-header globals and declaration locations, copies local `type.ref`s to `global_stack`, and pushes a block-scope copy onto `local_stack` for variables.

**Needs.**
1. Skips local-scope shadows (`while (s && s->sym_scope) s = s->prev_tok`) when locating the global declaration.
2. Marks `sys_globals` bitset when a file-scope non-function is declared in a `sys` header (`tcc_realloc` zero-initializing only newly grown bytes).
3. Copies block-scope non-function `extern` onto `local_stack` while leaving global representation on `global_stack`.

**Checked by.**
1. attr_merge.c:614-615 walk `prev_tok` until `sym_scope == 0`.
2. attr_merge.c:627-634 grow and zero-initialize `sys_globals` before setting bit.
3. attr_merge.c:654-655,662-663 separate global/local stacks.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 19 of 29 lines of external_sym ran; not: 615, 623, 626-634, 655.

**Open.** Open report `global-init-ignores-write-through-block-extern.md` covers optimizer handling of writes through block-scope `extern` copies.

## `find_global_alias_target_sym`

- hash: 66bd813772
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Looks up a file-scope symbol matching `target_tok`, first by identifier chain (`sym_scope == 0`), then by `asm_label == target_tok` along `global_stack`.

**Needs.**
1. Skips local-scope declarations on both `sym_find` chain and `global_stack` walk.

**Checked by.**
1. attr_merge.c:671-681 enforce `sym_scope == 0` in both loops.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 5 of 10 lines of find_global_alias_target_sym ran; not: 673, 677-680, 683.

**Open.** Nothing.

## `canonical_global_sym`

- hash: e5945ac9ca
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Resolves a global variable `Sym` (e.g. a block-scope `extern` copy) to the outermost file-scope `Sym` sharing its token, ELF index `c`, and `type.t`.

**Needs.**
1. Requires `sym && sym->c > 0` and valid named token in `table_ident` (unparked).
2. Matches `p->c == sym->c && p->sym_scope == 0 && p->type.t == sym->type.t`.

**Checked by.**
1. attr_merge.c:694-703 check guards and walk `prev_tok` to find outermost matching `Sym`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 10 of 11 lines of canonical_global_sym ran; not: 698.

**Open.** Open report `dead-global-stores-split-undefined-extern.md` notes `sym->c <= 0` undefined externs lack an ELF index `c`, so block-scope copies are not canonicalized here before `c` is assigned.

## `resolve_alias_symbol`

- hash: 3ab9247e87
- status: draft
- report: none
- by: Antigravity
- kind: reports

**Says.** Resolves `__attribute__((alias))` `alias_sym` to `target_tok`'s defined ELF symbol (or its r0/r1 AAPCS adapter) via `put_extern_sym2`, optionally reporting an error if unresolved.

**Needs.**
1. Direct self-alias `target_sym == alias_sym` errors immediately.
2. Uses `gfunc_regpair_address_sym` so aliases of r0/r1 internal functions bind to their `.aapcs` adapter.
3. Requires defined target (`c > 0`, `esym && st_shndx != SHN_UNDEF`) before emitting alias ELF symbol.

**Checked by.**
1. attr_merge.c:712-713 reject self-cycle.
2. attr_merge.c:715 calls `gfunc_regpair_address_sym`.
3. attr_merge.c:716-723 verify `esym` and `SHN_UNDEF` before `put_extern_sym2`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 13 of 16 lines of resolve_alias_symbol ran; not: 713, 726, 734.

**Open.** Note: multi-hop alias cycles (`f -> g -> f`) are not detected as cycles at line 712 and instead fail in `resolve_pending_aliases` as aliased to undefined symbol; open report `alias-of-tentative-variable-is-a-new-object.md` relates to tentative alias timing.

## `queue_alias_symbol`

- hash: 0aad884829
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Appends `(alias_sym, target_tok)` to the module-level `pending_aliases` dynamic array.

**Needs.**
1. Grows `pending_aliases` via `tcc_realloc` and increments `nb_pending_aliases`.

**Checked by.**
1. attr_merge.c:736-739 reallocate and store entry.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 6 of 6 lines of queue_alias_symbol ran.

**Open.** Nothing.

## `apply_alias_attribute`

- hash: d508546cfc
- status: draft
- report: none
- by: Antigravity
- kind: reports

**Says.** Records an `alias(target_tok)` attribute on `alias_sym`, rejecting `REGPAIR_RET_YES` conflicts, marking target used for unused-warnings, and resolving now or queueing in `pending_aliases`.

**Needs.**
1. Rejects symbols already fixed to `REGPAIR_RET_YES` and locks `REGPAIR_RET_UNKNOWN` to `REGPAIR_RET_NO`.
2. Notifies `unused_alias_target` before resolution.

**Checked by.**
1. attr_merge.c:747-750 validate and set `regpair_ret`.
2. attr_merge.c:751-753 call `unused_alias_target` and resolve or queue.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 8 of 9 lines of apply_alias_attribute ran; not: 753.

**Open.** Nothing.

## `mark_pending_alias_targets_used`

- hash: 2fb88da66c
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Sets `target->a.used = 1` on every target found for queued `pending_aliases` so `prune_unused_statics` keeps them.

**Needs.**
1. Null-checks `find_global_alias_target_sym` result before setting `used`.

**Checked by.**
1. attr_merge.c:762-764 check `if (target)`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 6 of 6 lines of mark_pending_alias_targets_used ran.

**Open.** Nothing.

## `regpair_adapt_pending_aliases`

- hash: 425da2c05b
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Ensures AAPCS `.aapcs` adapters for r0/r1 pending alias targets exist and are marked `used = 1` before `gfunc_regpair_emit_adapters`.

**Needs.**
1. Only marks `adapter->a.used = 1` when `adapter && adapter != target`.

**Checked by.**
1. attr_merge.c:775-778 retrieve `adapter` and guard `adapter && adapter != target`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 6 of 7 lines of regpair_adapt_pending_aliases ran; not: 783.

**Open.** Open report `alias-of-static-inline-never-emitted.md` covers static inline targets whose calls were all inlined before emission.

## `is_pending_alias_target`

- hash: 674bf16787
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Returns 1 iff `sym` matches the target symbol of any still-pending alias in `pending_aliases`.

**Needs.**
1. Scans `0 .. nb_pending_aliases - 1` comparing resolved target pointers to `sym`.

**Checked by.**
1. attr_merge.c:786-789 loop cleanly and return 1 on match.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.** Nothing.

## `resolve_pending_aliases`

- hash: 19571b254d
- status: draft
- report: none
- by: Antigravity
- kind: fact

**Says.** Iteratively resolves chained `pending_aliases` to a fixed point, emits errors for any still-unresolved aliases, and frees the `pending_aliases` buffer.

**Needs.**
1. Compacts unresolved entries in-place per pass and stops when `!progress || nb_pending_aliases == 0`.
2. Calls `resolve_alias_symbol(..., 1)` on leftovers and resets globals after `tcc_free`.

**Checked by.**
1. attr_merge.c:796-812 run compacting fixed-point loop.
2. attr_merge.c:814-819 report errors and reset globals.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 13 of 15 lines of resolve_pending_aliases ran; not: 813, 820.

**Open.** Nothing.
