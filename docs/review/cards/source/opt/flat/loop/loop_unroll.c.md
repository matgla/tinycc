# source/opt/flat/loop/loop_unroll.c

## `unroll_has_op4`

- hash: d08da86312
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns whether the IR opcode has a fourth pool operand at `operand_base + 3`.

**Needs.** None beyond the types; this is a direct query of `IROP_A_SLOT3`.

**Checked by.** `loop_unroll.c:26`.

**Tried.** No program; trivial table query, and a false answer only declines to copy an optional operand.

**Open.** Nothing.

## `unroll_src2_shift`

- hash: 308b176cc5
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns the barrel-shift encoding recorded for an instruction's original index, or zero when no in-bounds annotation exists.

**Needs.** None beyond the types; the null and bounds guards make zero a safe answer.

**Checked by.** `loop_unroll.c:110-112`.

**Tried.** No program; trivial bounds-checked getter.

**Open.** Nothing.

## `unroll_apply_shift`

- hash: 39f3b46a13
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Applies a 32-bit encoded LSL, LSR, ASR, or ROR to a value, returning zero for an unknown encoding.

**Needs.** 1. The amount must be restricted to 0..31 and unknown kinds rejected.
2. Left/logical-right shifts and rotates must use unsigned 32-bit arithmetic, with rotate-by-zero avoiding a 32-bit left shift.
3. Arithmetic-right shift by zero must be the identity.

**Checked by.** 1. `loop_unroll.c:119,121-128`.
2. `loop_unroll.c:120,123-124,126`.
3. `loop_unroll.c:125`.

**Tried.** `out/shifts.c` and `out/shift_left_rotate.c` judged `same`; together they exercised all four known kinds while unrolling IV uses.

**Open.** Nothing; no source-level case produced an unknown encoding, which line 128 rejects.

## `unroll_const_symbol_temp`

- hash: a7e529635c
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Recognizes a plain TEMP value whose sole definition copies a const-qualified global symbol, and returns that symbol operand.

**Needs.** 1. The candidate must be a non-lval, non-llocal TEMP vreg.
2. Exactly one instruction in the IR must define that vreg, and it must be an ASSIGN from a non-lval symbol reference.
3. The symbol and its type must be valid, const-qualified, and have the operand's basic type.

**Checked by.** 1. `loop_unroll.c:135-138`.
2. `loop_unroll.c:139-153`, including the early stop at two definitions and `irop_dest_defines_vreg`.
3. `loop_unroll.c:154-156`.

**Tried.** `out/const_table.c` and `out/const_table_ptr.c` judged `same`; both exercised rejection paths without changing the result.

**Open.** Neither program reached the acceptance at lines 154-158: earlier optimizations supplied a direct symbol in the first and a VAR rather than a TEMP in the second. The acceptance reasoning above is from the code, not positive dynamic coverage.

## `unroll_init_read_before_loop`

- hash: 167fbf8212
- status: draft
- report: loop-unroll-deletes-user-preloop-guard.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Reports whether the IV is read between its initialization and the loop, nominally excluding the pre-loop guard that unrolling removes.

**Needs.** 1. Every ordinary IV use in `(init_idx, start)` must be examined, including source operands, an MLA accumulator, and an lvalue destination address.
2. A `CMP iv` followed by `JUMPIF` may be excluded only if it is the actual dead zero-trip guard, not a user branch with another limit, condition, or target.
3. The caller must preserve the initialization whenever this scan reports a read.

**Checked by.** 1. `loop_unroll.c:166-170,174-179`.
2. NOTHING: lines 171-173 test only opcode, adjacency, and the first operand.
3. `loop_unroll.c:446-447`.

**Tried.** For condition 2, `out/preloop_user_guard.c` judged `hit`: a memory-writing body prevents the earlier eliminator from handling the loop, and full unrolling deletes the user's branch and init.

**Open.** `loop-unroll-deletes-user-preloop-guard.md`; the paired deletion is at `loop_unroll.c:450-466`.

## `try_unroll_loop_ex`

- hash: 20769827f7
- status: draft
- report: loop-unroll-deletes-user-preloop-guard.md, loop-unroll-drops-final-counter-value.md, loop-unroll-ignores-address-of-counter.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Discovers induction variables and delegates the complete unroll, unless the back edge is marked `no_unroll` or no IV exists.

**Needs.** 1. A rerolled back edge must not be unrolled.
2. IV discovery must supply at least one sound candidate.
3. The delegated unroller must validate and perform the rewrite while maintaining any supplied loop records.

**Checked by.** 1. `loop_unroll.c:189-194`.
2. `loop_unroll.c:196-202`, via `find_induction_vars_ex`.
3. `loop_unroll.c:204`, via `try_unroll_loop_ivs`.

**Tried.** The judged shift and table programs exercised the successful delegation; `out/preloop_user_guard.c` judged `hit` in the delegated rewrite. Listed open-report reproducers were not rerun.

**Open.** The new pre-loop-guard bug is in the delegated path. The listed final-counter and pointer-write reports also remain open in the callee/IV analysis rather than in this wrapper itself.

## `unroll_residual_insns`

- hash: 5e1b67581b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial cost-model heuristic: estimates how many body instructions remain non-constant once `iv_vr` becomes immediate and sets `*table_loads` to hint post-unroll propagation; overestimating or declining unrolling is always safe.

**Needs.**  None beyond the types (gates only the `UNROLL_MAX_TOTAL_MEM_INSNS` profitability cap and the optional `ssa:unroll_cascade` rerun).

**Checked by.**  `loop_unroll.c`: lines 34-105 (`UNROLL_MAX_FOLD` bounds `fold_vr`/`fold_tab`; `try_unroll_loop_ivs` enforces `UNROLL_MAX_RAW_MEM_INSNS` independently at line 285).

**Tried.**  Not required for trivial heuristic; exercised by `p12_unroll_table_loads.c` and `p28_unroll_table_const.c` (45/48 lines ran, `same`).

**Open.**  Nothing.
