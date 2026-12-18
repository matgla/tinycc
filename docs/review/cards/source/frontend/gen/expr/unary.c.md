# source/frontend/gen/expr/unary.c

## `unary`

- hash: 90bf5c0c97
- status: draft
- report: paren-address-of-const-element-loses-offset.md, paren-flexible-member-subscript-bounds-checked.md, complex-narrow-int-unary-plus-minus-promotes-to-complex-int.md, neg-plus-float-vector-half-lose-signed-zero.md, extension-prefix-op-stale-copies.md, unary-plus-float-keeps-lvalue.md, address-of-generic-const-element-loses-offset.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-14
- kind: reports

**Says.**  Parses one unary expression (prefix operators, else `unary_primary`) and its postfix operators, leaving its value or lvalue on `vtop`.

**Needs.**
1. Everything `&` allows its operand (lvalue kept, one past the end) holds when the operand is parenthesized.
2. A flexible-like member stays unchecked when the member access is parenthesized.
3. Unary `-` / `+` give the operand's promoted type; a complex or bit-precise type is not converted to `int`.
4. Unary `-` / `+` on floating operands (scalar, vector, half) keep signed zero.
5. `~` of a complex is the conjugate, of anything else xor with -1 in the operand's type.
6. `!` is the exact negation, also of a pending float comparison with NaN.
7. `+` gives a value, not the operand's lvalue.
8. `+` of a pointer is refused.
9. A `__rodata_relative` / self-relative lvalue is read as its pointer unless it is the operand of `&`, and is never written.
10. `&` of a reverse-order or self-relative object is refused; a packed member's address is marked.
11. The `&` flag does not leak into nested expressions.

**Checked by.**
1. NOTHING (lines 1325-1328, 1457; reports 1 and paren-address-of-const-element).
2. NOTHING (line 1487 is local to one `unary()`; report 2).
3. Bit-precise: lines 1404, 1423, 1435 (`vpushi_of`). Complex under `-` / `+`: NOTHING (report 3).
4. Line 1396-1398 for scalar `-`; vector and `_Float16`: NOTHING (neg-plus-float-vector-half report).
5. Lines 1415-1424.
6. `vstack.c: gen_test_zero` (inverts `cmp_op`; its correctness for floats is left to the backend's condition codes).
7. NOTHING for floating operands (line 1433 skips the operation, the lvalue stays; unary-plus-float-keeps-lvalue.md).
8. Line 1431.
9. Lines 1493-1502, 1543-1551.
10. Lines 1446-1452 and `unary_take_address` line 149.
11. Lines 1325-1328, 1542.

**Tried.**
- 6: `!(a<b)` and the other comparisons, float and double with NaN, long long, `&&` of them: same.
- 7: `__typeof__(+const_float)` assigned to, `+volatile_double`, `sizeof(+x)`: same. No valid program found where a later store changes the value of `+x`.
- 4 (scalar): -0.0 in static initializers and at run time: same.
- 3 (bit-precise, not bit-fields), int vectors, `++` / `--` on `_BitInt`, float and pointer: no difference that is unary's.
- 3 (complex): `out/cplx.c`, `out/cplxplus.c` (o0): `sizeof(-c)`/`sizeof(+c)` 8 is report 3; their other wrong lines
  (parts of the argument after a `_Complex char`) are complex-narrow-int-argument-size-differs-caller-callee.md.
- Known bugs met, not unary's or already open: `_BitInt` bit-field under `-` / `~` gives `int` (bitint-bitfield-promoted-to-int.md, out/notneg.c); `_Complex char` argument shifts the next one (complex-narrow-int-argument-size-differs-caller-callee.md, out/cplxarg2.c, cplxarg3.c); `unsigned short` vector element with a variable index is sign-extended at -O1/-O2/-Os (flat-deref-indexed-scaled-load-drops-unsigned.md: `ldrsh.w r1, [r5, r4, lsl #1]` at -O1, and `-fno-indexed-memory`
  makes out/vrd.c, vecbit.c, vloopneg.c, vloopxor.c right; verified 2026-12-14).

**Open.**
- Never run: the yasc prefix paths (lines 1315-1357), self-relative and `__rodata_relative` handling (1495-1502, 1546-1551), slice members (1513-1515). Conditions 9 and the self-relative half of 10 are unattacked: weak there.
- `-Warray-bounds=2` through `&(a[i])` reads the same dropped flag as report 1; not run.
- `-Wunused-value` / `uv_effects` bookkeeping not checked.
- (carried over from the 12-08 card) `&+f` and `+f = 1` on a float are accepted (unary-plus-float-keeps-lvalue.md); not run here.

## `unary_member`

- hash: af51f81a08
- status: draft
- report: vla-struct-anonymous-member-offset.md, vla-struct-nested-member-static-size.md, anon-struct-last-array-taken-flexible.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-15
- kind: fact

