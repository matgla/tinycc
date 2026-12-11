# source/frontend/gen/expr/unary.c

## `unary`

- hash: 90bf5c0c97
- status: draft
- report: neg-plus-float-vector-half-lose-signed-zero.md, address-of-generic-const-element-loses-offset.md, paren-address-of-const-element-loses-offset.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Parses one unary/postfix expression, applies the prefix and postfix operators to the value stack and turns special lvalues into rvalues.

**Needs.**
1. `-x` on any floating operand (scalar, complex, vector, half) flips the sign and is not `0 - x`.
2. `+x` on any floating operand leaves the value, signed zero included.
3. `-x` / `~x` / `+x` on integers have the promoted (or bit-precise) type of the operand.
4. `!x` is the exact negation of x's truth value, NaN compares included.
5. The operand of `&` stays an lvalue with its offset, however it is wrapped.
6. The `&` flag does not leak into subexpressions (indices, arguments).
7. `+x` yields an rvalue: a later write to x cannot change it.
8. `~` on complex is conjugation, `-` on complex negates both parts.
9. A `__rodata_relative` / self-relative lvalue becomes its pointer before any use except `&`.
10. Prefix and postfix `++`/`--` apply to the final lvalue and give the new / old value.

**Checked by.**
1. 1388-1392 for scalar float, double and complex; NOTHING for vector and `_Float16` (bug).
2. 1427 for scalar float; NOTHING for vector and `_Float16` (bug).
3. 1398, 1415, 1429 (`vpushi_of`), vstack.c: vpushi_of; `_BitInt` bit-fields are an open report.
4. vstack.c: gen_test_zero (vstack.c:335-343); NOTHING here shows a VT_CMP of floats is safe to invert.
5. 1319-1322 for the direct operand only; NOTHING for parentheses (known), `_Generic`, `__builtin_choose_expr` (bug).
6. 1321.
7. NOTHING for float operands (1427 leaves the lvalue on vtop).
8. 1388, 1407.
9. 1487-1496, 1537-1545.
10. 1377-1381, 1497-1503 (attribute.c: inc).

**Tried.**
- 4: out/c.c, `!` of double and float compares with NaN, in values and branches: same.
- 5: out/e.c, `&_Generic` / `&choose_expr` of a const element in a function body: same. `&__extension__` (out/b.c): right.
- 7: out/d.c, `+*p` from a statement expression and comma, then a write: same (attacked, not guarded).
- 3: out/f.c unclean (hosts disagree on 64-bit bit-fields), proves nothing.
- 3, 8, 10: out/i.c, integer vectors, complex double, `-(*p)++`, `~++*p`: same.

**Open.**  The yasc paths (1309-1314, 1332-1351, 1505-1508) and 9 (rodata-relative, self-relative) never ran. `+f` of a float stays an lvalue, so `&+f` or `+f = 1` are likely accepted (not run). `-Wunused-value` / `-Warray-bounds` bookkeeping not checked.

## `unary_member`

- hash: 9a9432c5eb
- status: draft
- report: cond-struct-array-member-temp-slot-reused.md, anon-union-member-not-marked-union.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Parses `.name` / `->name` and rewrites vtop from the struct (or pointer) into the member: address plus offset,
member type, qualifiers and access marks (underaligned, union_member, sso_reversed).

**Needs.**
1. The offset is the member's, through anonymous members too.
2. The member type carries the qualifiers of the object.
3. The member type carries the qualifiers of every anonymous struct/union it is reached through.
4. A 64-bit access that may be under 4-aligned is marked underaligned.
5. An access through a union, anonymous ones included, is marked union_member.
6. A temporary struct stays reserved while an address of its member is live.
7. A struct with VLA members: the base is the data pointer and the offset counts the preceding VLAs.
8. A big-endian scalar_storage_order member is marked, and only that one.
9. Array members of a qualified struct have qualified elements.

**Checked by.**
1. struct.c:find_field (lines 55-60 sum anonymous offsets), unary.c:978-980.
2. unary.c:867, 985.
3. NOTHING (find_field returns the inner member only; unary.c:867 reads the outer object's qualifiers).
4. unary.c:897, 1004.
5. unary.c:907, 922, 991: tests the outer type only; anonymous union is the open report.
6. NOTHING (unary.c:947 gaddrof drops the only reference to the slot).
7. unary.c:932, 955-972: direct members only, doubtful for anonymous or nested ones.
8. unary.c:1008, doubtful for anonymous members.
9. unary.c:999-1000.

**Tried.**
- 3: out/q1.c, q2.c: unclean, because gcc keeps the qualifier and clang drops it. out/q4.c: armv8m-tcc fails the
  `volatile int *` static assert, as clang does and gcc does not. No hit is possible against these hosts.
- 6: out/r1.c, s2.c: o0 (new report). out/s1.c (two struct-returning calls) and s3.c (scalar members of two `?:`): same.
- 1, 4: out/q3.c (packed struct in an anonymous union, 64-bit): same. out/r2.c: unclean (my UB), not rerun.
- 2, 9: out/r3.c (volatile struct, 2-D array and bit-field across longjmp): same.

**Open.**
- Condition 3 is a divergence from gcc (`volatile struct { int x; };` loses volatile, `const` stays writable by type).
  Worth a decision, although the judge cannot confirm it.
- 7 and 8 not run: clang rejects VLA members and ignores scalar_storage_order.
- Weak: lines 841-847 and the yasc / lifetime / warning paths (roughly 860, 917-918, 1027-1053, 1069-1116) never ran.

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
