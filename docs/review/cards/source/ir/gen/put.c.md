# source/ir/gen/put.c

## `tcc_ir_put`

- hash: 43668eb004
- status: draft
- report: struct-copy-int-chunks-marked-nonpointer-writes.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: rewrites

**Says.**  Appends one IR instruction (op, dest, src1, src2) to the pool; may instead emit a soft-float call, or fold an ASSIGN from the previous instruction's TEMP into that instruction by rewriting its dest. It returns the index.

**Needs.**
1. The ASSIGN that is folded away is not a jump target or the start of a block (no hidden entry, no label between the two instructions).
2. The previous instruction's TEMP dest has no other reader (folding removes its definition).
3. Folding changes no value: the previous instruction writes the new dest's full width and type (narrow char/short/bool dest, float vs int, sub-slot of a complex).
4. A dest that is a negative-vreg stack slot gets the ASSIGN's tag, offset and btype.
5. A LEA of src1 marks src1's vreg address-taken (line 371-374).
6. The alias-class bit goes only on pointer reads and non-pointer scalar writes, never on union members or aggregate-copy chunks.
7. A far (more than 32 KiB) struct operand is rewritten so that its offset is not truncated.
8. dest->type is set so the vreg's float/64-bit/complex flags are right.

**Checked by.**
1. line 379-383: basic_block_start suppresses folding. Its setters are outside this function (not read).
2. NOTHING (line 406 only checks that the TEMP is the previous dest and that src1 is not an lval)
3. line 394 (64-bit width only) and 403 (sub-slot only). Narrow width is NOT checked here; I have not found the caller that guarantees it.
4. line 435-443
5. line 371-374
6. line 119, 113 (union_member, no_strict_aliasing). Aggregate chunks: open report.
7. line 52-74 (ir_put_far_struct)
8. line 263-321

**Tried.**
- 2: `y = x = a+b` and `(x=a+b)` used twice, comma and ternary results, chained assignment (a2.c, a4.c): same.
- 3: narrow dests (uchar, short, bool, schar) as vregs, array elements, struct fields, and address-taken (a1.c, b1.c, c1.c): same.
- 3: float/double/long long/complex mixes, `__imag__` on a complex local and param, hard-float ABI (a3.c, d1.c, d2.c): same.
- 1: ternary, switch, do-while, goto loops, joins (a2.c). The computed-goto program was rejected by the judge for another reason (a4.c, first version) and the rerun with it fixed gave same.

**Open.**
- Lines 437-439 (negative-vreg dest with STACKOFF), 447-453 (width-mismatch branch) and 265-279 never ran in 12 programs. 447-453 looks dead: can_coalesce requires width_match.
- Lines 172-173, 179-180, 185-190 (init_self, yasc vcall, -b) and the soft-float path 214-218 were not exercised.
- Not read: the setters of basic_block_start and prevent_coalescing, and svalue_to_iroperand.
- Weak: the code ran, but narrow and TEMP-reuse cases hit only the common path.

## `ir_ensure_sym_registered`

- hash: d920b95122
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Registers an unregistered anonymous symbol operand in ELF so a later IR reference is valid.

**Needs.**  1. anonymous sym with c==0 gets an ELF symbol before the scope is popped
2. registration not skipped in nocode sections

**Checked by.**  1. line 21 (SYM_FIRST_ANOM, c==0, !check_only). 2. line 26 calls put_extern_sym2 directly, bypassing nocode_wanted.

**Tried.**  anon1.c: string literals/compound literals in dead code, sizeof, unevaluated && branches, block-scope: same.

**Open.**  Line 26 (registration) reached only partly; non-anonymous sym with c==0 not examined.

## `ir_operand_is_stack_addr`

- hash: 464a1da761
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial predicate: operand is a frame address (not an lvalue, no vreg).

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  nothing

**Open.**  nothing

## `ir_put_far_struct`

- hash: d5bd9cba88
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Rewrites a STRUCT local operand with frame offset beyond int16 into an address (non-lvalue) or a LEA'd TEMP read through pointer.

**Needs.**  1. offset outside int16 range detected exactly (line 52-53)
2. LVAL case: LEA temp holds the address, tmp reads at offset 0
3. non-struct/VT_SYM/non-LOCAL operands untouched