**Says.**  Rewrites the struct (or, for `->`, pointer) on vtop into the named member, with its offset, type, qualifiers and access marks; returns 1 for a flexible-like array member, 0 otherwise, -1 for a yasc method call.

**Needs.**
1. The operand is a struct/union (`->`: a pointer to one) and has the member.
2. The operand is an lvalue.
3. The offset added is the member's own, through anonymous aggregates too, in fixed and in VLA structs.
4. A VT_LOCAL lvalue of a VLA struct taken at line 934 is the slot of its data pointer, not the object.
5. A struct that holds a VLA struct at any depth is treated as variably sized.
6. The result has the object's const/volatile, on array elements too.
7. It also has the qualifiers of the anonymous members on the path.
8. An array or VLA member is not an lvalue.
9. A member that may be under-aligned is marked so.
10. A member reached through a union is marked union_member.
11. A scalar (or scalar array) member of a reverse-storage-order struct is marked byte-reversed.
12. A flexible-like array is one that ends the object's struct.
13. A method-call probe consumes the `.`/`->` exactly once.

**Checked by.**
1. indir.c: indir (`expect("pointer")`); struct.c: find_field (line 884).
2. Line 868.
3. Fixed structs: lines 884, 980 (find_field sums the anonymous offsets). VLA structs: NOTHING; lines 961 and 970 see direct members only (bug).
4. Line 934 tests VT_LOCAL only, not that the value is a slot: doubtful.
5. NOTHING; struct_copy.c:28-37 struct_has_vla_member sees direct members only (bug: vla-struct-nested-member-static-size.md).
6. Lines 867, 987, 1005-1006.
7. NOTHING (find_field passes no qualifiers up).
8. Line 1062.
9. Lines 894-898, 1010.
10. Lines 909, 924-925, 996-997; struct.c: find_field (via_anon_union).
11. Line 1014.
12. Lines 929-932; `!s->next` is only "last in the list it was found in": not sufficient (bug).
13. Line 873 (name_read).

**Tried.**
- 3: vanon.c `o0` (8123 / 28133), vanon_after.c `o0` (VLA before an anonymous union; `77 4 8` / `77 4 16` at every level): vla-struct-anonymous-member-offset.md; vheap.c same (`->`, VLA before a named union).
- 4: vexpr.c (`s.a`, `(0,s).a`, `(s=t).a`, statement expression), varr.c (VLA array of VLA structs): same. vnest0.c, vnest.c (`o.in.a`): same, line 940 not reached.
- 5: vnest2.c `o0` (`w` overwritten by `o.in.v[i]`): vla-struct-nested-member-static-size.md. vnest2_lv.c, vanon_lv.c same.
- 7: qanon.c `unclean`: gcc qualifies `p->x` (const) and `p->y` (volatile) under `_Generic`, clang does not. No report.
- 12: anonflex.c `o0` (warning missing): anon-struct-last-array-taken-flexible.md; anonflex_lv.c same. flexun.c (first array of a trailing union): same.
- 6: quals.c same. 9: packarr.c `unclean` (misaligned access, proves nothing). 10: pun.c same.

**Open.**
- Not attacked: 11 (no host pair: clang has no scalar_storage_order); packed-member and cast-align notes (lines 1103-1106); unused and object-size records (1109-1112).
- Never ran in any judged program: 841-847 (yasc method call), 860-861 (packed base), 871 (ubsan), 877-880 (yasc member alias), 886 (deprecated member), 919-920 and 1000 (yasc tagged unions), 1033-1035, 1040-1042, 1047-1049, 1053-1054, 1057-1059, 1068, 1072, 1075-1082, 1087-1101, 1104-1106, 1110, 1115-1122 (lifetime chains, `-b`, packed/cast-align notes, records).
- 7: whether a `volatile` anonymous struct gives volatile accesses in tcc's code was not checked (gcc's types say it should).
- A VLA inside an anonymous member only (no direct VLA member) was not run; by line 934/957 it would get the static layout.
- ubsan marking (line 871) and `-b` (1065-1068) not run.

## `union_cast_member_type`

- hash: 7dfa5a290c
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: reports

**Says.**  Returns the unqualified type of the first union member whose type matches the lvalue-converted type of vtop, or reports an error if no member matches.

**Needs.**  1. union_type is a union with at least one member.
2. vtop's type (after array/function decay) matches one member's type.
3. The matching member is not a bitfield.

**Checked by.**  1. `unary_union_cast` calls this only when the operand is not already the union type (L201–208).
2. NOTHING.
3. L44 tests `!(f->type.t & VT_BITFIELD)`.

**Tried.**  For 2: r1_3.c ran 9/13 lines (not 36–37, 40, 51), r2_4.c ran 9/13 (not 36–37, 40, 51), r1_6.c ran 10/13 (not 36–37, 51), r1_8.c ran 11/13 (not 40, 51); the array/function decay path (34–40) and the no-match error (51) were never reached.

**Open.**  The array/function decay path (lines 34–40) and the error path (line 51) were not exercised by any program.

## `fe_subscript_bounds`

