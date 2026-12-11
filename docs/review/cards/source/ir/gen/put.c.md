# source/ir/gen/put.c

## `tcc_ir_put`

- hash: 43668eb004
- status: draft
- report: anon-union-member-not-marked-union.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Appends one IR instruction (op, dest, src1, src2) to the function's IR, fixing operand types, alias marks and vreg
flags, or instead splices the new ASSIGN into the previous instruction by renaming that instruction's TEMP dest (coalescing).

**Needs.**
1. Code that is off (nocode_wanted without only CODE_OFF) emits nothing, and no state is touched.
2. The coalesced ASSIGN: the TEMP is defined by the previous instruction and read only by this ASSIGN.
3. The previous instruction really has a dest (an op with no dest must not be taken for one: its "dest" would be its src1).
4. No jump can land on the ASSIGN that is dropped (basic_block_start / is_jump_target), and the previous instruction is in the same block.
5. Width and signedness of the renamed dest: the previous instruction now writes the variable with its own btype/unsigned (only 64 vs not 64 is compared).
6. A dest slot written at a sub-offset (complex halves) is not renamed to the bare vreg.
7. IROP_AUX_ALIAS_PTR is set only for a write of a non-pointer scalar (non-bitfield, non-union-member, strict aliasing on) and a read of a pointer object, so that LICM and load_cse may ignore it: every legal way to reach the same bytes (union member, any spelling) must clear it.
8. A struct operand at a frame offset beyond the int16 reach is named through its address (src operands only).
9. A scalar dest's vreg type flags (fp, 64-bit, complex) follow the dest type; a STORE dest vreg (address) does not.
10. The pool operands are appended in order dest, src1, src2 and operand_base matches; the array grows before use.
11. The soft-float substitution returns without emitting an instruction exactly when a call was emitted instead.

**Checked by.**
1. put.c: 166.
2. NOTHING in this function (the TEMP's single use is a frontend convention; basic_block_start helps only for jumps). Callers: block-level temps do not cross statements; elvis, statement expressions, ?: tested.
3. put.c: 458 guards only the write, not the decision to drop the ASSIGN (return pos - 1 at 464 with can_coalesce true); an op with has_dest == 0 could present src1 as prev_dest. NOTHING for the decision.
4. put.c: 379 (basic_block_start) and 244-248 (is_jump_target on the new slot, discarded on coalescing). Set together by ir/gen/jump.c: tcc_ir_backpatch_to_here and block.c labels; gjmp_addr_acs (suppress.c: 83) and tcc_ir_backpatch to "here" set only next_insn_is_jump_target, not basic_block_start.
5. put.c: 394 (64-bit only), 442 (STACKOFF slots). Narrow vregs: NOTHING here; the frontend casts first (vstore.c: force_charshort_cast).
6. put.c: 403-404.
7. put.c: 119, 113 and the frontend's union_member (unary.c: 907). BROKEN for anonymous unions: bug report.
8. put.c: 52-54 (src only; a far struct dest is not handled here, dests go through STORE/BLOCK_COPY).
9. put.c: 304-321.
10. put.c: 224-234, 249, 337-361. The realloc doubles once: it assumes one put adds at most one instruction (true).
11. put.c: 216-219 (ir_put_soft_call_fpu_if_needed's result).

**Tried.**
- 2: elvis chains `(a+b) ?: c`, statement expressions with labels and goto, ?: with assignments in both arms, do/for/switch: out/a1.c, b2.c, e1.c, same.
- 3: could not construct a program where the previous instruction has no dest and the temp is the same; ASSIGN is always emitted right after the op that makes its temp or after a JUMP (whose dest is an immediate).
- 4: loop heads / labels followed by an ASSIGN from a temp: e1.c (label inside a statement expression), same. Not found a temp that crosses a gjmp_addr_acs target.
- 5: signed/unsigned char, short, bool, float/double, long long to int, bitfields on registers, address-taken locals, struct members, volatile: out/a1.c, b1.c, b2.c, same.
- 6: complex halves written separately (__real__/__imag__) float and double: b1.c f5, same.
- 8: locals and by-value parameters behind a 40000 and 50000 byte array: out/f1.c, same.
- 9: 64-bit/float locals address-taken: b1.c f4, same.
- 1, 10, 11: not attacked separately (soft float exercised by out/a1.c f5 (lines 214-218 ran there)).

**Open.**  Lines never run by any program: 167 (init_self), 179-180 (yasc volatile call), 185-190 (-b), 202-203 (-Wlifetime), 231-232 (OOM),
257-258, 265-279 (dest type 0), 292, 319, 345-346, 357-358, 373 (LEA), 437-439 and 442 (coalescing into a vreg<0 STACKOFF dest;
the ASSIGN callers I found all give dest vr >= 0, only longlong.c/cast.c pass others), 447-453 (dead: can_coalesce requires width_match).
Other union spellings (struct inside anonymous union, array of anonymous-union structs) are the same bug, not tried one by one.
The pointer-through-member-pointer case (`uintptr_t *q = &w->u; *q = ...`) gave "same" (out/c1.c f5) but is not guaranteed by the standard.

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
- report: anon-union-member-not-marked-union.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when an lvalue reads exactly a pointer object outside any union member (strict-aliasing marking).

**Needs.**  1. union_member set for every access through a union, including anonymous

**Checked by.**  1. NOTHING for anonymous unions (known report); named nested and array-in-union cases set it.

**Tried.**  un1.c: nested struct in union, array in union, union inside struct, with loops: same.

**Open.**  nothing

## `ir_put_lvalue_writes_nonpointer`

- hash: 9fb69ddb89
- status: draft
- report: anon-union-member-not-marked-union.md, struct-copy-int-chunks-marked-nonpointer-writes.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when a store writes a non-pointer, non-char, non-bitfield scalar outside a union.

**Needs.**  1. union_member set when accessed via union
2. the stored object is a real scalar, not a chunk of an aggregate copy

**Checked by.**  1. NOTHING for anonymous unions (known). 2. NOTHING for chunked struct copy (known).

**Tried.**  un1.c union cases: same.

**Open.**  nothing new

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