**Checked by.**  1. lines 52-53. 2. lines 62-73. 3. line 52.

**Tried.**  far1.c: 70000-byte volatile array before struct locals, copies, by-value args, returns, deref: same, all 21 lines ran.

**Open.**  VT_LLOCAL structs, far struct as dest, structs just under/over the 32767 boundary not tried.

## `ir_put_sso_load`

- hash: bc2d90c42b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loads a byte-reversed lvalue source via gv before it enters the IR.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  nothing

**Open.**  reversed-order storage not exercised (lines 84-85 never ran).

## `ir_put_lvalue_reads_pointer`

- hash: bfc15606c4
- status: draft
- report: union-array-subscript-drops-union-mark.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 when `sv` is a strict-aliasing-enabled, non-union-member lvalue read of a non-bitfield, non-array pointer object, allowing `ir_put_alias_mark_src` to attach `IROP_AUX_ALIAS_PTR` for `ssa:licm_field_ptr` and `ssa:load_cse`.

**Needs.**
1. Strict aliasing must be enabled (`-fno-strict-aliasing` disables marking).
2. `sv` must be a memory lvalue (`VT_LVAL`) of a pointer scalar (`VT_PTR`, not `VT_ARRAY`, not `VT_BITFIELD`).
3. Any lvalue whose access chain crossed a union member (named or anonymous union, nested struct inside a union, or array member inside a union) must have `sv->union_member == 1` so it is never marked.
4. Address-taking ops (`TCCIR_OP_LEA`) must not be marked as pointer reads.

**Checked by.**
1. `put.c:113` (`!tcc_state->no_strict_aliasing`).
2. `put.c:113-114` (`(sv->r & VT_LVAL) && (sv->type.t & VT_BTYPE) == VT_PTR && !(sv->type.t & (VT_BITFIELD | VT_ARRAY))`).
3. `put.c:113` checks `!sv->union_member`, relying on the frontend to keep `union_member == 1`. Verified `unary_member` (`source/frontend/gen/expr/unary.c:909, 996`) preserves it for named/anonymous union scalar/struct members (closed `anon-union-member-not-marked-union.md` fix holds). MISSING in `unary_subscript` (`source/frontend/gen/expr/unary.c:1258, 1303`): `ss.via_union` is gated on `tcc_state->yasc`, so in plain C `u->ptrs[1]` loses `union_member` in `tcc_ir_gen_i` (`source/ir/gen/arith.c:120`) -> `union-array-subscript-drops-union-mark.md`.
4. `put.c:130` (`ir_put_alias_mark_src`: `op != TCCIR_OP_LEA`).

**Tried.**  `out/anon_union_check.c`, `out/union_nested_struct.c` (`same`, 3 of 3 lines ran); `out/union_arr_sub_cse.c` (`hit`, `"irexec": "ssa:load_cse"`).

**Open.**  none

## `ir_put_lvalue_writes_nonpointer`

- hash: 9fb69ddb89
- status: draft
- report: anon-union-designator-store-not-marked-union.md, union-array-subscript-drops-union-mark.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 when `sv` is a strict-aliasing-enabled, non-union-member lvalue write of a non-bitfield, non-char, non-pointer scalar object, allowing `ir_put_alias_mark_dest` to attach `IROP_AUX_ALIAS_PTR` for `ssa:licm_field_ptr` and `ssa:load_cse`.

**Needs.**
1. Strict aliasing must be enabled (`-fno-strict-aliasing` disables marking).
2. `sv` must be a memory lvalue (`VT_LVAL`) of a non-bitfield scalar type that cannot alias a pointer under C11 6.5p7 (excluding `VT_PTR`, `VT_BYTE`/`char`, `VT_STRUCT`).
3. Any store whose access chain crossed a union member (direct member, anonymous union member, nested struct/array member in a union, or designated initializer of a union member) must have `sv->union_member == 1` so it is never marked.