- hash: 9d401b02c8
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns the element count of a constant-index subscript into an array of known size, writing the index and type string, or -1 if the shape does not apply.

**Needs.**  1. The base is a non-VLA array of known positive size.
2. The index is an integer constant.
3. The base is not a union member.

**Checked by.**  1. L78 tests `!(base->type.t & VT_ARRAY) || (base->type.t & VT_VLA) || !base->type.ref || base->type.ref->c < 0`.
2. L79 tests `!fe_int_const(ix)`.
3. L79 tests `base->union_member`.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `fe_ab_site_begin`

- hash: 8f094a1ffe
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns the IR bounds-check site id for a subscript whose index is a non-constant local or temp on an array of known size, or -1.

**Needs.**  1. The base is a non-VLA array of known positive size, not a union member.
2. The index is not a constant.
3. The index is a local variable or temp vreg (not a member or param of a different type).
4. IR is enabled with ab_on set.

**Checked by.**  1. L103–104 tests array/VLA/size/union_member.
2. L104 tests `fe_int_const(ix)`.
3. L106–120 tests index btype, bitfield/vector flags, and vreg type.
4. `unary_subscript_end` L1189–1191 tests `tcc_state->ir && tcc_state->ir->ab_on && !flex && !nocode_wanted && !tcc_state->in_inline_expansion && fe_eval_checks_wanted()`.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `unary_take_address`

