# source/frontend/gen/nested/nested.c

## `find_nested_func_by_sym`

- hash: bf0a9736aa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear lookup of the NestedFunc whose sym is `sym`, NULL if none.

**Needs.**  1. each nested function has its own Sym (nested_func_sym: one NestedFunc per Sym)

**Checked by.**  1. decl.c: nested_func_sym (fresh Sym per definition, bypasses external_sym)

**Tried.**  none (a.c-d.c ran it, all same)

**Open.**  nothing

## `nested_chain_level`

- hash: 9d6495b5db
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Returns 0 when callee is our child (or no current nested function), else cur_depth - callee_depth + 1 = the number of frames to walk up from our incoming chain.

**Needs.**  1. callee is visible from cur, so it is a child of cur or of one of cur's ancestors (or cur itself)
2. parent_nf chains are correct (set at creation, decl.c nested_func_sym)
3. callee deeper than cur but not our child gives 0 only when unreachable

**Checked by.**  1. name binding (nested_link/def_vis) only exposes children of ancestors; visibility is not rechecked here
2. decl.c:2269 `nf->parent_nf = current_nested_func`
3. NOTHING (unreachable by scoping)

**Tried.**  a.c: 3-level nesting, calls and trampolines to parent, uncle and great-uncle, recursion, self-call via sibling: all matched gcc at every level.

**Open.**  nothing

## `nested_call_begin`

- hash: 73a96ce012
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Increments `nf->nb_real_calls` (returning `nf` via `*nf_out`) when `fs` is a nested function with active IR, and returns the `SET_CHAIN` nesting level (`-1` when no static chain is needed).

**Needs.**
1. Direct calls to nested functions (including `auto` forward-declared ones and `__attribute__((cleanup(fn)))` handlers) have `fs && fs->a.nested_func` set and find `nf` in `tcc_state->nested_funcs`; indirect calls through trampolines clear `vtop->sym` and need no `SET_CHAIN`.
2. Every emitted call (`FUNCCALL*`) increments `nf->nb_real_calls` and every inlined/const-evaluated call decrements it, so `gen_function` never clears `addrtaken` on captures while a real call survives.
3. `nested_chain_level(nf)` returns the exact chain-walk depth (`0` for child or top-level caller, `k >= 1` for sibling/ancestor calls), and on ARM level `1` is kept (not converted to `-1`) because ARM passes the chain in `r10`/`ip`.
4. `nf_out` may be NULL (`cleanup.c:326`).

**Checked by.**
1. `nested.c:66-68`, `decl.c:2250, 2272, 2289` (`nested_auto_proto`), `call.c:1558`, `nested.c:141` (`setup_nested_func_trampoline` clears `vtop->sym`), `cleanup.c:326`.
2. `nested.c:69-70`; `call.c:2332-2333` and `call.c:2929-2930` decrement `nb_real_calls` when folded or inlined; `cleanup.c:80` prevents inlining nested cleanup handlers. (`NOEVAL_WANTED` at `call.c:3335` conservatively leaves `nb_real_calls` incremented.)
3. `nested.c:71-76`, `nested_chain_level` (`nested.c:44-55`), and `#ifdef TCC_TARGET_X86_64` at `72-76`.
4. `nested.c:78-79` (`if (nf_out)`).

**Tried.**
- 1-4: `out/nest_calls2.c` (parent->sibling, sibling->sibling, sibling->auto-fwd, grandchild->sibling, self-recursion, inlined child, and `cleanup(nested)`; 11 of 11 lines ran, `same`, matches GCC output `49`) and `out/nest_env_full.c` (11 of 11 lines ran, `same`).

**Open.** Nothing.

## `nested_emit_set_chain`

- hash: 0031733662
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Emits TCCIR_OP_SET_CHAIN with a constant level unless level < 0.

**Needs.**  1. emitted immediately before the FUNCCALL, with no intervening call that would clobber R10
2. level equals what nested_call_begin returned

**Checked by.**  1. call.c lines 3343/3379: emission right before tcc_ir_put FUNCCALL*
2. call.c: same variable set_chain_level

