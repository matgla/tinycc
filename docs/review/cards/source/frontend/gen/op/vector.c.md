# source/frontend/gen/op/vector.c

## `gen_op_vector`

- hash: d27479296c
- status: draft
- report: vector-const-fold-unsigned64-compare.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Lowers a GCC-vector binary/compare op element by element: folds constant operands in compiler memory, else emits unrolled scalar ops into a temp slot, optionally fusing a still-valid earlier temp's recipe.

**Needs.**
1. The fold computes each element exactly as the runtime op would (signedness, width, shift/div semantics, compare signedness).
2. A named local's const_init data is still valid (not modified) when the fold reads it.
3. A scalar constant operand equals the element-type conversion of the scalar.
4. A fused recipe's operands still hold the values they had when the producer was emitted (no store, call, redefinition, jump target between).
5. A recipe's operand temp slot has not been recycled; the consumed recipe's NOPed range is straight-line.
6. Fusion only for 4-byte int elements (no truncation skipped, no float, no 64-bit).
7. Immediate substitution only for anonymous literal data and only commutative bitwise ops.
8. Compare result is -1/0 of the integer vector type of equal size (float compares).
9. Single-element fast path: result relabel is consumable (vec_size <= 2).

**Checked by.**
1. vector.c:661-673 for signed/narrow cases only; unsigned 64-bit compare is WRONG (report). Div/mod by zero returns 0 (UB input).
2. find_sv_const_init line 75 (const_init_valid; invalidation lives elsewhere, not reviewed).
3. vector.c:630,646 only checks VT_CONST; no check that the value fits or is converted to the element type.
4. vec_recipe_still_valid line 387-404 + vec_ir_op_is_pure (purity whitelist, dest must be temp, jump targets).
5. vec_recipe_lookup line 457,464; allocation after lookup (line 734).
6. vec_recipe_elem_type_ok 439-448.
7. find_sv_vec_literal_init (s->v >= SYM_FIRST_ANOM), line 768.
8. lines 570-579.
9. vector.c:592 guard.

**Tried.**
- a1.c: unsigned 64 compare in the fold: hit-like, tcc differs at all levels (report vector-const-fold-unsigned64-compare.md).
- a2.c: unsigned 32 compare/add/shift against scalar constants above 2^31: same.
- a3.c: stale const_init after a[1]=k, store through int* alias into constant-initialised local: same (attacked, not proven).
- a5.c: same 64-bit compare with non-constant elements: same, so the fault is only in the fold.
- b1.c, b3.c: fused chains (&,^,|,+,*,-,compare,ternary) and signed 64-bit /,%,>>,*,<<: same.
- a6.c: signed char arithmetic fold: same. a4.c/b2.c were rejected (UB).
- Condition 3 (scalar conversion), 4 (recipe validity when calls sit between operands) attacked only lightly.

**Open.**  Fusion hazards with calls/side effects between operands in one expression (evaluation order is unspecified, so hard to make a valid program); const_init_valid invalidation paths (other file); scalar constants narrowed to the element type (GCC rejects most of them); vec_range_nop across IT-block/jump targets not covered.

## `is_vector_type`

- hash: 68b16ab092
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns whether the VT_VECTOR flag is set.

**Needs.**  none beyond the types

**Checked by.**  none needed

**Tried.**  nothing

**Open.**  nothing

## `vector_elem_count`

- hash: edd21154f4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Total bytes of the vector divided by element size.

**Needs.**  1. vec is a vector type (ref non-NULL).
2. element size is nonzero.

**Checked by.**  1. callers (simd.c, vector.c) pass vector types; 2. make_vector_type line 50 rejects elem_size <= 0.

**Tried.**  Programs a3-a5, c1 (judge: runs, same).

**Open.**  nothing

## `make_vector_type`

- hash: ba9d3f88e2
- status: draft
- report: vector-size-qualifier-goes-to-element.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Builds a VT_STRUCT|VT_VECTOR type whose Sym holds element type and byte size.

**Needs.**  1. element size > 0 and divides vector_bytes (line 50).
2. element is integer or float (line 52).
3. vector_bytes is a sane size/alignment (power of two, > 0).
4. qualifiers sit on the vector, not the element.

**Checked by.**  1. line 50. 2. line 52-53. 3. NOTHING (0 bytes and non-power-of-two sizes pass line 50; s->r = vector_bytes becomes the alignment). 4. NOTHING (open report).

