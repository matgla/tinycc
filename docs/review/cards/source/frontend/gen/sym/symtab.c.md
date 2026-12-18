# source/frontend/gen/sym/symtab.c

## `sym_push`

- hash: 8321f23c64
- status: draft
- report: inline-expansion-drops-volatile-parameter.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Pushes a symbol (on local_stack or global_stack, and into the token's namespace) and, for a parameter or scalar local, creates its vreg with its volatile/float/complex/64-bit properties.

**Needs.**
1. `type->t` carries every qualifier of the declared object, `volatile` above all.
2. A scalar gets a vreg only if it can live in one: not a struct, array, VLA, complex or x87 local.
3. The vreg's float/double, complex and 64-bit marks match the type.
4. A volatile vreg is marked, and the function is flagged.
5. A volatile object without a vreg (struct, array, complex local) is still accessed as volatile.
6. An address-taken local or parameter is not treated as register-only.
7. The symbol goes into the right namespace and scope; a redeclaration in the same scope is rejected.
8. A parked builtin prototype goes underneath the new symbol.

**Checked by.**
1. NOTHING at 1453; callers must supply it. params.c:418/697 and function.c:691 restore it; call.c: unary_funcall_body (2944) and cleanup.c: try_inline_cleanup_call (160) do not (report).
2. 1441-1442.
3. 1422-1447, 1459-1473.
4. 1410-1412, 1453-1455.
5. NOTHING here (1455 is not reached without a vreg); presumably the per-access marks.
6. Not here: the later `&` sets it (not read for this card).
7. 1512-1535.
8. 1523-1525.

**Tried.**
- 1: out/b.c, out/f.c hit (inline, -O2/-Os); out/d.c (cleanup handler, `int *volatile`, setjmp) same; out/ctl.c (noinline), out/e.c (volatile local) same.
- 5: not run.

**Open.**  Weak outside condition 1: conditions 2, 3, 5-8 were only read, not attacked. Lines the programs did not run include float, complex and x87 marks, shadow/yasc recording and the warning hooks (1490-1509).

## `sym_free_outlived_locals`

- hash: 82fde3bfbe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the outlived-local Syms recorded since MARK and truncates the list; frees the array at mark 0.

**Needs.**
1. every entry at index >= mark was pushed by this function or one nested in it, and is freed once
2. nothing reads those Syms afterwards

**Checked by.**
1. function.c: gen_function/nested caller passes fr->outlived_mark taken at its start
2. function.c: called after tcc_ir_free (line 801, 955)

**Tried.**  out/a.c (nested function with block locals before/after it, run in the judge): all 8 lines ran, output right.

**Open.**  Error-recovery path (function.c:801 with diag_stop) not exercised.

## `params_rec`

- hash: a64b9ba3d6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the spill-file offset stored in a ref (struct vreg-1, function c-1).

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `params_set_rec`

- hash: 0e3da9ad4d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores off+1 in the struct's vreg or the function type's c.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `params_clear_rec`

- hash: 0ac54348c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Resets the record slot (vreg -1 / c 0).

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `params_res_add`

- hash: 60b425c160
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a resident entry, doubling the array when full.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `params_res_find`

- hash: 22de73823a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the last resident entry for REF, or -1.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `params_hash`

- hash: 56fff3667b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  FNV-1a hash of N bytes.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `sym_params_track`

- hash: e2508a1783
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Takes REF's parameter Syms off global_stack and registers REF as resident, unless a precondition fails (then nothing changes).

**Needs.**
1. every param Sym lies on global_stack above stack_before, in order
2. no param has facts (keyed by Sym address)
3. nothing else points at a param Sym

**Checked by.**
1. lines 393-396 scan before any change
2. line 384
3. NOTHING (struct members: anonymous/inner struct types point at their own tag, not at members)

**Tried.**  out/b.c (80 structs with bitfield, nested anonymous struct, function pointer member; 80 prototypes with array params, typeof of them) and out/c.c (deprecated members/params): 22-23 of 24 lines ran. c.c is judge `o0` only by its expect line: line 11 reads two deprecated members (`old`, `in.z`), tcc and gcc -Wall both warn twice, and the one `expect-warning` takes one; not a bug.

**Open.**  Facts attached to a param after tracking; line 381 (!ref->next) not run.

## `sym_params_load`

- hash: 8cefc23ac6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads REF's record back into fresh Syms, re-registers REF as resident with the record's hash, and returns the list head.

**Needs.**
1. REF's record offset is valid (ref->next == &sym_params_spilled)
2. self-referencing bitfield members get their new address back

**Checked by.**
1. callers go through the tcc.h inline accessor testing the sentinel
2. line 423-424

**Tried.**  out/b.c, out/a.c: all 21 lines ran, correct.

**Open.**  nothing

## `sym_functype_adopt`

- hash: f565709e24
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Moves the definition's function-type contents into the prototype's Sym OLD_REF, freeing OLD_REF's tracked list and NEW_REF.

**Needs.**
1. NEW_REF within 16 of global_stack top and both v == SYM_FIELD
2. only the function holds OLD_REF (proto_own, caller checks)
3. OLD_REF's tracked list is freed and its resident entry dropped; a spilled one is left in the file
4. NEW_REF's resident entry is re-pointed to OLD_REF

**Checked by.**
1. lines 447-450
2. attr_merge.c: caller line 477-479
3. line 454-464
4. line 465-466

**Tried.**  out/a.c, out/b.c (typeof(g3) taken from the prototype before the definition, arrays/pointer parameters, definitions after many spill cycles): 21 of 23 lines ran, output right.

**Open.**  If OLD_REF were listed twice in params_res only one entry is dropped; not constructed.

## `sym_params_release`

- hash: b97ffcd378
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes every resident list to the spill file (or reuses an unchanged record) and frees its Syms.

**Needs.**
1. no param Sym is held: gen_function_depth == 0, no local_stack
2. unchanged record reused only if the hash matches the current contents
3. a failed write keeps the entry resident

**Checked by.**
1. line 482; decl.c/emit.c call between declarations
2. line 509
3. lines 512-515

**Tried.**  out/a.c, out/b.c: 34 of 38 lines ran, correct output.

**Open.**  Write-failure path 514-515 and an entry listed twice (490) not run.

## `sym_params_spill_close`

- hash: b6cfd588c3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  At end of TU frees the in-memory lists and the resident array.

**Needs.**
1. called before global_stack goes
2. spilled entries are skipped

**Checked by.**
1. state.c line 527
2. line 534

**Tried.**  Normal compiles run the function; lines 533-541 only run on error exits, not driven.

**Open.**  Error exit with resident lists.

## `sym_push2`

- hash: 5424033e47
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes a zeroed Sym with v, type.t and c on *ps without hashing.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `sym_find2`

- hash: d0393de70c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear search of the stack for v, or NULL.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `tok_head_slot`

- hash: 8311b9b85f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Open-addressed lookup (and optional insert, with rehash at half load) of a token's head slot.

**Needs.**
1. tok != 0 (0 marks an empty slot)
2. table kept at most half full so probing ends

**Checked by.**
1. callers pass identifier tokens
2. line 619

**Tried.**  out/b.c exercised all 28 lines (80 tags force rehash), correct output.

**Open.**  nothing

## `tok_head_set`

- hash: 182b52a6e1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores head S for token TOK in map M, creating the slot only when S is non-NULL.

**Needs.**
1. a NULL store on an absent token needs no slot (a lookup returns NULL either way)
2. tok != 0 (0 marks an empty slot)

**Checked by.**
1. symtab.c:640 create = (s != NULL)
2. callers pass identifier tokens (nested.c, analysis.c): tok_head_slot treats 0 as empty

**Tried.**  Trivial; ptrnodes.c and labels.c ran it.

**Open.**  nothing

## `sym_tag_head`

- hash: fea4ed6dfc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the tag Sym head of token V, or NULL.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `sym_set_tag_head`

- hash: 22107be5ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets the tag head of V through tok_head_set.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `sym_label_head`

- hash: 116c84da07
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the label Sym head of token V, or NULL.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `sym_set_label_head`

- hash: dc53f2e2cd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets the label head of V through tok_head_set.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `ptr_node_hash`

- hash: 2c7744e495
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Hashes (type word, pointee ref, yasc) of a pointer node.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `ptr_node_slot`

- hash: 414e235a6e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Probes ptr_nodes linearly for the slot holding the node equal to (t, ref, yasc, borrows), or the empty slot where it would go.

**Needs.**
1. ptr_nodes non-NULL and at least one slot empty (else endless loop)
2. the key is built the same way on insert and lookup (restrict bit folded from ymod, yasc limited to the low byte)
3. a lookup key's yasc has no bit above 0x1ff

**Checked by.**
1. sym_pointer_node_b:713 tests ptr_nodes; :717 keeps the table at most half full (rehash)
2. line 696 folds YASC_PMOD_RESTRICT into YASC_RESTRICT; insert (738) does the reverse
3. callers pass qualifiers from the '*' (declarator.c:1762, attribute.c:942, assign_check.c) and YASC_IN/INOUT/LITERAL are said to live in AttributeDef only; nothing masks them here

**Tried.**  Read all callers of sym_pointer_node_q; a stray 0x200+ bit would only make every call build a new node (identity lost), not a wrong type; no program built from yasc-free C reaches it. ptrnodes.c (70 struct pointer types, rehash several times): same.

**Open.**  whether yasc code can pass YASC_IN/INOUT/LITERAL here through mk_pointer_yasc (not reproduced; the judge has no yasc diagnostic for it)

## `sym_pointer_node`

- hash: 6984945459
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the shared pointer node for TYPE with no qualifiers.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `sym_pointer_node_q`

- hash: 8fb678b2be
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the shared pointer node for TYPE with yasc qualifiers and no borrows.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `sym_pointer_node_b`

- hash: 0c6b142a0d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the interned pointer node for (TYPE, yasc, borrows), creating and inserting it, growing the table first when it would pass half full.

**Needs.**
1. the slot E is valid when written: recomputed after a rehash
2. all old nodes reinserted under the same key they were found by
3. the new node's fields give back the key (yasc low byte, restrict in ymod, vreg = borrows)
4. the pointee ref is the identity of the pointee type
5. nodes are never written by users after interning

**Checked by.**
1. :713 (NULL when no table, then :717 is true since 0 > ... ) and :728 recompute e
2. :725-726 rebuild the key from yasc | restrict | vreg, as :696 does
3. :733-738 (yasc & 0xff, ymod from YASC_RESTRICT, vreg)
4. a freed pointee Sym reused at one address gives the same (t, ref) = the same new type, so a stale node is still right
5. NOTHING here (comment in assign_check.c:105 only)

**Tried.**  Table growth through 70 pointee types and qualifier variants (ptrnodes.c): same. 26 of 26 lines ran.

**Open.**  condition 5 relies on every caller; private nodes (mk_private_pointer) are outside the table and sym_is_pointer_node says no for them

## `sym_handle_node`

- hash: 9eb69d2e91
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the interned int-handle node for (yasc, dealloc), creating it on a miss.

**Needs.**
1. dealloc 0 and -1 are the same key (none)
2. the node is never freed before the TU ends

**Checked by.**
1. line 752/759: both map 0 to -1; a real dealloc token is positive
2. sym_pointer_nodes_free at TU end only

**Tried.**  Linear scan. out/v_handles.c (verifier: `// diag: -Wlifetime` yasc declarations with handles of two deallocators, `?`, `drop`, `view` and a typedef'd handle, no diagnostic expected): same, 14 of 14 lines ran.

**Open.**  nothing beyond the dealloc/yasc key (v_handles.c ran two deallocators without a diagnostic difference)

## `sym_pointer_nodes_free`

- hash: 31f9cd872e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees every handle node and pointer node and resets both tables at the end of a TU.

**Needs.**
1. every node freed once
2. nothing used afterwards (heads, parked records) refers to them

**Checked by.**
1. handle_nodes and ptr_nodes slots are disjoint and each Sym lives in one
2. state.c:552 calls it before the Sym pools go; a later TU starts with NULL tables (:772,:779-780)

**Tried.**  Two TUs in one process were not run; line 770 (handle loop body) did not execute in labels.c/ptrnodes.c, and ran in the verifier's out/v_handles.c (14 of 14 lines, same).

**Open.**  nothing beyond reading

## `sym_is_pointer_node`

- hash: b78a4ed606
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when S is exactly the table's node for its own (t, ref, yasc, vreg), i.e. a shared pointer node.

**Needs.**
1. a true answer means S is shared and carries only the pointee type
2. 'no' is the safe answer: it only stops parking

**Checked by.**
1. s->v == SYM_FIELD and the slot holds S itself (identity)
2. a restrict node (yasc without the restrict bit in the key) looks up a different slot, answers no, so its prototype stays unparked

**Tried.**  ptrnodes.c: same (parked prototypes with const/volatile pointer params, a pointer to pointer).

**Open.**  nothing

## `park_type_ok`

- hash: f600867f62
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the type chain, through shared pointer nodes, ends in no ref or in a struct/union/enum tag, so a parked prototype can keep it as is.

**Needs.**
1. function, array, VLA, handle, private-node types answer no
2. the tag Sym stays alive while the record is parked

**Checked by.**
1. a function ref has v == SYM_FIELD; arrays, handles (SYM_HANDLE) and VLAs have no SYM_STRUCT: return 0 at :838
2. tags are on global_stack and survive; the caller (park) rejects params with sym_scope > 1 (:907)

**Tried.**  ptrnodes.c with struct pointers, pointer to pointer: same. Read function-pointer, array and handle params: no.

**Open.**  a prototype whose param struct tag lives in block scope: parking requires s->sym_scope==0 so not parked; not run

## `park_attr_zero`

- hash: a4c8c1a5f5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when a Sym's attribute bits are all zero, ignoring param_volatile and param_array for a parameter.

**Needs.**
1. memcmp sees no uninitialised padding bits (a passed by value)
2. dropping param_array loses nothing used outside a body

**Checked by.**
1. the Sym is memset 0 on creation and only bitfields are assigned; the copy keeps padding, unchanged
2. call.c:661 and ubsan.c:1124 use param_array of a body's own parameter Sym (rebuilt from the definition)

**Tried.**  Read; a non-zero attribute only blocks parking (safe).

**Open.**  padding bits of SymAttr under a different compiler (self-host) are not checked

## `__sym_malloc`

- hash: 238de0aa67
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Refills the Sym free list with a new pool of SYM_POOL_NB Syms and returns the new head.

**Needs.**
1. The pool is registered so it is freed at TU end.
2. The old free list is kept chained behind the new Syms.

**Checked by.**
1. symtab.c:37-38 (dynarray_add).
2. symtab.c:40,44: last_sym starts at sym_free_first.

**Tried.**  Ran in facts1/facts2 (all 11 lines); allocation failure is tcc_malloc's concern.

**Open.**  nothing

## `sym_malloc`

- hash: ff7ca07c72
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pops a Sym off the free list (refilling it when empty); the Sym is not zeroed.

**Needs.**
1. The list is non-empty after the refill.
2. The caller initialises every field (recycled Syms hold stale data, v = 0xDEADBEEF).

**Checked by.**
1. symtab.c:58-59, __sym_malloc returns a non-NULL head.
2. callers memset or assign *s (primary.c:2100, attr_merge.c:549).

**Tried.**  All lines ran.

**Open.**  Other callers' initialisation not audited.

## `facts_hash`

- hash: 51356824ea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Fibonacci hash of the Sym address into the current table size.

**Needs.**
1. facts_shift is in 1..31 when called (a shift of 32 is undefined).

**Checked by.**
1. facts_find returns early when facts_nb==0, and facts_insert runs only after sym_facts sets a shift of at most 28.

**Tried.**  facts1, facts2 grew the table 16 to 1024 slots.

**Open.**  nothing

## `facts_find`

- hash: f04fcf2cb1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the slot holding S in the open-addressing table, or NULL.

**Needs.**
1. The table always has an empty slot, so the probe ends.
2. Deletion leaves no hole inside a probe run.

**Checked by.**
1. symtab.c:131 keeps load at most 1/2.
2. sym_free_facts backward-shift deletion (171-176).

**Tried.**  facts2: 600 inserts and deletes, lookups correct.

**Open.**  nothing

## `facts_insert`

- hash: ad9511028b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stores (S, F) in the first empty slot of S's probe run.

**Needs.**
1. S is not already present.
2. There is a free slot.

**Checked by.**
1. sym_facts: facts_find returned NULL at 127-130.
2. symtab.c:131 grows before the insert; the rehash inserts distinct keys into a larger map.

**Tried.**  facts2 ran the rehash many times.

**Open.**  nothing

## `sym_facts_peek`

- hash: 86f9abbcdf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the facts of S or NULL.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `sym_facts_get`

- hash: 62d961f00c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the facts of S, or the shared all-zero sym_no_facts.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  Callers must not write through it (const).

## `sym_facts`

- hash: 188699fddd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns S's facts, creating zeroed facts and growing the table when needed.

**Needs.**
1. Growth keeps every entry.
2. Facts pointers stay valid across a rehash.
3. The new entry gets a free slot.

**Checked by.**
1. symtab.c:133-141: n is taken before the shift changes; entries are re-inserted with the new shift.
2. facts are heap blocks, only slot copies move.
3. symtab.c:131.

**Tried.**  facts1/facts2 grew from 16 to 2048 slots with correct output.

**Open.**  Table size beyond 2^31 not considered.

## `sym_free_facts`

- hash: 6f80599ceb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees S's facts and removes its slot by backward-shift deletion.

**Needs.**
1. Every later member of the run stays reachable from its home slot.
2. The hole left at the end is NULL.
3. A Sym is freed here before its address is recycled, else stale facts reach a new Sym.

**Checked by.**
1. symtab.c:171: cyclic interval test (i,j] checked by hand, covers wraparound.
2. symtab.c:163 clears the hole before each return.
3. sym_free calls it before pushing on sym_free_first (198); sym_free_first has no other pusher.

**Tried.**  facts1/facts2 (600 locals) ran 17 of 20 lines: the judge shows lines 173-176 (the break and the move `facts_map[i] = facts_map[j]; i = j;`) never ran, so no deletion met a displaced entry (corrected by the verifier: the card said all 20 lines ran). The shift and the wraparound case are checked by reading only.

**Open.**  The backward shift itself (173-176) and the wraparound case (i>j) were never run: they need two Syms whose facts hash to one probe run, which a C program does not control.

## `sym_facts_free_all`

- hash: 1943a7d531
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the facts of every remaining slot and the table, resets to the empty state.

**Needs.**
1. Run once per TU, after nothing reads facts.
2. Counters reset so a following TU starts empty.

**Checked by.**
1. state.c:559 at TU end.
2. symtab.c:191-193.

**Tried.**  Lines 187-188 not reached by my programs (facts left at TU end).

**Open.**  Leftover facts case not run.

## `sym_free`

- hash: 6d58954176
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the facts and returns a Sym to the free list, poisoning v.

**Needs.**
1. The Sym came from sym_malloc and is freed once.

**Checked by.**
1. callers (nested.c:624, cleanup.c:376, outlived locals) own the Syms.

**Tried.**  All lines ran.

**Open.**  Double free by callers not audited.

## `sym_push2_short`

- hash: f37139b75c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Allocates a short Sym from its own pool, zeroes the short part and links it.

**Needs.**
1. SYM_SHORT_SIZE keeps alignment.
2. Only fields up to prev are used by the caller.

**Checked by.**
1. tcc.h:870 offsetof(prev)+pointer size.
2. tccpp.c callers use macros/params only.

**Tried.**  All lines ran.

**Open.**  Alignment on targets with larger pointer-aligned types not checked.

## `sym_free_short`

- hash: be94120642
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a short Sym to its free list, poisoning v.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `sym_short_pools_free`

- hash: 715902bf3e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees all short pools and clears the free list.

**Needs.**
1. No short Sym is used afterwards.

**Checked by.**
1. state.c:553 after free_defines.

**Tried.**  Ran.

**Open.**  nothing

## `sym_outlived_locals_mark`

- hash: 0cb2d37cb9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the current count of outlived locals.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `park_in`

- hash: 91541ea8a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if s is one of the Syms on the stack from top down to bottom (exclusive).

**Needs.**
1. bottom is on the chain below top (else walks to NULL and derefs NULL).
2. s non-NULL or irrelevant.

**Checked by.**
1. sym_park_proto: stack_before is an earlier global_stack value, so reachable from global_stack (symtab.c: sym_park_proto 923-926).

**Tried.**  Judged a1/a3 (parked prototypes used in a later prototype's parameter list): park_in ran, same.

**Open.**  Never ran with a stack_before not on the chain; callers do not pass one.

## `park_is_param`

- hash: d6827cdb7e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if s is a parameter (f->next chain) of function type Sym f; f itself excluded.

**Needs.**
1. f->next chain is NULL-terminated.

**Checked by.**
1. Sym lists are built NULL-terminated by post_type; sym_park_proto line 980.

**Tried.**  Verifier: out/c1.c (`// flags: -fno-internal-spill`, so the parameters stay on global_stack and sym_park_proto unlinks them itself; a 3-parameter prototype): park_is_param ran 4 of 5 lines, judge `same`.

**Open.**  With the default internal spill (every other program) sym_params_track has already taken the parameters off, so only -fno-internal-spill reaches the n<8 unlink path.

## `park_hash`

- hash: be118b61bd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Hashes a Sym pointer into 0..mask.

**Needs.**  none beyond the types

**Checked by.**  nothing to check

**Tried.**  Verifier: out/c1.c (10- and 12-parameter prototypes, -fno-internal-spill) ran it, `same`.

**Open.**  nothing

## `park_set_has`

- hash: 26fff4f6af
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Probes the open-addressed set for p; 1 if present.

**Needs.**
1. set has at least one empty slot (else infinite loop).
2. set entries inserted with the same park_hash/mask.

**Checked by.**
1. sym_park_proto: mask+1 >= 2*(n+1) for n+1 entries, line 930 and 934-939.
2. same insertion loop uses park_hash with same mask.

**Tried.**  a1, a2, a3, b1 judged: park_set_has did not run (with the internal spill on, sym_params_track has taken the parameters: tracked >= 0 takes the walk path). Verifier: out/c1.c with `// flags: -fno-internal-spill` and 10/12-parameter prototypes ran it (4 of 5 lines), `same` at every level.

**Open.**  Line 884 (a probe that meets a different Sym first) not reached; a full set cannot occur (condition 1).

## `sym_sink_to_bottom`

- hash: aabf9105f2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Moves the Syms pushed on global_stack since it was `above` to the bottom of the stack, keeping gs_bottom the new bottom.

**Needs.**
1. above is on global_stack (or NULL) when called.
2. gs_bottom is NULL or a Sym still on global_stack.
3. A pop to a stack_before that was NULL does not later free the sunk Syms.

**Checked by.**
1. misc.c callers capture above = global_stack just before pushing.
2. sym_park_proto clears gs_bottom when it unlinks it (983); sym_pop does not touch gs_bottom: NOTHING.
3. NOTHING (the sunk types are intended to outlive a list whose stack_before was NULL).

**Tried.**  b1.c (yasc @src() defaults beside parked prototypes in the same lists): first judged `o0` because its expect lines were wrong (15/22 instead of 14/20: @src() is the caller's line, 13 and 14); the verifier corrected them and the judge now gives `same`, with sym_sink_to_bottom 13 of 17 lines run (not 1110, 1117-1119).

**Open.**  gs_bottom after sym_pop(&global_stack, b) at recover.c:1056 not proven non-stale. @src() path with an empty global_stack not exercised.

## `sym_parked_free_all`

- hash: 510c745e64
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees every still-parked prototype record at TU end and clears gs_bottom.

**Needs.**
1. runs before table_ident entries die.
2. Unparked records already freed by sym_unpark.

**Checked by.**
1. state.c: caller order (537).
2. sym_unpark frees rec and replaces sym_identifier.

**Tried.**  Ran in every program: no leak or double free seen.

**Open.**  nothing

## `sym_heads_free`

- hash: eaa7c7caa3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the tag and label head tables and zeroes them.

**Needs.**  none beyond the types

**Checked by.**  nothing to check

**Tried.**  none (trivial)

**Open.**  nothing

## `struct_find`

- hash: db151c0c35
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the tag Sym for v, or the yasc star-import tag if none.

**Needs.**
1. yasc_star_sym handles tag=1 without recursion into struct_find.

**Checked by.**
1. module.c: yasc_star_sym uses sym_tag_head.

**Tried.**  a1-a3 ran (non-yasc path).

**Open.**  The star path (line 1156) not run.

## `sym_find`

- hash: c623195a1e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the visible Sym for token v, unparking a parked prototype, resolving lazy builtins and yasc star imports.

**Needs.**
1. v-TOK_IDENT in range (line 1167).
2. table_ident[v] NULL means no declaration, except a lazy builtin prototype (1170-1172).
3. A parked record is turned into Syms before use (1173).
4. The unparked Syms must sit under every live stack entry.

**Checked by.**
1. 1167.
2. 1170-1172.
3. 1173-1174.
4. sym_unpark: places under global_stack bottom; a later sym_pop to NULL stack_before would drop them, only reached when a parameter list's own stack_before is NULL.

**Tried.**  a1 (g1 parked then looked up in a later parameter list, with global_stack empty before the list): g1 stays declared; same at all levels.

**Open.**  Lines 1172 and 1177 (lazy builtin, star import) were not reached.

## `sym_scope`

- hash: e0d114bd35
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the scope of s, taking an enumerator's scope from its enum type's ref.

**Needs.**
1. s non-NULL.
2. An enumerator type with no ref (VT_ASM_FUNC bits) is global.

**Checked by.**
1. callers check s.
2. line 1186.

**Tried.**  a2, a4, c1 ran it (4 of 5 lines), `same`.

**Open.**  Line 1187 not reached.

## `token_stream_references_local_object`

- hash: 36a95120d7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if the token stream names a visible non-type, non-enum, non-function identifier that is not at file scope.

**Needs.**
1. stream terminated by TOK_EOF/0.
2. a member name equal to a local counts as a reference (conservative).

**Checked by.**
1. tok_get stops on EOF/0.
2. conservative by design.

**Tried.**  Found no caller in source/ (only a comment in opt/ssa/cfg/phi.c): dead code; nothing to run (verifier: confirmed, its only mentions are the gen_priv.h prototype and the phi.c comment).

**Open.**  Unrun: no program can reach a function without a caller; delete it or give it a caller.

## `shadow_hash`

- hash: 52ba3d0d70
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Hashes a Sym pointer into 0..shadow_places_mask.

**Needs.**
1. mask is table size - 1 with a power of two size.

**Checked by.**
1. shadow_record: sizes 256, doubled.

**Tried.**  a2.c and a4.c (`// diag: -Wshadow`, expect-warning comments added by the verifier) ran it, `same`.

**Open.**  nothing

## `shadow_record`

- hash: f34603096d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records where a non-field, non-tag identifier Sym was declared (line and interned file), growing the table to stay half full.

**Needs.**
1. table is a power of two, kept at most half full so probes end.
2. f->filename non-NULL.
3. Entries rehashed on growth keep their fields.

**Checked by.**
1. 1250 (checked before inserting, counted conservatively).
2. BufferedFile always has a name.
3. 1262 copies whole entries.

**Tried.**  a2.c and a4.c through the judge as `// diag: -Wshadow` programs (the verifier added the expect-warning comments and a main to a4.c; a2 was `o0` and a4 `rejected` before only for that): `same`, shadow_record 24 of 25 lines. Direct compile of a4.c: notes name the parameter's line (12), not the stale locals' (4, 9) although their Sym addresses are likely reused.

**Open.**  Many-entry growth (more than 127 recorded names) not run.

## `shadow_place_of`

- hash: 7a357b84d3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the record for s if one exists and its recorded v still equals s->v, else NULL.

**Needs.**
1. Sym addresses are reused, so the v comparison stands in for identity (a stale record of the same name would be wrong).
2. table has an empty slot.

**Checked by.**
1. 1283 compares v only: NOTHING for a reused Sym of the same name declared by a path that does not record.
2. 1250 keeps it half full.

**Tried.**  a2.c/a4.c judged `same` (5 of 7 lines). a4.c (direct compile): a param reused a freed local's address with a different name: no stale note. Same-name reuse needs a Sym made without shadow_record; check_shadow_params overwrites its line anyway.

**Open.**  A same-name stale record on a Sym made via global_identifier_push not recorded was not built.

## `shadow_free`

- hash: 18906e3dbc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the shadow table and resets it and the params markers.

**Needs.**  none beyond the types

**Checked by.**  nothing to check

**Tried.**  none (trivial)

**Open.**  nothing

## `shadow_is_param`

- hash: d55cc91a5f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when p is one of the Syms from shadow_params_top down to (not including) shadow_params_bottom, i.e. a parameter of the function being compiled.

**Needs.**  1. shadow_params_top/bottom describe the current function's parameters.
2. p is a live Sym (chain walk ends at bottom or NULL).

**Checked by.**  1. symtab.c: check_shadow_params (1363-1366) sets them for each function; shadow_free resets them.
2. check_shadow_at line 1332-1335 passes a live prev_tok Sym.

**Tried.**  Locals shadowing a parameter in a nested block, a for-init variable, a function with a GNU nested function and an inlined static function at -O1+ (out/n1.c, s1.c, s2.c, s3.c): the right word each time.

**Open.**  Not reset at function end; a function path that skips check_shadow_params (not found) would see a stale range.

## `check_shadow`

- hash: 24cf1fa5c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Calls check_shadow_at for a declaration at the current line.

**Needs.**  1. none beyond the types.

**Checked by.**  trivial

**Tried.**  none.

**Open.**  nothing.

## `check_shadow_at`

- hash: b633d8e1ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Warns under -Wshadow that local/param s hides a parameter, a previous local or a global object, once per line and name, with a note for the shadowed place.

**Needs.**  1. Only variables are checked (not fields, tags, anonymous, typedefs, functions).
2. The shadowed Sym is the next in the token's chain; parked prototypes skipped.
3. Wording follows scope: local scope -> parameter or local; file scope -> global; typedef/function globals are quiet.
4. Once per (line, name); system-header macro declarations quiet.
5. The note's file/line belong to p, not a reused Sym.

**Checked by.**  1. line 1329-1331.
2. 1332-1334.
3. 1335-1340, shadow_is_param.
4. 1325-1326, 1341.
5. shadow_place_of checks s->v against the stored token (1283).

**Tried.**  Params, locals, statics, for-init variables, nested blocks, globals, static globals, with an inlined function (s1.c, s2.c, s3.c): warnings and wording agree with gcc at every level. (Verification: n2.c and s1.c first gave `o0` only because their expect comments were misplaced -- the parameter warning is on the declarator's line 4, not the `{` line, and `int gv = 2, sv = 3;` rightly warns twice on one line; with the comments fixed both are `same`.)

**Open.**  System-header macro cases and the cross-file note were not run.

## `check_shadow_params`

- hash: a5fe65193f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records the parameter range of the function just bound and, under -Wshadow, checks each parameter against file-scope names in source order.

**Needs.**  1. local_stack holds the parameters down to a SYM_FIELD marker.
2. The sized array holds all n params.
3. Lines come from unused_param_decl_line; entries for another func are not used.

**Checked by.**  1. function.c: gen_function (1093) calls it right after binding.
2. 1372-1377 count and fill with the same loop; malloc when n > 16.
3. 1380 matches func and v.

**Tried.**  Two-parameter functions, a function with a nested function, an inlined callee (s1.c-s3.c); not more than 16 parameters.

**Open.**  More than 16 parameters (heap path) and the duplicate parameter name case were not run.

## `global_identifier_push`

- hash: 43a826a609
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes a global Sym and links it below every local in the token's identifier chain, recording its place for -Wshadow.

**Needs.**  1. Parked prototypes are unparked first.
2. s goes under all local entries so popping locals leaves it as the head.
3. Anonymous ids are not linked.

**Checked by.**  1. 1553-1554.
2. 1558-1561.
3. 1549.

**Tried.**  A global with a local of the same name in a function, with -Wshadow (out/s1.c, s2.c).

**Open.**  The inline-asm caller (the case the comment names) was not run.

## `label_find`

- hash: f517672bbb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the head Sym of the label chain of token v, or NULL.

**Needs.**  1. none beyond the types.

**Checked by.**  trivial

**Tried.**  none.

**Open.**  nothing.

## `label_push`

- hash: 399209220e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes a label Sym on *ptop and links it in the label chain; a global-label-stack label goes below any existing entries, other labels on top.

**Needs.**  1. jnext starts at -1.
2. A function label is found after a local __label__ of the same name is popped and vice versa.

**Checked by.**  1. 1648.
2. 1650-1659 with the callers' label_find.

**Tried.**  Same label name in several functions, a label named like a parameter, __label__ shadowing, &&label (out/l1.c, l2.c): same output at all levels.

**Open.**  Label popping (outside this group) was not read.

## `label_pop`

- hash: ecd210ffd8
- status: draft
- report: label-pop-stmt-expr-addr-taken-hang.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Pops labels from a label stack down to `slast`: warns on unused declared labels, errors on forward-used undefined ones, gives `&&label` labels an ELF symbol at the mapped code offset (+Thumb bit), unlinks names from the token table, frees the Sym unless keep or address taken, and resets `*ptop` unless keep.

**Needs.**
1. The walk from `*ptop` reaches `slast` (stack stays a chain without cycles/foreign links).
2. A label moved to global_label_stack by the deferred path is seen exactly once by later pops.
3. keep (statement expr): a label seen now is handled correctly when popped again later.
4. LABEL_FORWARD labels are reported; DECLARED unused only warned.
5. addr_taken is computed before s->c is overwritten.
6. Label address maps to the post-optimisation position, with Thumb bit.
7. A deleted instruction at jind maps to the next live one.
8. Name is unlinked from label_heads exactly once (not if already GONE).
9. A Sym still referenced by IR (addr taken) is not freed.

**Checked by.**
1. NOTHING (fails with keep and the deferred path: 1707-1709 vs 1786)
2. NOTHING
3. 1776-1784 (GONE guards head reset), partly
4. 1674-1681
5. 1672-1673
6. 1726-1740
7. 1748-1755
8. 1776-1777, 1694-1695
9. 1781

**Tried.**
- 1: `&&y` inside `({ __label__ y; ... })`: tcc hangs (e1.c): label-pop-stmt-expr-addr-taken-hang.md
- 6/9: computed goto in block-scoped `__label__`, loops, switch, labels across loop iterations (a2, a3, b1, b2, c2, c3): same
- statement expr with goto *p out of it (c4.c): same at every level on the current tree (verifier, 2026-12-11; the -O1+ wrong value Sonnet saw is gone, its report computed-goto-out-of-stmt-expr-assign.md is rejected)
- g(n) in a1/c1, d1/d2 (`&&` of a label inside a stmt expr) also hang (same report); d3.c (no `&&`) compiles.

**Open.**  Lines 1742-1771 fallbacks (orig mapping, old mapping, non-IR) never ran in my programs (1743-1766 not hit); nested functions taking `&&label` of a parent label, check_only path (1691) and DSE-deleted label instruction (1748-1755) not exercised.

## `sym_pop`

- hash: 54a9e847ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Unlinks symbols above `b` from the token tables, then frees them, parks them in outlived_locals, or leaves them, depending on `keep`, `c`, VT_SYM and gen_function_depth.

**Needs.**
1. Each popped identifier or tag token gets its previous Sym back (not fields or anonymous ones).
2. With `keep`, nothing is freed and `*ptop` is unchanged.
3. A Sym the backend or IR still reads (c != 0, VT_SYM under IR, in-function scopes) is not recycled.
4. Facts of a Sym that is dropped are released, and of one still read are not released too early.
5. -Wunused tracking fires once per tracked local, only for a real pop.
6. `*ptop = b` at the end, and the walk reaches `b` (b is below the top).

**Checked by.**
1. symtab.c 1587-1592
2. symtab.c 1602, 1604, 1618, 1633
3. symtab.c 1602-1617 (c, VT_SYM and gen_function_depth are the guards)
4. NOTHING for the facts read after the scope closes (1615, 1622 free them while the Sym stays alive)
5. symtab.c 1583 (unused_sym_popped clears SYM_UNUSED_TRACK)
6. callers: function.c, call.c:3263, recover.c pass a saved stack mark

**Tried.**
- 4: block-scope static const arrays, restrict locals, extern declarations and an inline expansion with static and extern block locals (a1.c, c1.c): same.
- 3: block-scope structs, enums, unions and typedefs, VLAs, inline asm operands, cleanup attributes, statement expressions (a2.c, a3.c, a5.c): same.
- 5: -Wunused with nested blocks and loops (b1.c, c2.c): same, no false warning.

**Open.**  Weak: the code ran, but the interesting paths did not. Line 1584 (unused popped under -Wunused) ran only in the last programs, and line 1629 (the outlived local list) ran in few. Nested functions did not run: GNU nested functions are rejected by the host (a4.c, b2.c), so the captured-types path in the 1606-1614 comment is untried. The recover.c and function.c error-path callers (check_only) were not driven. gen_function_depth > 0 with keep != 0 was not driven.

## `sym_park_proto`

- hash: e5fbb547a5
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  When a newly declared file-scope external prototype `s` has only properties that `sym_unpark` can rebuild identically and its `Sym`s all lie on `global_stack` above `stack_before` (or in `params_res` in memory), replaces `s`, its function-type `f`, and its parameters with a tagged `ParkedProto` on `ts->sym_identifier` and unlinks and frees those `Sym`s.

**Needs.**
1. Only file-scope, non-IR, named external prototypes (`!VT_STATIC`, `!VT_INLINE`, `!VT_TYPEDEF`, no `asm_label`, no `prev_tok`, no `SymLocalFacts`, `r == VT_CONST | VT_SYM`, `c == 0`, `sym_scope == 0`, `vreg == 0`) are parked.
2. No external pointer (e.g. `params_res` spilled to disk, `capi_facts`, `yasc_default_attach`, or an earlier declaration) continues to key on `f`'s address or expect `s` on `global_stack` while parked.
3. Every field of `f` (`v`, `r`, `c`, `vreg`, `prev_tok`, `attr_facts`, `type`, `a`, `f`) and every parameter `p` (`v`, `r`, `c`, `sym_scope`, `vreg`, `a`, `yasc`, `ymod`, `type`) is either fixed, checked, or faithfully stored in `ParkedProto` (including no bit collision between `(p->v & ~SYM_FIELD)` and `PARK_*`, and `f->next != &sym_params_spilled`).
4. Every type referenced by `rec->ret` and `rec->params[i].type` remains valid for the whole TU without `s`, `f`, or `p` (only base types, tags on `global_stack`, and interned `ptr_nodes`, not `sym_push`ed array/VLA/restrict/function Syms).
5. `s`, `f`, and all parameters `p` (unless `sym_params_track` already moved `p`s off `global_stack` into memory-resident `params_res`) lie on `global_stack` strictly above `stack_before`, `stack_before` is reachable from `global_stack`, unlinking leaves all other Syms pushed above `stack_before` (e.g. parameter-list tags) intact, and `gs_bottom` is cleared if unlinked.
6. Every reader of `ts->sym_identifier` and `global_stack` either skips parked functions safely or calls `sym_unpark(ts)` first.

**Checked by.**
1. `symtab.c:897-903`; caller `decl.c:3126,3142-3143` additionally requires `l == VT_CONST`, `!ad.asm_label`, `!ad.alias_target`, `!sym_find(v)`. (`s->yasc` and `s->ymod` are not checked: `decl.c:3140` sets `SYM_UNUSED_OK` on `sym->ymod` before parking, which `unused.c` only reads for `VT_STATIC` functions; `s->yasc` is unused on function Syms.)
2. `symtab.c:917-919` rejects `tracked >= 0 && params_res[tracked].rec >= 0` (already spilled); `991-992` removes memory-resident `f` from `params_res`; `c_api.c:226` sets `f->a.attr_facts = 1` (rejected at `904`); `decl.c:2544` (`yasc_default_bind`) clears `mine->fn = NULL` before `sym_park_proto`; `decl.c:3134` applies `attr_apply_decl_facts` before parking (`s->a.attr_facts` rejected at `902`).
3. `f` checked at `904` and saved at `957-959`; `p` checked at `906-909` (`park_attr_zero` `843-849` drops `p->a.param_array`, which is only read in function bodies/inlines, never on prototypes) and encoded at `963-967` (`PARK_*` bits `0x01000000..0x80000000` sit above `TOK_IDENT`..`tok_ident` in practice, though `0x01000000..0x08000000` are below `SYM_FIRST_ANOM = 0x10000000` if `tok_ident` ever reached `0x01000000`; `YASC_PARAM_LITERAL` is rejected before parking by `decl.c:2600` `yasc_literal_params_check`; `p->ymod` `SYM_UNUSED_OK` is only read in definitions). `sym_params_release` never runs between `post_type` and `sym_park_proto`.
4. `park_type_ok` (`831-841`) walks `sym_is_pointer_node` (`783-786`, which rejects `YASC_PMOD_RESTRICT` pointers too) and allows only `SYM_STRUCT` tags or `t->ref == NULL` at the leaf; `local_stack == NULL` at `897` guarantees tags are file-scope or parameter-list tags kept on `global_stack`.
5. `917-952`: `park_in` (`852-858`) for `n < 8 || tracked >= 0`, and open-addressed hash set (`868-885`, `930-951`, `small[64]` when `mask < 64` or `tcc_malloc` when larger) for `n >= 8 && tracked < 0`; `977-988` unlinks only matching Syms while preserving others and resets `gs_bottom` at `983-984`; `993-999` frees `p`s, `f`, `s`. Reachability of `stack_before` from `global_stack` relies on `decl.c` not popping `stack_before` during `type_decl`.
6. Checked callers across `source/`: `sym_find` (`symtab.c:1173`), `sym_push` (`1524`), `global_identifier_push` (`1553`), `sym_copy` (`attr_merge.c:555`), `nested_link`/`nested_relink` (`nested.c:234,500`) all call `sym_unpark`; `sym_parked_free_all` (`symtab.c:1134`) frees unreferenced parked records at TU end; `canonical_global_sym`, `check_shadow_at`, `nested_unlink`, and `inline/analysis.c` all guard with `SYM_IS_PARKED`.

**Tried.**
- `out/p2.c` (verdict `same`): typedef'd function type `fn_t`, function-pointer return `f_fp`, `struct`/`enum`/`const * const *`/`volatile` params, local variable shadowing a parked proto, block-scope `extern` redecl, never-used parked proto.
- `out/p3.c`, `out/p8.c` (verdict `same`): `#pragma yasc` parked prototypes exercising `YASC_PARAM_C`, `YASC_PARAM_OUTMAYBE`, `YASC_PARAM_OK0`, `YASC_PARAM_OKGE`, `YASC_PARAM_SEL`, `YASC_PARAM_QCONST`, and `-Wlifetime` diagnostic on `takes(p, ok: 0)`.
- `out/p6.c`, `out/p7.c` (verdict `same` with `// flags: -fno-internal-spill`): `n = 10` (`small[64]`), `n = 40` (`tcc_malloc` `set`, hitting `930-951` and `990`), `typedef` 10-param reject path (`948-950`), function-pointer return reject (`905`), parameter-list tag preservation (`987`). Line `919` (`params_res` spilled to disk before parking) and `984` (`p == gs_bottom` while unlinking) were not triggered.
- `out/p9.c` (verdict `same`): parked file-scope prototype shadowed by a GNU nested function (`nested_link`) and an `auto` nested prototype.

**Open.**
Whether line `919` (`params_res[tracked].rec >= 0`) can be reached in practice, and the theoretical `PARK_SEL` (`0x01000000`) overlap if `tok_ident` ever exceeded `16M` tokens.

## `sym_unpark`

- hash: be598de0b8
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Reconstructs the file-scope function `Sym` `s`, its function-type `Sym` `f`, and its parameter `Sym`s from the tagged `ParkedProto` on `ts->sym_identifier`, frees the `ParkedProto`, splices the rebuilt `Sym`s at the bottom of `global_stack`, and sets `ts->sym_identifier = s`.

**Needs.**
1. `ts->sym_identifier` actually holds a valid `ParkedProto *` tagged with bit 0 (`SYM_IS_PARKED`), and `sym_unpark` is never called twice on the same `ts` without re-parking.
2. Every field of `s`, `f`, and each parameter `p` that `sym_park_proto` allowed or saved is restored to the exact representation callers expect (`v`, `type`, `r`, `vreg`, `a`, `f`, `yasc`, `sym_scope`, `next`, `prev`, `prev_tok`), and `rec` is freed once.
3. Parameter `Sym`s and `f` are chained in `global_stack` order (bottom-up: `param[0]`, ..., `param[n-1]`, `f`, `s`, with `f->next` pointing to `param[0] -> ... -> param[n-1] -> NULL`) and handle `nb_params == 0` (`bottom == f`).
4. The rebuilt chain is spliced below everything on `global_stack` (`bottom->prev = NULL`, `gs_bottom = bottom`), handling `global_stack == NULL` and stale/NULL `gs_bottom`, and `gs_bottom` is never left dangling if `global_stack` is later popped.
5. `ts->sym_identifier` is updated to `s` before returning `s`, so `sym_push` / `global_identifier_push` / `nested_link` / `sym_find` chain or read `s` normally.

**Checked by.**
1. All callers (`symtab.c:1173,1524,1553`, `attr_merge.c:555`, `nested.c:234,500`) guard with `SYM_IS_PARKED(ts->sym_identifier)`; `sym_unpark` (`1035`) untags with `~(uintptr_t)1` and replaces `ts->sym_identifier` at `1098`.
2. `1040-1083`: allocates and zero-initializes `f`, each `p`, and `s`; restores `p->v` (masking out `PARK_*` and ORing `SYM_FIELD`), `p->yasc`, `p->type`, `p->r = VT_LOCAL | VT_LVAL`, `p->vreg = -1`, `p->a.param_volatile`, `p->sym_scope`, `f->v = SYM_FIELD`, `f->type = rec->ret`, `f->vreg = -1`, `f->a = rec->fa`, `f->f = rec->f`, `s->v = ts->tok`, `s->type.t = rec->t`, `s->type.ref = f`, `s->r = VT_CONST | VT_SYM`, `s->a = rec->a`, and frees `rec` at `1083`. Exact agreement with `sym_park_proto` is also checked by `#ifdef TCC_PARK_VERIFY` (`symtab.c:1001-1030`).
3. `1042-1074`: `bottom` records the first parameter (or `f` when `nb_params == 0` at `1072-1073`); `p->prev = below` and `*plast = p` build `s->prev == f`, `f->prev == p[n-1]`, ..., `p[0] == bottom`, and `f->next == p[0] -> ... -> p[n-1] -> NULL`.
4. `1086-1097`: sets `global_stack = s` when `global_stack == NULL` (line `1087`), otherwise walks from `gs_bottom ? gs_bottom : global_stack` to the tail (`gs_bottom->prev == NULL`), links `gs_bottom->prev = s`, sets `bottom->prev = NULL`, and caches `gs_bottom = bottom`. Note: `state.c:535` pops all of `global_stack` at TU end before `sym_parked_free_all` (`1139`) clears `gs_bottom = NULL`; `recover.c:1056` only pops down to `b` (`>= gs_bottom` unless `b == NULL`).
5. `1098-1099`: `ts->sym_identifier = s; return s;`.

**Tried.**
- `out/p5.c` (verdict `same`, 53/54 lines): unparked a 0-parameter prototype (`bottom == f`, line `1073`). Line `1087` (`global_stack == NULL` on unpark) did not run because `tccdefs_.h` startup pushes symbols onto `global_stack` before user code begins.
- `out/p2.c`, `out/p3.c`, `out/p6.c`, `out/p7.c`, `out/p8.c`, `out/p9.c` (verdicts `same`): unparked 0-, 1-, 3-, 10-, and 40-parameter prototypes (C and `#pragma yasc`) via `sym_find`, `sym_push` (local shadowing), `nested_link`, and `external_sym` redeclaration/definition.

**Open.**
Nothing.
