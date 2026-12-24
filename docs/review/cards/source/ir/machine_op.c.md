# source/ir/machine_op.c

## `machine_op_from_ir`

- hash: 14419ba221
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Turns a raw IROperand plus the register-allocation interval table into a MachineOperand (imm, symbol, chain-rel, param-stack, frame-addr, spill, reg, vfp-reg, none) without mutating the operand.

**Needs.**
1. An lvalue immediate / symbol keeps needs_deref (absolute address), a non-lvalue one does not.
2. An offset inside a capture's range is reached via the static chain, not FP.
3. A stack-passed param (incoming_reg0 < 0, nothing allocated) is addressed in the caller's arg area with the operand's own sub-component offset, and an lval flag matching the use.
4. The spill delta (op offset - original_offset) is applied only to real stack objects (spilled, local, non-struct, non-param, STACKOFF) and only once (the operand must not already carry the final offset).
5. Spilled computed value + lval use => double indirection (llocal); non-lvalue local => frame address; spilled-int32-const remat only for a plain value read.
6. A param that was given a nested_home in this frame is not read as incoming param.
7. A 64-bit operand in a recycled single-register VAR interval falls back to the stack slot, never uses a stale single reg.
8. A VFP-allocated interval gives MACH_OP_VFP_REG, a GPR one MACH_OP_REG with r1 only for 64-bit; r0 masks to a valid register.
9. A register-resident local/const operand never keeps needs_deref; a pointer deref keeps it.
10. An out-of-range vreg or interval-less operand gives NONE (no crash, no wrong kind).
11. needs_stack/is_unallocated: an unallocated interval is treated as at alloc_offset (maybe 0), which must have been resolved by the allocator.

**Checked by.**
1. machine_op.c:127,133,141,152.
2. machine_op.c:172 (tcc_ir_capture_lookup, ranges incl. one past end, has_static_chain test).
3. machine_op.c:239-256 (tag==STACKOFF offset at 249, lval at 254).
4. machine_op.c:269-277; second-application hazard is handled by the caller arm-thumb-asm.c (restates offset), NOT inside the function.
5. machine_op.c:289-298, 331-337, 342.
6. machine_op.c:316.
7. machine_op.c:384 (only when tag == STACKOFF; a 64-bit operand of another tag with a single-reg interval is not caught).
8. machine_op.c:363-373; the mask uses PREG_REG_NONE as mask.
9. machine_op.c:404-408.
10. machine_op.c:227-232 plus machine_op_interval_for_vreg bounds.
11. NOTHING in this function (relies on the allocator; line 283 comment only).

**Tried.**
- 11: a1/a2/c1/c2/e2 (many live ints, 64-bit, double, float values across calls, 8 args): same, spill paths ran (lines 279-353 mostly) but 292, 306, 318, 325-328 (stack-param spills) never reached.
- 3, 4: a1, b1, e1 (address-taken stack-passed int/64-bit/double params, struct and complex stack params, sub-component __imag__): same.
- 7: a2 g64, e2 mix (64-bit with recycled variable scopes): same, lines 387-399 never ran.
- 1: only reachable with absolute addresses, cannot be run on the hosts (lines 129-134, 139-142 not run).
- 2, 6: nested functions are rejected by clang, so lines 175-179 and 316-318 could not be exercised under the judge.
- 8: hf in c1 (18 live floats): same, but the VFP spill/VFP_REG lines 365-369 never ran under the judge.
- a3 gave "o0": plain char is unsigned on ARM (host signed); not a compiler bug.

**Open.**
- Weak coverage: about half the function ran; never ran: capture path, absolute-address immediates, vreg=-1 phys register (214-224), stack-param spill (318-328), remat (344-346), VFP reg (365-369), recycled 64-bit fallback (387-399).
- Whether a 64-bit non-STACKOFF operand with a one-register interval can occur (line 384 tests tag == STACKOFF only) is not decided.
- Needs 4 relies on the caller not passing already-resolved operands; arm-thumb-asm.c restates the offset for inline asm, other callers (callsite.c:221, frame.c:159, gen.c) not checked.

## `machine_op_interval_for_vreg`

- hash: d486217ca2
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial getter: maps a `vreg` (`VAR`, `TEMP`, or `PARAM`) to its `IRLiveInterval *` in `ir`, returning `NULL` if out of range or unknown type.

**Needs.**  None beyond the types.

**Checked by.**  `machine_op.c`: 25-48.

**Tried.**  Ran in all 36 `same`-judged programs (13/19 lines; remaining lines are bounds-failure `NULL` branches).

**Open.**  Nothing.

## `tcc_ir_capture_lookup`

- hash: a39b2cc859
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns the capture index `ci` (and parent-frame offset in `*chain_off`) when `ir->has_static_chain` is set and stack offset `off` falls inside `ir->captures[ci]`'s `[vbase, vbase + size]` range, or `-1` otherwise.

**Needs.**
1. `ir->has_static_chain` accurately reflects when `ir->captures` is active (`captured_count` entries initialized).
2. Capture offset ranges `[vbase, vbase + size]` (including one-past-the-end `rel == size`) are mutually disjoint and never overlap any local variable's own frame offset in the nested function.
3. `off - ir->captures[ci].vbase` does not overflow `int32_t`, and `chain_off != NULL` when returning `ci >= 0`.

**Checked by.**
1. `function.c`: 1076-1090; `machine_op.c`: 55-56.
2. `function.c`: 1111-1125 (allocates at `TCC_CAPTURE_SPACE = -32760` with `size >= 4` and 8-byte gaps); `regalloc.c`: 1144-1145 (`tcc_error` if `loc <= ir->captured_space_end`).
3. `regalloc.c`: 1144 (keeps stack offsets above `TCC_CAPTURE_SPACE`); callers (`machine_op.c:172`, `regalloc.c:879`) pass `&chain_off`.

**Tried.**  `out/p13_capture_lookup.c` (9/9 lines, nested function capturing scalar, struct, and array including `&arr[4]` one-past-the-end, plus non-captured local) judged `same` with `// expect:` comments.

**Open.**  Nothing.