**Tried.**  3: not run; GCC/clang reject such sizes, so the judge could not accept a program. 4: known report.

**Open.**  3: a 12-byte vector would get alignment 12; the front end in btype.c may reject it earlier, not checked.

## `find_sv_const_init`

- hash: 80d0e42bcc
- status: draft
- report: const-init-buffer-survives-array-decay-escape.md, const-init-buffer-survives-interior-address-escape.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns tracked constant bytes of the local at the sv's frame offset, or NULL.

**Needs.**  1. sv is a plain local lvalue (line 68).
2. the buffer is still valid: no write, escape or re-entry since capture.
3. the buffer size covers min_size (line 75).
4. the matching sym really is the object at that offset (slots reused by temps).

**Checked by.**  1. line 68. 2. const_init_valid cleared by stores and const_init_forget_all; address escape is NOTHING (open reports). 3. line 75. 4. line 75 matches only by offset; first (most recent) sym wins.

**Tried.**  2 (control flow): programs b1 (if/else, switch, &&, ?:, loops, += and whole assignment), all same. 4: c1 slot reuse, same.

**Open.**  escape paths are known reports.

## `find_sv_vec_literal_init`

- hash: 544df08a5f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Like find_sv_const_init but only for anonymous syms (compound literals, folded temps).

**Needs.**  same as find_sv_const_init, plus sym is anonymous (line 94).

**Checked by.**  line 94 for anonymity; rest as find_sv_const_init.

**Tried.**  c1 (compound literals combined and modified), same.

**Open.**  nothing

## `read_vec_const_elem`

- hash: 8438e4db9b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads element idx, sign- or zero-extended to int64.

**Needs.**  1. elem_size in {1,2,4,8}.
2. idx within the buffer.
3. is_unsigned matches element signedness.

**Checked by.**  1. the switch falls to return 0 for other sizes; the element type is an integer of those sizes (callers). 2. callers loop idx < elem_count. 3. caller derives from elem_type.t.

**Tried.**  a4, a5 with 1/2/4/8-byte elements, signed and unsigned: same.

**Open.**  nothing

## `write_vec_const_elem`

- hash: 295c961e92
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores the low elem_size bytes of val at element idx.

**Needs.**  1. elem_size in {1,2,4,8}.
2. idx in range.

**Checked by.**  1. caller passes element size or compare-result size (int/long long, only 4 or 8). 2. loop bound.

**Tried.**  a4, a5: same.

**Open.**  nothing

## `eval_vec_const_op`

- hash: e39eb955fd
- status: draft
- report: vector-const-fold-unsigned64-compare.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes one lane of a constant-folded vector op in int64.

**Needs.**  1. operands are extended per signedness (read_vec_const_elem).
2. 64-bit unsigned comparison is done unsigned.
3. no signed overflow or INT64_MIN / -1 in the int64 arithmetic.
4. shift counts below the element width.
5. division by zero is not folded wrongly.

**Checked by.**  1. read_vec_const_elem. 2. NOTHING (open report). 3. NOTHING (a + b, a * b, a / b on int64). 4. NOTHING beyond b & 63 (valid programs never exceed the width). 5. returns 0 (GCC leaves it undefined).

**Tried.**  3: not run as a program; the hosts flag INT64_MIN / -1 as undefined, so the judge would call it unclean. Narrow elements are safe because the int64 result is truncated on write. a4, a5: lanes of 1/2/4/8 bytes with + - * / % >> << == < > on scalar and vector operands: same.

**Open.**  3: with 64-bit elements the compiler itself would trap on INT64_MIN / -1 (SIGFPE on x86), only for an input already undefined in C.

## `attach_const_init_to_temp`

- hash: 38ca3744b1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Registers a fresh anonymous sym at frame_offset holding a copy of the folded bytes.

**Needs.**  1. data has at least size bytes.
2. the temp slot is not reused while the sym stays valid.
3. sym is dropped at scope end with local_stack.

**Checked by.**  1. callers pass a 64-byte buffer with size <= 64. 2. get_temp_local_var recycle path calls vec_recipe_kill_slot, which kills recipes but not const_init syms: NOTHING. 3. local_stack popping.

**Tried.**  2: c1 g2/g3 reuse temps after folds, same.

**Open.**  2: the interaction with temp reuse is only covered by one program.

## `const_init_forget_all`

- hash: 55beaf5d07
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks every tracked constant buffer invalid.

**Needs.**  1. called at every point reachable by a backward jump (loop heads, labels, case labels).