- hash: 231dfbf9c9
- status: draft
- report: vla-address-of-gives-slot-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Turns vtop (an lvalue, array or function) into a pointer to it: marks the underlying local address-taken (or defers that mark inside an atomic's inline pointer argument), registers the nested trampoline, and converts the type with mk_pointer/gaddrof.

**Needs.**
1. A non-array, non-function operand is an lvalue (or a const-symbol rvalue is turned back into one).
2. Every local/param whose address escapes is marked addrtaken (IR vreg and Sym), unless the deferral is later proven pure.
3. The deferred mark is undone only when the atomic argument is exactly one `&local` with no other code.
4. The pointer type is a pointer to the operand's type; the address of a VLA/array/function is the object's address.
5. A reverse-storage-order scalar's address is refused (except constant offsetof form).
6. Two names for one object (alias, block-scope extern) both reach the object when `&` is taken.
7. objsize tracking of a followed pointer variable is dropped when `&p` is taken.
8. A VLA operand yields the address of the array (base pointer), not of the slot.

**Checked by.**
1. 140-147 (test_lvalue at 147)
2. 152-167; deferral 156-162 with atomic.c: atomic arg parsing (pure test at 430-433)
3. atomic.c: atomic arg parsing (not in this function)
4. 173 (mk_pointer) + gaddrof
5. 149-150
6. NOTHING (no line; &alias gives its own symbol)
7. 135-137, 184-185
8. NOTHING (known report)

**Tried.**
- 2: &local in __atomic_store/load/compare_exchange value args with offsets, ?:, comma, nested atomic (a1, a2): same.
- 2: yasc methods mutating locals, array elements, params (y1): same.
- 4/6: &*&g, &(*arr), &arr[i], &"str", &sc const, alias, block extern, struct members (b1, e1, e2, f1, f3): same.
- 5: gcc rejects the same programs tcc does (&sso member), so no valid program reached 149-150 except offsetof; not run valid.
- 8: b3 (&vla, &m[n][2]): o0, known reports vla-address-of-gives-slot-address.md.
- 2 with -fstack-protector-strong (b2): same.
- nested function address (c1): correct output (my first expectation was wrong).

**Open.**  Lines 136-137, 150, 155 (partly), 169 (ssp / nested trampoline written only in the tinycc-nested case: stated-output run did not reach it, a nested function in GNU C requires gcc), 180 (-b bounds not buildable) never ran valid. Objsize (7) could not be judged: hosts disagree on __builtin_object_size under ASan. 40 programs not used; weak review of the objsize and bcheck parts.

## `is_init_constant`

- hash: 0c46a30892
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns whether sv is a load-time constant acceptable in a static initializer (a plain constant, or an anonymous-object symbol reference).

**Needs.**  1. sv->r indicates VT_CONST.
2. For the anonymous-object path: sv->r also has VT_SYM|VT_LVAL and sv->sym->v >= SYM_FIRST_ANOM.

**Checked by.**  1. L192 tests `(sv->r & (VT_VALMASK | VT_LVAL)) == VT_CONST`.
2. L194–195 tests the combined mask and symbol number.

**Tried.**  r1_3.c ran 3/5 lines (not 194–195), r1_6.c ran 3/5 (not 194–195); the anonymous-object path was never reached.

**Open.**  The anonymous-object recognition path (lines 194–195) was not exercised.

## `unary_union_cast`

- hash: d2afc6be5b
- status: draft
- report: unary-union-cast-temp-slot-reuse-overwrites-live-result.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Turns `(union U)x` into an lvalue of union type: x itself if it already has the union type, a static anonymous object in a constant initializer, a retyped vtop under nocode_wanted, else a store of x into a stack temp that is pushed as a union lvalue.

**Needs.**
1. A member whose unqualified type is compatible with the decayed operand type exists (else error); bit-fields are not chosen; the member's qualifiers are dropped.
2. Static-initializer path: only a constant or symbol address (or anonymous object) is copied; the union's remaining bytes are zero; size/alignment of the union, not of the member.
3. Local path: the temp slot has the union's size and alignment and stays reserved while the returned lvalue is live.
4. The operand is stored with the member's type (no conversion changes the value); array/function operands decay first.
5. nocode_wanted path emits nothing and leaves the right type (sizeof, dead branches).
6. The result carries the cast's union type (qualifiers of the cast type kept).
7. Operand's side effects are evaluated exactly once.

**Checked by.**
1. 44 (bit-fields skipped), 47 (qualifiers dropped), 51 (error); decay 34-40.
2. 192-195 (is_init_constant), 216/220 (size, align), 223 (init_putv).
3. NOTHING (get_temp_local_var at 235 hands out the same slot to the next cast: known bug)
4. 237 gen_cast(&mtype), 246-248 vstore.
5. 226-229.
6. 251.
7. 237, 246-249 (single vstore, vtop-- drops the copy).

**Tried.**
3. a3.c `((union U)a).i + ((union U)b).i*100` gives 202 instead of 201 even at -O0: the known report. Variants with a loop, one cast per statement, `?:` arms, array initialisers of union casts: ok (only simultaneous live results clash).
- Static: string literal, double, long long, float, array/function address, nested in arrays and structs, local static (a1, b2): ok.
- Struct member and struct return as operand, const volatile operand, enum and unsigned members, VLA/array/function-to-pointer decay, volatile operand, side effects x++ (a2, c1, c2): ok.
- nocode_wanted: sizeof, typeof, `0 ? :`, `if (0)`, `&&` short circuit (b1, d1): ok.
- Cast of a union value (line 204 path) ran in d1 m3 (the judge reports 204 not reached, by compare_types being true only for the same union; (union U)u as an operand of an identically typed expression): ok.

**Open.**
Line 204 and 228 reported unreached by the judge in some runs (nocode path in a static initializer, global_expr with non-constant operand) are not shown. The bit-field-operand and unsigned/int-mismatch rejects match gcc, not tried further. Plain char operand differs host/ARM (b1.c g11 prints 253 for -3, verdict `o0`: plain char is unsigned on ARM, implementation-defined; test error of mine, not a bug). a3.c `o0` is the known unary-union-cast-temp-slot-reuse-overwrites-live-result.md.

## `unary_paren_type`

- hash: b71d4e28bc
- status: draft
- report: overaligned-local-slot-not-aligned.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  After '(' it reads a type name; returns NOT_TYPE with nothing read if none, else for `{` it builds the compound
literal (local or constant storage), for sizeof/alignof pushes the type, otherwise says cast or union cast.

**Needs.**
1. parse_btype failure consumes nothing, so the caller can parse an expression.
2. `auto` and other initializer-only specifiers are refused in a type name.
3. The abstract declarator is fully read and ')' is passed before `{` is tested.
4. A compound literal gets storage by scope: VT_CONST at file scope, VT_LOCAL in a function; lvalue unless array.
5. Declaration attributes of the specifiers do not leak into the literal's initializer (ad cleared).
6. An unevaluated literal (sizeof/typeof/_Generic) at file scope emits no data, in a function no code or side effects.
7. The literal's storage honours the type's alignment.
8. Incomplete array type `(T[]){...}` is completed from the initializer before the caller sees it.
9. A constant vector literal's stores are recorded only when the object is the anonymous slot found.
10. sizeof/alignof of a type with a VLA dimension pushes the type with the dimension's size evaluated once.

**Checked by.**
1. btype.c: parse_btype returns 0 (line 276 returns before any further token read)
2. 278 btype_no_auto
3. 281-282
4. 289-295
5. 296
6. 301-305 (file scope); function scope: caller nocode_wanted (unary.c callers), not this function
7. NOTHING (decl_initializer_alloc's slot; known overaligned-local-slot-not-aligned.md)
8. 304 decl_initializer_alloc (type updated through pointer)
9. 310 find_sv_vec_literal_init
10. 281 type_decl

**Tried.**
7. S16/S32 aligned structs and arrays of them as literals and named locals (out/b1.c, b2.c, c1.c) and
   `(int __attribute__((aligned(16))) [2]){..}` (a2.c `al`): judge `o0`, misaligned at -O0 when over-aligned > 8; same
   fault for named locals, so it is the known slot report, not this function.
6. sizeof/typeof/_Generic of literals with side-effecting initializers, function and file scope (a1, d1): same.
8. `(int[]){..}` sizeof, file-scope pointers, nested literals in initializers, in loops, switch, goto (a1, a4, b3, d1): same.
9. constant vector literals fused with arithmetic and through a pointer to a literal (a3, e1): same, line 311 ran.
10. sizeof(int[k++ + n]), pointer-to-VLA casts of a literal (a2, d3): same.
4. static-storage literals at file scope and in static initializers (a1; b4 rejected, my program invalid).

**Open.**  yasc paths (yasc_paren_type_*, yasc_src_object_check) were not run: no yasc program written. Lines 314-319
(sizeof/cast returns) got only incidental coverage. a2.c's `o0` (`al`: hosts agree on 1, tcc 0) is the same
known over-aligned slot report. The earlier local-model card was not read.

## `packed_member_is_vtop`

- hash: c4b834f4c9
- status: draft
- report: unary-union-cast-temp-slot-reuse-overwrites-live-result.md
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns whether vtop is still the same lvalue left by the last packed struct member access.

**Needs.**  1. packed_member_last.set is true.
2. vtop matches the stored SValue in r, vr, type, c, and sym.

**Checked by.**  1. L480 tests `packed_member_last.set`.
2. L480–481 tests all fields.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `packed_member_note`

- hash: e22be4b646
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Records alignment and struct info when a packed struct member's guaranteed alignment at its place is below its natural alignment.

**Needs.**  1. The member is not a bitfield.
2. The computed place-alignment is strictly below the member's natural alignment.

**Checked by.**  1. L492 tests `field->type.t & VT_BITFIELD`.
2. L502 tests `align >= malign`.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `array_member_note`

- hash: 16137a3a60
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Records the guaranteed alignment of an array member's place for -Wcast-align diagnostics.

**Needs.**  1. (No guard; the function always records when called.)

**Checked by.**  NOTHING.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `yasc_tchain_is`

- hash: 9782d613ed
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns whether sv matches the stored tagged-union chain SValue.

**Needs.**  1. yasc_tchain.set is true.
2. sv matches in vr, r, and c.

**Checked by.**  1. L553 tests `yasc_tchain.set`.
2. L553–554 tests vr, r, c.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `yasc_tchain_set`

- hash: d34e1f86e9
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Stores or clears the tagged-union chain SValue from vtop.

**Needs.**  1. (No guard beyond the on parameter.)

**Checked by.**  NOTHING.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `yasc_chain_untagged`

- hash: 94931b1e36
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns whether the union chain before this access crossed an untagged union.

**Needs.**  1. (No guard; delegates to yasc_tchain_is or sv->union_member.)

**Checked by.**  NOTHING.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `lt_sub_begin`

- hash: 8c378e4650
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Records the start of a lifetime subscript chain entry for -Wlifetime checking.

**Needs.**  1. IR is enabled and lt_on is set.
2. A chain is already set with a valid name.
3. vtop is an array (not VLA) matching the chain's vr/r/c.
4. The element size is positive.

**Checked by.**  1. L605 tests `!tcc_state->ir || !tcc_state->ir->lt_on || nocode_wanted`.
2. L605–606 tests `!lt_chain.set || lt_chain.ixsize || !lt_chain.name[0]`.
3. L606–607 tests array/VLA and vr/r/c match.
4. L610–611 tests `elsize <= 0`.

**Tried.**  r1_2.c ran 7/14 lines (not 606–613), r2_1.c ran 7/14, r1_3.c ran 7/14, r1_4.c ran 7/14, r1_5.c ran 7/14, r1_6.c ran 7/14, r1_7.c ran 7/14, r2_2.c ran 7/14, r2_3.c ran 7/14, r2_5.c ran 7/14, r2_6.c ran 7/14; the recording block (612–613) never ran because the chain-match condition (606–607) was always false.

**Open.**  The chain-match recording path (lines 606–613) was not exercised because no program set up a valid lt_chain before a subscript.

## `lt_sub_end`

- hash: fc4b9970fa
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Completes a lifetime subscript, updating the chain with the element's cumulative offset and index notation.

**Needs.**  1. The matching lt_sub_begin set .on.
2. For constant indices: the index is in range [0, 0xffff].
3. IR is enabled and lt_on is set.

**Checked by.**  1. L622 tests `!lt_sub[n].on`.
2. L624 tests `k < 0 || k > 0xffff`.
3. L622 tests `!tcc_state->ir || !tcc_state->ir->lt_on`.

**Tried.**  r1_2.c ran 5/16 lines (not 624–636), same partial coverage in r1_3.c, r1_4.c, r1_5.c, r1_6.c, r1_7.c, r2_2.c, r2_3.c, r2_5.c, r2_6.c; the recording block (631–636) never ran because lt_sub[n].on was always 0.

**Open.**  The recording path (631–636) was not exercised.

## `lt_chain_ntok`

- hash: abeea1be1c
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Builds a dotted member-name token for -Wlifetime diagnostic messages.

**Needs.**  1. in_chain is true and lt_chain.name is non-empty.

**Checked by.**  1. L644 tests `!in_chain || !lt_chain.name[0]`.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `yasc_w1c_member_of`

- hash: 0ae60d2f5e
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns the w1c bits and field tokens for a store destination that was a previously noted w1c member.

**Needs.**  1. dst matches a recorded w1c member entry in vr, r, and c.

**Checked by.**  1. L677–678 tests vr, r, c match.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `yasc_w1c_member_note`

- hash: 43d19ec9ed
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Records w1c bit annotations for a struct member whose object has w1c bits at its place.

**Needs.**  1. The member has positive size and is not a bitfield.
2. yasc_reg_w1c_mask returns nonzero bits for the member's place.

**Checked by.**  1. L694 tests `!(vtop->type.t & VT_BITFIELD) && sz > 0`.
2. L695–699 tests bits != 0 after masking.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `yasc_reg_member_check`

- hash: d9d00a2481
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: reports

**Says.**  Warns when a read-only register field is written or a write-only register field is read.

**Needs.**  1. The member is a register field with RO or WO access.
2. The current token indicates a write (for RO) or read (for WO).
3. The warning is enabled.

**Checked by.**  1. L713 calls `yasc_reg_access(st, s->v & ~SYM_FIELD)`.
2. L714–715 determine reads/writes from tok.
3. L716 tests `!tcc_warn_wanted(warn_register_access)`.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `yasc_last_tag_is`

- hash: 7b88156fde
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns whether sv matches the last-read tagged union tag SValue.

**Needs.**  1. yasc_last_tag.set is true.
2. sv matches in vr, r, and c.

**Checked by.**  1. L748 tests `yasc_last_tag.set`.
2. L748–749 tests vr, r, c.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `yasc_local_of`

- hash: 3d4c5f04c7
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns the vreg of a local integer variable named by sv, or -1.

**Needs.**  1. sv->vr is a valid local-variable vreg.
2. sv's type is an integer btype.

**Checked by.**  1. L755 tests `sv->vr < 0 || TCCIR_DECODE_VREG_TYPE(sv->vr) != TCCIR_VREG_TYPE_VAR`.
2. L755 tests `!is_integer_btype(sv->type.t & VT_BTYPE)`.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `yasc_stmt_forget`

- hash: 8bc3fb1379
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Clears the last-read tag record and the w1c member list at statement or declaration boundaries.

**Needs.**  1. (No guard.)

**Checked by.**  NOTHING.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `yasc_tag_store_note`

- hash: f521a8f38a
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Records or clears the tag-identity of a local variable when a value is stored into it.

**Needs.**  1. dst is a local integer variable.
2. src is or is not a tag value (determines whether the store preserves or clears tag identity).

**Checked by.**  1. L773–774 calls `yasc_local_of(dst)`.
2. L777 calls `yasc_last_tag_is(src)`.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `yasc_tag_switch_of`

- hash: de6ef52a43
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns the tagged-union index+1 if sv is a tag value (directly or via a recorded tag-identity local), else 0.

**Needs.**  1. sv matches the last tag or a recorded tag-identity local.

**Checked by.**  1. L802 calls `yasc_last_tag_is(sv)`.
2. L804–806 searches `yasc_tag_locals`.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `yasc_note_tagged`

- hash: 20dd4fdfcc
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Notifies the IR about a tagged-union member usage for the tag-check pass.

**Needs.**  1. vtop is a temp, local, or symbol reference (or m >= 0 for the "said" path).

**Checked by.**  1. L816–823 dispatches on vtop's representation.

**Tried.**  Did not run in any program.

**Open.**  INCOMPLETE: no program reached this function.

## `subscript_index_objsize`

- hash: 78187b2488
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Parses the index expression of a subscript while suppressing objsize tracking on it.

**Needs.**  1. objsize_ctx is set (guaranteed by the caller).

**Checked by.**  1. `unary_subscript` L1282 tests `objsize_ctx`.

**Tried.**  r1_2.c ran 8/8 lines, r1_4.c ran 8/8, r2_1.c ran 8/8, r2_5.c ran 8/8; all lines ran.

**Open.**  nothing.

## `unary_subscript`

- hash: 8ecdf234c9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Parses the postfix `[index]` of unary(): runs the index expression, then gen_op('+') and indir() to leave the element lvalue, around the lifetime, bounds, packed-member, unused-variable and yasc union/slice bookkeeping.

**Needs.**
1. A global array/pointer reached by `[`, whose pointee is not const, is marked possibly_written, whichever operand is the base (`i[g]`).
2. lt_sub_n/lt_sub stack stay balanced on every path (yasc early return, depth over 8) and lt_chain is restored for the element only if the base was the chain end.
3. fe_lval_tok, objsize_rec/objsize_ctx and the unused-part state are restored after the index expression.
4. -Warray-bounds: index and element count are of the same base; one-past-end is allowed only for a plain `&a[n]`; unevaluated operands warn nothing.
5. The packed-member alignment of the element is computed from the index and element size, so an underaligned element is not accessed with LDRD/STRD.
6. The lifetime constant index lt_idx is the value of the index, and no chain is kept when the base is a vector.
7. via_union / yasc tchain flags are taken before the index parse and applied to the element.
8. The ab_site (-Warray-bounds=2) range [start,end] covers exactly the IR of base+index.

**Checked by.**
1. 1177-1185 looks only at vtop[-1]: for `i[g]` the sym is vtop, so the mark is NOT set here (fe_subscript has no swap); in the programs the write was still seen, so vstore/indir poisoning covers it (not proven in this function).
2. 1261 / 1275 / 1197 (lt_sub_end decrements on both paths); 599-608 sets on=0 first, 622 checks depth.
3. 1260, 1286, 1267-1272, 1198-1199 (unused_part_end).
4. fe_subscript_bounds 62-90, 1158, 1224-1229; the `a+k` pointer case rests on fe_aptr matching (op.c fe_array_ptr_bounds), not on this function.
5. 1252-1257, 1200-1214; only the constant-index case is exact, a variable index uses esize (1203).
6. 1155-1157.
7. 1246-1248 before the index, 1289-1295 after.
8. NOTHING in this function for a rolled-back IR (tcc_ir_ab_site 169); 1189-1194 only.

**Tried.**
1. a1.c, a2.c: `i[g] = v`, `(i+0)[g] = v`, `&i[g]` on a static initialised array with a reader folded elsewhere: same.
2. c2.c: 12-deep a[a[...]] and 3-D index with swapped and comma indices: same.
3. c3.c: side effects in the index (`k++`, `i = 1, i`, `+=`) on struct members: same.
4. b1.c: stale fe_aptr from `a+2` in an earlier scope against `((int*)w)[6]`: no false warning.
5. b2.c, b3.c: zero-length and [1] trailing arrays, "abc"[3], &a[2][3], (a+k)[-k], sizeof(a[4]): no false or missing warning.
6. c1.c: -fsanitize=bounds with packed array members, `i[p->a]`, vector subscript: same.
7. d1.c: -Waddress-of-packed-member on `&p->a[i]`, nested packed element: same.

**Open.**  Lines 1242-1243, 1267-1279, 1290, 1293-1294 (the yasc paths) never ran: no yasc program was written, so the union/slice/tchain conditions (7) are untested. The -Wlifetime chain (2, 6) was not run with a diag program. Needs 8 only through plain loops, none with -Warray-bounds=2 under inline expansion. Weak: the function mostly feeds warnings, and no miscompile was found.

## `unary_generic`

- hash: 50c040c1a4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Parses `_Generic(ctrl, T: e, ..., default: e)`: types ctrl without code, drops qualifiers/array/function
type, picks the one matching association (or default), and re-parses only that expression from saved tokens.

**Needs.**
1. The controlling expression is not evaluated (no code, no side effects).
2. Its type gets lvalue conversion: array/function decay, top-level qualifiers dropped.
3. Matching is by exact type: long vs int, long double vs double, enum, typedef'd anonymous structs, pointers to
   differently qualified types stay distinct.
4. default is used only when nothing matches, wherever it stands in the list.
5. Duplicate default / double match / no match is diagnosed.
6. Only the chosen expression is compiled; the others produce no code or diagnostics, and the token stream resumes
   right after `)`.
7. The result keeps the chosen expression's value category (lvalue, address constant, constant expression).
8. nocode_wanted is restored after the controlling expression (constant-wanted context is unchanged).

**Checked by.**
1. unary.c:400 expr_type (nocode_wanted++, unevaluated_operand++)
2. unary.c:401 convert_parameter_type
3. unary.c:427 compare_types(..., 0)
4. unary.c:414-415, 440-442 (default's learn is replaced when a match comes later)
5. unary.c:411-412, 429-431, 459-464
6. unary.c:442/454 skip_or_save_block, 465-471 begin_macro/end_macro/next
7. NOTHING beyond the tests below (the chosen tokens are parsed by expr_eq at 467, so it is not a copy)
8. unary.c:395-396, 403

**Tried.**
- g1.c: 12 integer/float/enum/qualified/array/struct/function controlling types against a full type table: same.
- g2.c: unevaluated i++/side()/*p, array and pointer qualifier matches, string literal, function decay, `_Generic(..)=`, `&_Generic(..)`, compound literal, nested, string concatenation: same.
- g3.c: static initializers, array size, enum constant, bit-field width, case label, VLA, nested _Generic, `?:` types, void: same.
- g4.c: anonymous struct typedefs, union, complex, long double vs double, pointer types, restrict: same.
- g5.c: -Wunused with unchosen associations (unused_on path, lines 444-451): same.
- g6.c, g7.c: macro arguments, #define inside, default first, braces/commas in a branch, statement expression, function pointer: same.

**Open.**  Error lines 412, 431, 463 never ran (diagnostics of invalid programs, which the judge cannot compare).
Line 441 (tok_str_free of an earlier match) ran only in the "default then match" case. Bit-field controlling
expressions: the hosts disagree (clang/gcc), so not judged. Weak: no bug found, the function is small.

## `unary_paren`

- hash: c356974369
- status: draft
- report: stmt-expr-array-result-no-decay.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Parses what follows '(' : a cast, a compound literal, a sizeof/alignof type operand (returns 1), a GNU union cast, a statement expression, or a parenthesized expression, and leaves its value on vtop.

**Needs.**
1. A cast operand is converted to the cast type exactly once (gen_cast), void casts evaluate and drop the operand.
2. A sizeof/alignof type operand returns 1 and skips the postfix operators.
3. A statement expression is only evaluated when code is wanted; nocode_wanted is restored afterwards.
4. A statement expression's value is an rvalue: an array result decays to a pointer.
5. A statement expression in constant context or outside a function is refused.
6. The closing ')' is consumed on every path.
7. A compound literal is not mistaken for a cast and keeps its lvalue/array-ness (unary_paren_type).
8. Parentheses do not turn a value into a different object (lvalue-ness kept for `&(x)`).

**Checked by.**
1. unary.c:359 (gen_cast)
2. unary.c:336-337
3. unary.c:368, 374-375
4. NOTHING
5. unary.c:369-372
6. unary.c:282, 376, 382
7. unary.c:285-312
8. NOTHING (known: paren-address-of-const-element-loses-offset.md; not re-probed)

**Tried.**
- 4: out/b1.c, b2.c, c2.c, a3.c: sizeof/typeof of `({ T a[N]; a; })` gives N*sizeof(T): new bug stmt-expr-array-result-no-decay.md.
- 3: out/c1.c: statement expressions in sizeof, dead `?:` arms, `&&`/`||` right operands: same as hosts.
- 1: out/a1.c, a2.c: casts of narrowing/float/bool/pointer/function types, `(void)` casts, nested parentheses: same.
- 7: compound literals (struct, array, scalar, `++` on scalar literal, sizeof of literal): same.
- union cast (a3.c f1,f2): same (known temp-slot report not re-probed).

**Open.**  Lines 342-344, 352-354, 358 (yasc-only branches) never ran: all programs were C. Lines 370-372 (error paths) were not run. Union-cast temp-slot reuse and cleanup-before-value reports not re-probed. Judged with 8 programs only.

## `unary_subscript_end`

- hash: 320e33c8c3
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Deciding: finishes `base[index]` by dispatching vector vs scalar subscripting, poisoning `VT_SYM` bases for `possibly_written`, and running `-Warray-bounds`, `-Warray-bounds=2`, `-fsanitize=bounds`, `-Wlifetime`, `-Wunused-but-set-variable`, and `-Waddress-of-packed-member`.

**Needs.**
1. Vector subscript (`vec[i]`) must go to `gen_vec_subscript()`, not pointer `gen_op('+')` + `indir()`.
2. Non-const `VT_SYM` array/pointer bases subscripted in evaluated code must set `possibly_written = 1` in both `base[idx]` and `idx[base]` orders.
3. `-Warray-bounds` and `-Warray-bounds=2` must allow one-past-end `&a[n]` unless followed by `[`, `.`, `->`, `(`, `++`, `--`, and must skip flexible-like arrays (`!flex`) and unevaluated expressions.
4. `-fsanitize=bounds` must pass whether the subscript is a pure address-of (`&a[n]`) without following dereference/member/call postfix ops.
5. `-Waddress-of-packed-member` must compute element alignment from `ss->pm_align` and element offset (`pm_idx * esize` or `esize`) without 32-bit truncation overflow.

**Checked by.**
1. Line 1175 checks `is_vector_type(&vtop[-1].type)` (`i[vec]` is invalid GNU C).
2. Lines 1189-1198 check `vtop[-1]` only (`NOTHING` for `idx[base]` in `vtop[0]`, though `sym_is_const_object` is already false for non-const arrays/pointers).
3. Lines 1170, 1201-1203, 1227-1241 (`skip(']')` precedes the postfix-token check on `addr_operand`).
4. Line 1200 passes raw `addr_operand` to `ubsan_subscript` before `skip(']')` (`NOTHING` checking postfix `[`/`.`/`->`/`(`/`++`/`--`, so `&a[n][0]` passes `addr_ok = 1`).
5. Lines 1212-1226; `(int)(off & -off)` at line 1217 truncates to `0` if `off` is a positive multiple of `2^32`.

**Tried.**  `out/sub_cov.c`, `out/sub_diag.c`, `out/sub_diag2.c`, `out/sub_pm.c`, `out/sub_ubsan.c`, `out/assign_more.c` all `same` (all reachable non-error/non-warning paths covered; lines 1194-1195 `VT_SYM` pointer `p[i]` and 1218 alignment-narrowing `off` not specifically isolated).

**Open.**  `-fsanitize=bounds` on UB `&a[n][0]` passes `addr_ok = 1` at line 1200 (not tested because tests are UB-free).