**Tried.**  a.c, b.c: nested calls with arguments that are themselves nested calls (g3 args) matched.

**Open.**  argument expressions containing nested calls evaluated between begin and emit: only a.c's simple form tried.

## `setup_nested_func_trampoline`

- hash: 7ea3972e3f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Allocates a 16-byte frame block, emits INIT_CHAIN_SLOT with slot offset*256+chain level, and turns vtop into the trampoline address (a temp vreg).

**Needs.**  1. nf exists and is not check_only
2. loc is aligned and the slot not overlapped by later locals (nested_tramp_floor)
3. no emission under NOEVAL or without ir, but trampoline_needed still set
4. packed level same as nested_chain_level used for calls

**Checked by.**  1. lines 105-106
2. line 115 and 117
3. line 109
4. line 128 uses nested_chain_level(nf)

**Tried.**  a.c: address of g1/g2/g3 from three depths, d.c: sizeof(&g), dead ternary: matched gcc.

**Open.**  loc offset with VLAs / alloca after the slot, 256 packing for frames > 8M not tried.

## `nested_track_captured_sym`

- hash: 0e2b2863e3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes the Sym on captured_var_syms via s->prev.

**Needs.**  1. s->prev is not used by someone else while the Sym is on the list

**Checked by.**  NOTHING (Sym made in primary.c:2105 is fresh)

**Tried.**  a.c ran it

**Open.**  nothing

## `free_captured_sym_facts`

- hash: 7c9f24dfde
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees facts of every tracked captured Sym and resets the list.

**Needs.**  1. list not cyclic / Syms alive

**Checked by.**  1. built by nested_track_captured_sym only

**Tried.**  a.c ran it

**Open.**  nothing

## `nested_link`

- hash: f5ec951258
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes `s` as the identifier's current binding and records it.

**Needs.**  1. the token's sym_identifier is not parked after the call
2. nested_unlink later undoes in LIFO order

**Checked by.**  1. lines 230-231
2. nested_unlink_to pops last first

**Tried.**  a.c-d.c

**Open.**  nothing

## `nested_unlink`

- hash: 1cf120045d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Removes s from its identifier's binding chain and clears its fields.

**Needs.**  1. s is in the chain before a parked entry

**Checked by.**  1. line 243 stops at parked; line 245 guards a miss

**Tried.**  a.c-d.c

**Open.**  nothing

## `nested_unlink_to`

- hash: 8803205408
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Unlinks recorded links back to size mark.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  nothing

**Open.**  nothing

## `nested_linked_since`

- hash: df66839ec0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if s is linked at index >= mark.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  nothing

**Open.**  nothing

## `nested_func_index_of`