**Checked by.**  caller block.c: loop heads and labels; case/default and other entries not checked beyond b1.

**Tried.**  b1 f4 switch and f8/f9 loops: same.

**Open.**  other callers of the invalidation (do/while, computed goto) not looked at.

## `vec_state_get`

- hash: c7fd759b79
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Lazily allocates and returns the per-function vector state.

**Needs.**  1. allocation is freed by gen_op_vector_reset.
2. callers touching vec_state first call it (others loop over counts of zero).

**Checked by.**  1. function.c: gen_op_vector_reset at both function starts. 2. vec_recipe_kill_slot and vec_ir_in_emit_range loop only while the counts are > 0, and the counts are reset together with vec_state.

**Tried.**  c1: same.

**Open.**  nothing

## `gen_op_vector_reset`

- hash: 56423d54d3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Zeroes the recipe and range counts and frees the state at function start.

**Needs.**  1. runs before any vector expression of the function.

**Checked by.**  function.c lines 1059 and 1948.

**Tried.**  several programs with many functions: same.

**Open.**  nothing

## `vec_recipe_kill_slot`

- hash: 45352b4d48
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks recipes whose result slot is vr as dead.

**Needs.**  1. vec_state non-NULL when nb_vec_recipes > 0.
2. called on every recycle of a temp slot.

**Checked by.**  1. recipes exist only after vec_state_get. 2. load.c line 83 on the recycle path.

**Tried.**  c1 g1/g3: same.

**Open.**  nothing

## `vec_emit_range_record`

- hash: 3a8d0e8c03
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends an IR index range to the emit-range table, dropping it when empty or the table is full.

**Needs.**  1. a dropped range is the safe direction (the recipe is invalidated).

**Checked by.**  1. a missing range makes more invalidation, not less; checked by reading vec_ir_in_emit_range users only.

**Tried.**  a2, a3, a5, b1, c1 ran 7 of 9 lines (same); the full-table drop (300-302) was not run: it needs VEC_EMIT_RANGE_MAX (96, line 235) recorded ranges in one function.

**Open.**  When full, later ranges are dropped, so vec_recipe_still_valid (398) checks those ops for purity instead of skipping them: less reuse, not wrong code (verifier read).

## `vec_ir_in_emit_range`

- hash: 73f278e4bb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Tells whether an IR index lies in a recorded emit range.

**Needs.**  1. vec_state non-NULL when the count > 0.

**Checked by.**  1. the count is incremented after vec_state_get.

**Tried.**  c1: same.

**Open.**  nothing

## `vec_recipe_still_valid`

- hash: d5f1342ea4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when every instruction emitted after the recipe (outside emit ranges) is a pure temp-defining op and none is a jump target.

**Needs.**
1. No memory write, call or control transfer since recipe end.
2. No redefinition of a non-temp vreg (pointer operands).
3. No hidden entry (jump target) after the recipe.

**Checked by.**  1: `vec_ir_op_is_pure` whitelist (line 400). 2: dest-must-be-fresh-temp test in vec_ir_op_is_pure. 3: `is_jump_target` line 394 (a label pending on the not-yet-emitted next instruction is not seen).

**Tried.**  Reasoned that any write between producer and consumer in one expression is either a STORE/call (rejected) or unsequenced UB; no valid program found.

**Open.**  Computed-goto entry into a statement expression after the recipe; volatile operand reordering (not observable without calls).

## `vec_range_is_noppable`

- hash: 73022ed424
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when [start,end) holds only stores, pure ops and no jump targets, so it can be deleted.

**Needs.**
1. end within emitted code.
2. No call/jump/side effect other than stores into the temp result slot.
3. Stores target only the result slot.

**Checked by.**  1: line 412. 2: lines 417-423. 3: NOTHING in this function; the caller builds the range solely from the element loop (vector.c gen_op_vector).

**Tried.**  No program: the range is the producer's own loop emission.

**Open.**  A store in the loop to anything other than the slot (e.g. aliasing via operand eval) not seen.

## `vec_range_nop`

- hash: 2e76e5a103
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Replaces every op in [start,end) by NOP.

**Needs.**
1. The range was validated by vec_range_is_noppable.
2. Nothing else reads the slot those stores wrote (single use of the temp).

**Checked by.**  1: callers vec_recipe_lookup (line 468). 2: NOTHING (relies on a vector temp being used once).

**Tried.**  Looked for double use of a temp vector (assign, ternary, args copy it from the slot before consume); none found.

