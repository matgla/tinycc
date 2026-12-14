# source/ir/gen/arith.c

## `tcc_ir_gen_i`

- hash: 668ce611ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Emits one integer IR instruction for the token `op` on vtop[-1], vtop[0] and leaves one value: a VT_CMP for compares, otherwise a new temporary (64-bit for UMULL/SMULL).

**Needs.**
1. The token maps to the IR op of the same operation and signedness.
2. The flags of a CMP reach every reader before another flag write.
3. The VT_CMP value ends up with type int, and its stale vr/sym are not used.
4. The temporary is as wide as the result: 32-bit operands on the plain path, 64-bit for UMULL/SMULL.
5. The result type's t without `ref` is enough, or the caller restores the full type (pointers).
6. Per-value marks left over from the left operand (sso_reversed, packed_addr, underaligned) do not apply wrongly to the result.
7. The left operand's offset/symbol (`c`, `sym`) is not read from the new temporary.
8. With no IR (file scope, prototype VLA size) nothing is dereferenced and the stack still shrinks by one.
9. ADDC1/ADDC2 and SUBC1/SUBC2 stay paired, with no flag write between them.

**Checked by.**
1. arith.c:20-76; the token's signedness is chosen by the caller.
2. value/vstack.c: vcheck_cmp (lines 63, 88, 244, 256, 267) for pushes through those functions; NOTHING for code that copies or reorders entries without them.
3. NOTHING in this function; presumably op/op.c: gen_op sets the type (not read).
4. op/int.c: gen_opic:390 sends 64-bit operands to gen_opl; arith.c:104-113.
5. NOTHING in this function; presumably op/op.c: gen_op_impl restores it (not read).
6. op/op.c: gen_op:914-946, for callers that go through gen_op; NOTHING for direct gen_opic callers.
7. arith.c:120 clears r (VT_SYM, VT_LVAL); NOTHING for `c` and `sym` themselves.
8. vreg.c: tcc_ir_vreg_alloc_temp:120; put.c: tcc_ir_put returns on nocode_wanted (this relies on nocode_wanted being set when ir is NULL).
9. NOTHING here; value/longlong.c: gen_opl emits them back to back (apart from vrotb).

**Tried.** (all "same"; attacked, not guarded)
- 2, 3: compares stored to bitfields, used as an index, beside calls, in __builtin_expect, ?:, comma, compound ops, long long and _Bool (out/a.c, out/d.c).
- 5, 7: pointer arithmetic and difference, volatile struct members (out/c.c).
- 6: big-endian scalar_storage_order members as operands and a pointer member (out/b.c).
- 8: int VLA sizes in prototypes compile (out/w1.c, w2.c, w4.c); long long ones stop the compiler (below).
- 9, 4: widening and 64-bit multiplies, signed and unsigned (out/c.c, d.c, e.c).

**Open.**
- Internal error, not caused by this function as far as read: `void p(int n, int a[n*1LL]);` gives "vstack leak" at -O0 (out/ice_proto_ll.c; also out/w3.c, w6.c, w7.c). The judge says "error", not hit/o0, so no report was written. No file in docs/bugs mentions "vstack leak". Suspected, not verified: the 64-bit paths with `tcc_state->ir` NULL (value/longlong.c: lexpand and its relatives).
- gen_op_impl and the direct callers of gen_opic were not read.
- The programs did not isolate each pass level or sanitizer; coverage is of lines only.

## `tcc_irop_from_token`

- hash: 6bb06b8cef
- status: draft
- report: narrow-param-assign-not-truncated.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Returns the IR op for an integer operator token (all ten relational tokens give CMP); exits on any other token.

**Needs.**
1. Every token that reaches `tcc_ir_gen_i` is in the switch.
2. `/ % >>` arrive already split by signedness (TOK_UDIV, TOK_UMOD, TOK_SHR for unsigned operands).
3. The signedness of a relational token survives the collapse to CMP.
4. TOK_PDIV (mapped to signed DIV) is used only for exact division of a signed pointer difference.
5. ADDC1/SUBC1 (set carry) are immediately followed by ADDC2/SUBC2, with no flag write between.
6. Every reader of a CMP's flags comes before the next flag write.
7. TOK_UMULL/TOK_SMULL get 32-bit operands of matching signedness and a 64-bit destination.

**Checked by.**
1. frontend/gen/op/int.c: gen_opic (folds or handles other operators; lines 389-395). The default case, arith.c:73-75, stops the compiler. No exhaustive check.
2. frontend/gen/op/op.c: gen_op, `if (t & VT_UNSIGNED)` rewrite under `std_op`.
3. arith.c: tcc_ir_gen_i, `vtop->cmp_op = op`.
4. frontend/gen/op/op.c: gen_op, pointer-pointer branch (`vtop->type.t = VT_PTRDIFF_T; gen_op(TOK_PDIV)`).
5. frontend/gen/value/longlong.c: gen_opl emits the pair back to back; with an IR state, 64-bit `+ -` appear to take a single-op path, so the pair looks unreachable (inferred; lines 24-27 and 30-33 mostly never ran).
6. NOTHING in this function or in tcc_ir_gen_i (vtop is left VT_CMP; materialisation is up to later front-end code, not reviewed).
7. longlong.c: try_emit_widening_mul64 (`p1 != p2` refusal); arith.c: tcc_ir_gen_i sets the 64-bit type.

**Tried.**
- 6: compares combined with each other, with a call, ternary, array index, 64-bit add/mul, shift, loop condition (out/d.c): same.
- 1, 2, 4: signed/unsigned division, remainder, shifts, bit-fields, enum, _Bool, pointer and VLA-row differences (out/a.c, b.c, c.c, e.c): no fault in the mapping.

**Open.**
- No program reached the default case. Lines 24-27 (ADC) never ran; condition 5 is not attacked.
- Every "same" is attacked, not guarded. The function is a plain table; the bug in the report is in `vstore`, found by a compound-assignment program (out/c.c).