- hash: 50f24fcdd3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Like find_nested_func_by_sym from index `from`.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  out/e.c (verifier, stated output 12100: a block prototype `int g(int);` hides an outer nested g; a sibling h defined between the prototype and the inner g's definition calls the inner g): same at every level, 4 of 5 lines.

**Open.**  nothing

## `nested_define`

- hash: 6e5f82de2b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Links the nested function's name, then records for the earlier uncompiled nested functions the Sym this definition makes visible (def_vis), and snapshots current links.

**Needs.**  1. an earlier uncompiled nested function sees this definition only if the definition's block encloses its definition and the name is a prototype of it
2. a prototype hiding an outer entry replaces it exactly when the old entry is not a nested function from first_nf on
3. a nested function defined after use is not visible to the body of an earlier sibling (gcc)

**Checked by.**  1. line 281 (v and scope equality), 287 (compiled); scope check is level equality only
2. line 294
3. NOTHING beyond b.c's case

**Tried.**  b.c t1/t5 (later definition after use of a global with the same name), c.c: sibling and inner-block cases matched gcc. Lines 283-295 ran only partially: gcc rejects the non-auto prototype followed by definition, so no reference exists.

**Open.**  out/e.c (verifier, stated output 12100: a block prototype `int g(int);` hides an outer nested g; a sibling h defined between the prototype and the inner g's definition calls the inner g) ran 20 of 22 lines (all but 288 and 293, the compiled skip and a new def_vis entry), same; with that stated output as the reference only.

## `nested_note_block_proto`

- hash: bafe36b5da
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a block-scope function prototype (name, scope, nested function count).

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  c.c ran it

**Open.**  nothing

## `nested_auto_declare`

- hash: 593262ac93
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Links the name of an `auto` forward declaration and records it.

**Needs.**  1. nested_define later finds it linked

**Checked by.**  line 276 (nested_linked_since)

**Tried.**  b.c t2/t4

**Open.**  nothing

## `nested_auto_find`

- hash: 0eb63f754b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the pending `auto` prototype of token v declared in the current block, or NULL.

**Needs.**  1. only entries of the current local_scope match (a same-named proto of an outer or inner block is a different function)
2. entries are removed once defined or when their block ends

**Checked by.**  1. line 318 (level == local_scope)
2. nested_auto_defined (326-329), nested_scope_end (349-350)

**Tried.**  p1, p2, p4: same-named protos in nested/sibling blocks adopt the right function.

**Open.**  nothing

## `nested_auto_defined`

- hash: a5fcfd74ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Removes nf's entry from the pending-auto list, keeping order.

**Needs.**  1. order by level is kept (scope_end pops from the end)
2. size-i-1 elements moved is in range

**Checked by.**  1. memmove of the tail (328)
2. 328

**Tried.**  p1, p2, p4: middle removal then later defs.

**Open.**  nothing

## `nested_auto_check`

- hash: 6013232344
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Errors for every pending auto prototype of level >= given level at block end.

**Needs.**  1. runs before nested_scope_end drops the entries
2. level compare uses same numbering as find

**Checked by.**  1. block.c: 120 before 121
2. line 338

**Tried.**  p3: diagnostic emitted for an undefined auto proto.

**Open.**  nothing; error-recovery paths (recover.c calls scope_end without check) not probed

## `nested_scope_end`

- hash: 25ee201b68
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Unbinds nested links, protos and autos of levels >= level, popping from the vector ends.

**Needs.**  1. vectors are ordered by non-decreasing level
2. level-0 links are kept

**Checked by.**  1. push order follows scope nesting; line 344-345, 347, 349
2. line 345

**Tried.**  p1-p4 blocks nested.

**Open.**  nothing

## `nested_names_reset`

- hash: eb0f571afc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Clears nested-name bindings at the start of a file-scope function.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `nested_names_free`

- hash: 4237a8b423
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the three name vectors at state teardown.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `nested_table_grow`

- hash: 433c6f3739
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the new capacity (doubling, initial 8) when n has reached *cap, else 0.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `nested_capture_add`

- hash: f96f9a72ab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Grows the five capture arrays together and returns the new index.

**Needs.**  1. all five arrays share cap_captured
2. realloc results non-NULL (tcc_realloc aborts)

**Checked by.**  1. lines 386-390 all resized under the same cap
2. tcc_realloc

**Tried.**  p1: 18 captures (grow 8 to 16 to 32).

**Open.**  nothing

## `nested_parent_typedef_add`

- hash: 80687d5992
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends a typedef to the parent's table, growing it.

**Needs.**  1. both arrays resized with the same cap
2. index < capacity after grow

**Checked by.**  1. 400-401
2. nested_table_grow

**Tried.**  p1: 10 typedefs.

**Open.**  nothing

## `nested_parent_enum_add`

- hash: 84ee08ce4c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends an enumerator to the parent's table, growing it.

**Needs.**  1. three arrays resized together
2. index < capacity

**Checked by.**  1. 413-415
2. nested_table_grow

**Tried.**  p1: 17 enumerators.

**Open.**  nothing

## `nested_parent_static_add`

- hash: 2ddfc0d24f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends a static sym to the parent's table.

**Needs.**  1. index < capacity

**Checked by.**  1. nested_table_grow

**Tried.**  p1: 17 statics.

**Open.**  nothing

## `nested_parent_tag_add`

- hash: c84e2484fe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends a struct tag sym to the parent's table.

**Needs.**  1. index < capacity

**Checked by.**  1. nested_table_grow

**Tried.**  p1: 9 tags.

**Open.**  nothing

## `nested_func_release`

- hash: fa0aaf657a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees all tables and the saved body of a NestedFunc and resets counts.

**Needs.**  1. every owned allocation freed and pointer nulled (reuse via nested_func_slot memsets after)
2. no cap left stale

**Checked by.**  1. lines 443-474 cover func_str, def_vis, captured_*, typedef, enum, static, tag tables
2. caps zeroed 456, 461, 468, 471, 474

**Tried.**  p1: runs (33/34 lines).

**Open.**  not checked for a field of NestedFunc added elsewhere (addr_label_syms, idents) that is not freed here

## `nested_ident_link`

- hash: c2155150ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes s at the head of its identifier chain, unparking first.

**Needs.**  1. a parked head is unparked before being chained
2. s->v is an ident token

**Checked by.**  1. 496-497
2. caller nested.c:536 range test

**Tried.**  n/a (no NOTHING)

**Open.**  nothing

## `nested_env_unlink`

- hash: cf79c4d48d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Undoes what nested_env_enter bound, in reverse order, idempotently.

**Needs.**  1. reverse order of binding
2. only unlink a binding still at the head
3. the tag/static previous heads saved at enter are restored
4. addr labels restored

**Checked by.**  1. loops 587, 594, 602 descend
2. 591, 598, 606, 613
3. 592, 600
4. 613-614

**Tried.**  p1: tags, statics, idents unlinked (23/26 lines). Label lines 612-614 not run.

**Open.**  address-label path (612-614) not exercised

## `nested_env_leave`

- hash: d10fd08820
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Ends a nested body's environment: unbinds what enter bound, frees the typedef/enum copies and the three owned arrays, and resets the env.

**Needs.**
1. Bindings are undone before the storage Syms are freed (no ident chain points at a freed Sym).
2. The Sym chain via ->prev is intact and freed once.
3. idents/static_prev/tag_prev are owned and allocated by nested_env_enter (tcc_free(NULL) is fine).
4. The env is not used after leave (nested_env restored).

**Checked by.**
1. 620: nested_env_unlink first (nested.c: nested_env_unlink, live flag makes it idempotent).
2. 621-626 walks storage by prev; nested.c: nested_env_enter builds it.
3. 628-631 free and NULL the pointers.
4. 771-772: the caller restores nested_env right after.

**Tried.**  p3.c, p4.c (nested in nested with typedef, enum, struct tag, static): all lines ran, output correct.

**Open.**  A parked Sym on the ident chain at unlink time was not examined.

## `nested_record_inherited`

- hash: a7044ae689
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  For a nested function defined inside a nested body, records the parent's typedefs, enum constants, statics and struct tags that are still visible there.

**Needs.**
1. Only names the body still sees (not shadowed) are recorded.
2. The env is live (body still being parsed) so the bindings are in place.
3. Tag syms are still valid (identifier index in range, head equals the tag).
4. Duplicates are not added twice.

**Checked by.**
1. 646 (sym_find(s->v) != s), 656 and 663 (tag head).
2. 641: !e->live returns.
3. 663.
4. NOTHING: an entry also found by the decl.c local_stack walk can be added twice; the added tables just hold both, same value.

**Tried.**  p3.c, p4.c: three-level nesting with typedef/enum/struct, and a shadowing local (E2, block typedef); output correct at all levels. Duplicates give identical entries, no effect seen.

**Open.**  The shadowed-name skip (647 continue) was not reached by any program. (Verifier: the statics path 653-658 did run, in p3.c; p4.c skipped 655-657.)

## `prescan_vla_param_captured_vars`

- hash: 3895471f58
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Scans a nested function's VLA parameter dimension token streams (inner vla_array_str, outer vla_param_exprs) and records parent locals they name as captures.

**Needs.**
1. Every parent local named in any VLA dimension of any parameter is captured.
2. The dimension chain is walked completely (pointer-to-array nesting).
3. The vla_param_exprs entry is matched to this parameter.
4. A captured variable is marked address-taken so the parent keeps it in memory.
5. Only direct pointer-typed parameters are considered.

**Checked by.**
1. 1223-1224 and 1232-1236 call prescan_token_buf_for_captures.
2. 1217-1230 loop follows type.ref while VT_VLA.
3. 1234 compares param to arg->type.ref.
4. nested.c: prescan_token_buf_for_captures 1178-1181.
5. 1214: only VT_PTR; a non-array pointer cannot carry VLA dims. Nothing guarantees a VLA reached through a typedef or a struct-free pointer-to-pointer-to-array is covered (line 1214 covers only the first level).

**Tried.**  p1.c (2-D VLA param with two captured locals), p2.c (outer dimension `rows` and inner `w`, parent's w changed after the call): correct at all levels. Reaching a pointer-to-pointer-to-VLA was not tried.

**Open.**  Walk at 1217 follows only VT_VLA chains; a non-VLA array of VLA, or typedef'd VLA param types, not tried.

## `compile_nested_functions`

- hash: bcab22bc9c
- status: draft
- report: nested-parent-static-redeclared-by-param.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Compiles each pending nested function of a parent after the parent's IR is done, saving and restoring the parent's compiler state around the bodies and binding the parent's names for each.

**Needs.**
1. Every parent global the codegen touches (loc, rsym, scopes, labels, temp locals, section, switch, debug info, ir) is restored after the bodies.
2. Each body sees exactly the names the definition saw (typedefs, enums, statics, tags, earlier nested functions, address-taken labels) and they are unbound afterwards.
3. A bound parent name sits below every scope of the body, so the body's own parameters and locals may reuse it.
4. A nested function is compiled once, also when gen_function recurses into compile_nested_functions (multi-level nesting, siblings).
5. nested_env is right on each exit (early return, recursion), and nb_nested_funcs ends 0 only when all bodies are compiled.
6. ind / cur_text_section continue at the end of the emitted nested code.
7. The body's token string is owned and freed once.

**Checked by.**
1. lines 691-714 saved, 792-816 restored
2. nested_env_enter/unlink (lines 764-771); hold for typedefs, enums, tags, functions
3. NOTHING for statics (nested_env_enter 557-562 leaves sym_scope of the parent's static): bug nested-parent-static-redeclared-by-param.md
4. line 761 (compiled flag), 726
5. lines 678-680, 772, 822; no test that inner call leaving nb_nested_funcs = 0 hides siblings (n1, n3 passed)
6. line 777-778
7. lines 745-747, 783

**Tried.**  
- n1.c: nested in nested plus sibling, captured params: same.
- n2.c: parent typedef, enum, static, struct tag used by two siblings: same.
- n3.c: recursion, nested calling siblings, second parent function: same.
- n4.c: three-level nesting across two parents with a global: same.
- m1.c: nested function shadowing a global defined after an earlier sibling, block typedef shadow: same.
- r1.c, r3.c: parameter/local named like a parent static: error (new bug). r2.c (inner block) and r4.c (nested function name) same.
- m2.c: also error (same cause, local `st`); m3.c, m4.c: not valid for gcc (static redeclare, label &&L from nested): not judged.

**Open.**  GNU address-taken labels (nb_addr_labels path), trampolines (nested_tramp_floor) and debug state with -g are not exercised; the judged programs reached 83 of 85 lines (684 and 752 never ran).

## `prescan_captured_vars`

- hash: 196db84df7
- status: draft
- report: nested-sizeof-parent-vla-garbage.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Scans a nested function's saved tokens, marks every parent local or parameter it names as address-taken, and records it (and parent-captured vars, `__label__` gotos and `&&label`s) in the NestedFunc's capture tables.

**Needs.**
1. Every parent local/param the nested body really uses is captured, with the right frame offset and type.
2. A captured variable's auxiliary state (VLA size slot) is captured too.
3. Names shadowed by the nested function's params are not captured; local shadowing is left to unary().
4. Token payload skipping consumes exactly each token's words, so no payload word is read as an identifier.
5. Multi-level: a grandparent variable gets depth+1 and the parent gets needs_chain_save.
6. prescan_current_nf is restored on every exit.
7. Goto/&&label targets are found only among the parent's `__label__`s, recorded once.
8. No duplicate capture entries.

**Checked by.**
1. 953-981 (a2.c, a3.c: locals, params, long long/double/struct, blocks agree).
2. NOTHING
3. 875-880 (params); locals: unary.c sym_find before captured_tokens.
4. 891-941, same widths as tccpp.c token skipping (read, not run: the long double and bitint paths did not run).
5. 986-1017 (a2.c lvl2; the nested-in-nested branch ran only partly).
6. NOTHING on the `if (!tok_str) return;` at 862: prescan_current_nf is set at 859 and not restored.
7. 1026-1105 (a4.c: goto and &&label ran).
8. 965-972, 995-1002.

**Tried.**
2. out/b1.c: sizeof of a parent VLA in a nested function gives garbage at -O0: new bug nested-sizeof-parent-vla-garbage.md. out/a1.c (`h`, sizeof(a) in the nested loop body; o0, wrong at -O0 and -O1) is the same bug. out/b2.c (o0): `h` (2-D parent VLA indexed in the nested function) hard-faults at -O0 and `h3` (sizeof of a parent VLA typedef) gives garbage at -O0: the same bug, the row/size slot is read from the nested frame (verifier, claude-opus-5-5).
6. Not reachable in my programs (func_str was never NULL: lines 863 never ran).
Spurious captures from member/typedef/enum names equal to a parent var (b3.c) agree with the hosts.

**Open.**  Lines 847-848 (prescan inside a prescan), 863, long double / bitint / TOK_LSTR payload skipping and the depth-3 chain paths were not run. Reachability of the line 862 early return was not established.

## `nested_env_enter`

- hash: 2e45a74e43
- status: draft
- report: nested-parent-static-redeclared-by-param.md, nested-parent-tag-redeclared-in-nested-fn.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Binds the enclosing function's address-taken `__label__`s, visible nested functions (`def_vis`), typedefs, enumerators, `static`/block-`extern` variables, and struct/union/enum tags for compiling nested function `nf`, recording prior state in `e` for `nested_env_unlink`/`nested_env_leave`.

**Needs.**
1. Temporary arrays `e->idents`, `e->static_prev`, and `e->tag_prev` are sized to hold every linked entry.
2. Token indices used with `table_ident[v - TOK_IDENT]` are valid user identifiers (`< tok_ident`).
3. Parent `static`/block-`extern` Syms (`parent_static_syms`) sit at a `sym_scope` below every scope of `nf` (`-1` or `0`), so parameters and top-level locals of `nf` can shadow them.
4. Parent struct/union/enum tag Syms (`parent_struct_tag_syms`) sit at a `sym_scope` below every scope of `nf` (`-1` or `0`), so tags declared at the same `local_scope` in `nf` shadow them instead of colliding.
5. Typedef and enumerator copies on `e->storage` survive `pop_local_syms` and carry `sym_scope = 0` so `nf` can shadow them.
6. Every binding added here is cleanly unlinked in reverse by `nested_env_unlink` / `nested_env_leave` and inherited by inner nested functions via `nested_record_inherited`.

**Checked by.**
1. `nested.c:511-516`.
2. `nested.c:540, 553, 575`; `521-523` and `563-565` rely on `decl.c:2800` (`< SYM_FIRST_ANOM`) and `nested.c:1088`.
3. NOTHING: `nested.c:561-566` calls `nested_ident_link(ss)` without lowering `ss->sym_scope` (`nested-parent-static-redeclared-by-param.md`).
4. NOTHING: `nested.c:570-581` links `tag` without lowering `tag->sym_scope` (`nested-parent-tag-redeclared-in-nested-fn.md`).
5. `nested.c:537-539, 549-552` (pushed onto `&e->storage`, `sym_push2` zeroes `sym_scope = 0`).
6. `nested.c:585-637` (`nested_env_unlink`, `nested_env_leave`), `nested.c:642-670` (`nested_record_inherited`).

**Tried.**
- 1, 2, 5, 6: `out/nest_env_full.c` (parent `__label__`/`&&L1`, sibling nested function, typedef + shadowing local, enum + shadowing local, static local, struct tag, and 2-level nested child inheriting them; 48 of 48 lines ran, `same`, matches GCC output `40`).

**Open.** Nothing.
