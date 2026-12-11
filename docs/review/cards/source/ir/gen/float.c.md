# source/ir/gen/float.c

## `tcc_ir_gen_f`

- hash: 488fb113c1
- status: draft
- report: fcmp-softcall-name-from-operand-bits.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites+reports

**Says.**  For a floating `+ - * /`, a negation, a complex arithmetic operator or a comparison it emits one IR quad (or, through `tcc_ir_put`, the library-call sequence that replaces it) and rewrites the value stack: the result replaces `vtop[-1]` (`vtop[0]` for a negation) as a fresh temporary vreg, or as `VT_CMP` carrying the comparison token in `cmp_op`.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. `op` is a token the function handles; any other value is an error, never a silent quad.
2. For `+ - * /` both operands already have the common real type, so that the destination type taken from `vtop[-1]` and the float/double mark describe the operation that is emitted.
3. The operands reach `tcc_ir_put` in source order, apart from the commutative swap the frontend makes and the comparison mirror; nothing else may reorder them.
4. The result is a fresh temporary vreg with `r == 0` -- no lvalue, no register, no stale constant -- and `vtop[0]` is popped.
5. A negation flips the sign bit of the operand in the operand's own type (it is not `0 - x`) and leaves no lvalue behind.
6. For a comparison, the quad's operand order together with the token left in `cmp_op` must give the source relation under the flag convention that the lowering of *this* quad produces: `__aeabi_c[df]cmple` (only `<`, `<=`, `==`, `!=` read its flags correctly) or the DCP's RCMP (`HI`/`HS`, unordered clears C).
7. The convention chosen in 6 is the one the lowering will really use: the same 64-bit test `ir_put_soft_call_fpu_if_needed()` makes.
8. The comparison's lowering sets the NZCV flags the `VT_CMP` result is read with; in particular the library function picked for a soft-float `FCMP` must be a flag-setting one, chosen from the relation.
9. The comparison's result is a fresh `VT_CMP` with no stale vreg and no jump chain, so `gv()` materialises it and a later jump cannot reuse an old chain.
10. For a complex operand the result type is the common base type with `VT_COMPLEX`, the vreg is marked complex and float/double, and the operands keep their order.
11. An add or subtract is marked contractable only when one operand is a product temporary of its own expression, the FP_CONTRACT state in force where the function is written allows it, and the quad just emitted is that add; the mark goes on that add's own `orig_index`.

**Checked by.**  For each number: the line that tests it, or the caller that guarantees it (`file.c: function`), or NOTHING.

1. 56-83 and 88, error at 179; the only callers (`source/frontend/gen/op/float.c: gen_opif`, `gen_negf`) pass `+ - * / TOK_NEG` and the six signed comparison tokens, so the two non-comparison tokens inside `TOK_ULT..TOK_GT` (0x98, 0x99) never arrive.
2. `source/frontend/gen/op/op.c: gen_op` -- `vswap(); gen_cast_s(t); vswap(); gen_cast_s(t2);` before `gen_opif`; nothing in this function.
3. 170, 227, 246 pass `&vtop[-1], &vtop[0]`; the swaps are 132/137 (mirror) and `gen_opif`'s commutative one. The mirror moves the *left* operand into `src2`, which matters for 8.
4. 250-252 (binary), 229-232 (complex), 194-195 (negation).
5. 184-196.
6. 159-168 for the soft-float convention, 126-151 for the DCP one.
7. 124-125 against `source/ir/gen/softfloat.c:68` and `:110`; read, and confirmed by disassembly with `-mfpu=rp2350-dcp -mfloat-abi=hard` (all six relations on `double` and `long double` emit RCMP with `hi`/`cs`/`eq`/`ne` and the operands mirrored for `<` and `<=`; `float` keeps the mirrored `cfcmple`).
8. NOTHING.
9. 172-176.
10. 211-231; the mixed scalar/complex and narrower/wider cases are converted before the call (`source/frontend/gen/op/op.c: gen_op`, complex `+ - *` are decomposed there and only complex `/` reaches 200-233).
11. 237-238 with `ir_gen_is_product_temp` 19-32; a temporary vreg is never recycled (`source/ir/vreg.c: tcc_ir_vreg_alloc_temp`), so "its last definition is an FMUL" does identify a product of the same expression; 247-249 for the `orig_index`. The FP_CONTRACT state itself is NOT checked here -- `tcc_state->fp_contract_on` is read, its value is set in `source/frontend/tccpp.c:5067` and `:9385`.

