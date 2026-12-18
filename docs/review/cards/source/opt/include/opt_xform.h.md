# source/opt/include/opt_xform.h

## `ir_xform_nop`

- hash: bcf97fb377
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: rewrites

**Says.**  Overwrites the op of `compact_instructions[idx]` with TCCIR_OP_NOP; operands, pool entries and vreg live data are left as they were.

**Needs.**
1. idx is a valid index of an existing instruction.
2. The instruction's effect is dead or has been moved into another instruction (its result unused, or its side effect such as a store or call is kept elsewhere).
3. Its dest vreg is not read later, or has been redirected (e.g. the temp T in store_inplace_arith).
4. A jump target or label on idx stays valid (later passes skip NOP; branch targets resolve through NOP).
5. Nothing needs the instruction's side effects (store, volatile access, call).
6. Later passes tolerate the leftover operand data (live-interval counts, use counts of its sources).

**Checked by.**
1. NOTHING (no bounds check in the function; callers use indices from their own scans, e.g. store_inplace_arith.c: j < n at the scan).
2. store_inplace_arith.c: the STORE is folded into the arith by rewriting its dest (line 116) before the nop (line 117). Other callers not reviewed.
3. store_inplace_arith.c: the extra_uses scan, then the addrtaken/is_lvalue test on V.
4. NOTHING (not examined; store_inplace_arith.c ir_xform_same_block checks that i and j are in the same block).
5. store_inplace_arith.c: the STORE has non-lval dest and V is not addrtaken. Others NOTHING.
6. NOTHING.

**Tried.**
- Five programs for in-place arith, RMW byte clear and FMA fusion (out/a1-a3, b1-b2): all "missed", 0 of 3 lines ran.
- Added by the verifier: out/c1.c (`// float-abi: hard`, a*b+c, c-a*b, a*b-c in float, exact products, aimed at
  ra:fma) and out/c2.c (bitfield clears of a whole byte, `s->a = s->b = s->c = 0`, indexed `s[k]`, aimed at
  rmw_byte_clear): same, 3 of 3 lines ran.  out/c3.c (`v += p[i]` style in-place arith in a loop): missed.

**Open.**  The function ran in out/c1.c and out/c2.c (which caller, not shown); a program aimed at store_inplace_arith (c3) missed. The callers' own conditions (2, 3, 5) were not reviewed: the function is trivial, any fault would be there.

## `ir_xform_operand_reads_memory`

- hash: 390e0eb315
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns non-zero iff `op` is a fused memory-reading operand (`op.is_lval || irop_is_llocal(op)`), and 0 when evaluating `op` does not dereference memory.

**Needs.**
1. Every `IROperand` whose evaluation reads mutable memory carries `is_lval != 0` or `irop_is_llocal(op) != 0` (conservative 1 on `IROP_NONE` via `irop_is_llocal` or on vreg spill/home encodings is safe for all callers).
2. Callers check instruction-level memory-reading opcodes (`LOAD_INDEXED`, `LOAD_POSTINC`, `BLOCK_COPY`, `SWITCH_LOAD`, `RETURN_ADDRESS`) whose base operands have `is_lval == 0`.
3. Register-valued `IROP_TAG_VREG` operands with `is_lval == 0` have not yet been spilled to stack slots.

**Checked by.**
1. `opt_xform.h:29` (`op.is_lval || irop_is_llocal(op)`).
2. Caller-side (`gens_fusion.c:189`, `loop_exit_analysis.c:313-314`).
3. Pre-RA callers (`gens_fusion.c`, `ssa_opt_arm.c`, `loop_exit_analysis.c`, `loop_unroll_partial.c`) and `fma_fusion.c` (`regalloc_entry.c:3429`) all run before `tccls` spilling.

**Tried.**
- `out/test_xform_reads_mem.c` (2/2 lines ran, `same`).

**Open.**
- Nothing.