**Checked by.**
1. `put.c:119` (`tcc_state->no_strict_aliasing`).
2. `put.c:119, 121-124` (`(sv->r & VT_LVAL)`, `(sv->type.t & VT_BITFIELD) == 0`, explicit `bt` whitelist excluding `VT_PTR`, `VT_BYTE`, `VT_STRUCT`).
3. `put.c:119` checks `sv->union_member`, relying on the frontend. Verified `unary_member` (`source/frontend/gen/expr/unary.c:909, 996`) preserves it for named/anonymous union scalar/struct members (closed `anon-union-member-not-marked-union.md` fix holds). Open `anon-union-designator-store-not-marked-union.md` covers designated-initializer stores `{ .u = ... }`. MISSING in `unary_subscript` (`source/frontend/gen/expr/unary.c:1258, 1303`): `ss.via_union` is gated on `tcc_state->yasc`, so in plain C `u->vals[1] = 0` loses `union_member` in `tcc_ir_gen_i` (`source/ir/gen/arith.c:120`) -> `union-array-subscript-drops-union-mark.md`.

**Tried.**  `out/anon_union_check.c`, `out/union_nested_struct.c` (`same`, 7 of 7 lines ran); `out/union_arr_sub_cse.c` (`hit`, `"irexec": "ssa:load_cse"`).

**Open.**  none

## `ir_put_alias_mark_src`

- hash: ab8925ddd6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets ALIAS_PTR on a non-LEA source that reads a pointer lvalue.

**Needs.**  none beyond callee

**Checked by.**  none

**Tried.**  nothing

**Open.**  nothing

## `ir_put_alias_mark_dest`

- hash: 35d6f7fda8
- status: draft
- report: struct-copy-int-chunks-marked-nonpointer-writes.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets ALIAS_PTR on a dest lvalue store of a non-pointer scalar.

**Needs.**  1. dest is a real scalar store (not an aggregate chunk)

**Checked by.**  1. NOTHING (known report).

**Tried.**  nothing

**Open.**  nothing new

## `tcc_ir_function_too_large`

- hash: c31bcf1b07
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: reports

**Says.**  Trivial: reports error.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  Not run by any program: called only past TCC_IR_ORIG_INDEX_MAX (put.c:151, 240), which is 0x7FFFFFFF in the host-built cross the judge uses (small_ir.h:27; 0xFFFF only in the native Thumb build), so no program reaches it.

**Open.**  unreachable: needs more than TCC_IR_ORIG_INDEX_MAX IR instructions in one function. Callers: tcc_ir_fresh_orig_index (put.c:151) and tcc_ir_put (put.c:240). Every judged target is host-built with the large layout, 0x7FFFFFFF (small_ir.h:27): 2^31 instructions are tens of GB of compiler memory and a source of gigabytes, which no judge build can compile. The 0xFFFF limit (small_ir.h:22) is compiled only into the device build (`__thumb__` or -DTCC_IR_SMALL, used only by scripts/alloc_trace), and no judged target uses it. (rework 2026-12-10, claude-opus-5-5)

## `tcc_ir_fresh_orig_index`

- hash: 479a21d6c2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns next orig index, erroring at the maximum.

**Needs.**  1. max_orig_index < MAX before increment

**Checked by.**  1. line 150.

**Tried.**  nothing

**Open.**  MAX overflow path (line 151) not run.

## `tcc_ir_put_op`

- hash: a59b2bcbea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: rewrites

**Says.**  Trivial stub returning 0.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  Not run by any program: no caller in the compiler (only declared in source/ir/core.h); unreachable from C.

**Open.**  unreachable: dead code. An unused stub (put.c:472-481, returns 0). Its only mention outside put.c is the declaration in ir/core.h:48; nothing in source/ or tests/ calls it. (rework 2026-12-10, claude-opus-5-5)

## `tcc_ir_put_no_op`

- hash: 45f93e8bce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: rewrites

**Says.**  Trivial: emits an op with no operands.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  Not run by any program: no caller in the compiler, only tests/unit/arm/armv8m/test_ir_core.c; unreachable from C.

**Open.**  unreachable: dead code in the compiler. Declared in ir/core.h:52. Its only callers are tests/unit/arm/armv8m/test_ir_core.c:156, 528, 529, 555, 922, 1119, 1175, 1189 (the unit tests, which no judge build runs); nothing in source/ calls it. (rework 2026-12-10, claude-opus-5-5)