**Open.**  Double use via vdup paths not exhausted.

## `vec_recipe_elem_type_ok`

- hash: 910c259985
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 for 4-byte non-float non-llong element types.

**Needs.**  Types where fusion is value-preserving.

**Checked by.**  Lines 441-446. It does not relate consumer type to recipe type: see vec-recipe-fuse-ignores-cast-signedness.md.

**Tried.**  Cast programs p1.c, p2.c.

**Open.**  nothing

## `vec_recipe_lookup`

- hash: 7200a30807
- status: draft
- report: vec-recipe-fuse-ignores-cast-signedness.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of a live, unconsumed recipe describing the SValue, or -1.

**Needs.**
1. sv is the untouched temp result lvalue.
2. Same count and size.
3. Consumer element type has the same signedness/float-ness as the recipe result type.
4. Range noppable and still valid.

**Checked by.**  1: lines 455-458, 464. 2: line 466. 3: NOTHING. 4: lines 468, 470.

**Tried.**  p2.c: `(UV)(a+b) >> 1` shifts arithmetically at every level (o0 verdict); p1.c `/ d` and `< d` variants are right (the unsigned vector d makes the conversion unsigned), only its `>>` lines differ. Verification (2026-12-09): p3.c (`/ 3`, `% 5`, `<` of two fused casts) is o0 too, same report; q1.c (fused chains, unsigned shifts, subscripts) same, runs all 8 functions.

**Open.**  Float cast is blocked by elem_type_ok on the consumer side; other-direction cast (UV producer, V consumer) not run.

## `vec_push_operand_elem`

- hash: 35ae288f27
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes element i of an operand as a scalar (scalar, immediate, or memory lvalue).

**Needs.**  elem_type/size match operand; imm data covers element i.

**Checked by.**  By callers' recipe fields.

**Tried.**  Covered by p1/p2 paths only.

**Open.**  Immediate substitution with unsigned data not probed.

## `vec_emit_node_elem`

- hash: 4903e47797
- status: draft
- report: vec-recipe-fuse-ignores-cast-signedness.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Recomputes element i of a recipe inline and leaves it typed res_elem_type.

**Needs.**  Consumer wants exactly that type (signedness).

**Checked by.**  NOTHING for signedness: line 530 forces res_elem_type regardless of the consumer's view.

**Tried.**  p2.c shows the wrong shift.

**Open.**  nothing

## `gen_vec_subscript`

- hash: 2178a1666a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Turns vec[idx] into an element lvalue via byte offset.

**Needs.**  Valid index (UB otherwise), element lvalue typed.

**Checked by.**  Trivial; exercised by main loops in p1/p2 with no difference.

**Tried.**  p1.c, p2.c subscripts.

**Open.**  nothing

## `vec_ir_op_is_pure`

- hash: 1b8c722c78
- status: draft
- report: vec-ir-op-is-pure-allows-cmp-clobbering-flags.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if IR instruction `q` defines at most a fresh `TEMP` vreg (not lval) and has an opcode in the pure/side-effect-free whitelist.

**Needs.**
1. Returning `0` is always safe; returning `1` requires `q` to neither write memory/non-temp state, transfer control, call, nor clobber implicit state (CPU flags `NZCV` or `LOAD_POSTINC` base register) observed by any `VecRecipe` operand or fused loop.

**Checked by.**
1. `vector.c`:324-330 rejects `dest` that is `is_lval` or not `TCCIR_VREG_TYPE_TEMP`; `vector.c`:354-356, 373 however whitelist `TCCIR_OP_CMP`, `TCCIR_OP_TEST_ZERO`, and `TCCIR_OP_FCMP`, and `vector.c`:360 whitelists `TCCIR_OP_LOAD_POSTINC` (which mutates `src1`).

**Tried.**  `out/vec_cov.c`, `out/vec_fcmp_hard.c`, and `out/vec_cov2.c` (`same`, all 11 of 11 lines covered across `vec_cov.c` + `vec_cov2.c`). `out/vec_cmp_fuse.c` (`o0`, new bug `vec-ir-op-is-pure-allows-cmp-clobbering-flags.md`: `(a + (p < q)) + (b + (x < y))` fuses across `TCCIR_OP_CMP` and reads `x < y`'s overwritten flags for `p < q`).

**Open.**  `TCCIR_OP_LOAD_POSTINC` (line 360) and volatile `TCCIR_OP_LOAD` (line 358) are also whitelisted without checking base mutation / volatility.