**Tried.**  For each NOTHING without a report: what was run and did not break it.

- 8: report `fcmp-softcall-name-from-operand-bits.md`; six judged hits (`out/b2_hit_offset.c`, `out/b2_hit_hexfloat.c`, `out/b2_hit_denorm.c`, `out/b3_hit_array.c`, `out/b4_hit_stale.c`, `out/b5_hit_left.c`).
- 6, 7, 9: `out/b1_cmp_soft_matrix.c` (six relations x 1, -1, 0, -0, 2.5, inf, NaN on `double`), `out/b3_cmp_branch_forms.c` (if/else, while, do-while, `&&`, `||`, `!`, `?:`, mixed float/double), `out/b4_cmp_mixed.c` (float/double/long double/int/unsigned long long operands, constant on either side, an intermediate vreg): no difference at any level.
- 2, 3, 4, 5: `out/b2_cov_arith.c`, `out/b4_cov_full.c` (65 of 110 lines), `out/b5_cov_kitchen.c` (80 of 110 lines), `out/b5_neg_shapes.c` (negation of a parameter, a product, a member, an array element, a dereference, a double negation, `-0.0f`): no difference at any level.
- 10: `out/b3_complex_div.c` and `out/b5_cplx_mixed.c` (complex float, double and long double division, scalar/complex on either side, a constant complex divisor, a stored result): no difference at any level. `out/b4_cplx_ld.c` is wrong at -O0 for `(a/b)*b`: the known bug `complex-div-result-used-as-address` (the division's vreg result is used as `T2 ADD #8`), not new.
- 11: the mark is not observable under the judge (`-mfloat-abi=soft` forces `arm_soft_fpu_config`, so `ra_fuse_fma` returns at once and lines 248-249 never set a mark). Read and checked by disassembly with `-mfloat-abi=hard -mfpu=fpv5-sp-d16`: `a*b+c`, `c+a*b`, `a*b-c`, `c-a*b` in one expression fuse, `float t = a*b; t + c` and a product with two uses do not.

**Open.**  What was not looked at or is not clear; or nothing.

- Lines 58-81 (the `'c'` path) have no caller outside `tests/unit/arm/armv8m/test_gen_float.c`; `tcc_ir_gen_fcmp` is never called by the compiler, so its `cmp_op = TOK_LT` default and its missing DCP/soft fix-up are dead code. Line 179 is unreachable for the same reason.
- Lines 125-151 (the DCP branch) cannot run under the judge: `-mfloat-abi=soft` resolves to `arm_soft_fpu_config` whatever `-mfpu` says (`arm-thumb-gen.c: arm_determine_fpu_config`). Checked by disassembly only; no program was run on it.
- Lines 248-249 never set a mark in the judge's configuration (the FADD is rewritten into a call sequence, so the quad at `next_instruction_index - 1` is not the FADD). Found while reading, not judgeable: in the default `-ffp-contract=on`, a file that contains any `#pragma STDC FP_CONTRACT` compiles the functions written *before* it with the pragma's final state -- `out/probe_prag2.c` does not fuse `a*b+c` written before `#pragma STDC FP_CONTRACT OFF`, while the same function in `out/probe_fma3.c` (no pragma) does. `source/frontend/gen/initializer.c:45` saves the state with a body only when `fp_contract_pragma_seen` is already set, so earlier bodies are replayed with the live state. Under `-ffp-contract=fast` the pragma OFF is ignored (`out/probe_fma.c`, e9 fused), which may be intended.
- The callers were read only as far as the conversion and complex dispatch in `gen_op` and `gen_opif`; nothing else of the frontend was reviewed.
