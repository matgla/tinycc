# source/opt/flat/dce/redundant_cmp.c

## `tcc_ir_opt_redundant_cmp`

- hash: d048d53760
- status: draft
- report: redundant-cmp-deleted-flags-unprotected.md, redundant-cmp-ignores-asm-goto-entry.md, redundant-cmp-ignores-barrel-shift.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Turns into NOP a CMP identical to the CMP of a preceding CMP+JUMPIF, on either edge of that branch, and returns the count.

**Needs.**
1. No branch, switch or computed goto enters between the kept and the deleted CMP.
2. No asm goto enters between them.
3. Nothing between them changes the operands or the memory they read.
4. The two CMPs have identical operands (every field).
5. The two CMPs have identical side-table annotations (barrel shift).
6. Codegen really emits the kept CMP with full N/Z/C/V (no CBZ, ADDS/ANDS stand-in, 64-bit form).
7. Codegen preserves those flags up to every reader of the deleted CMP.
8. A volatile read by the deleted CMP is not lost.

**Checked by.**
1. redundant_cmp.c:205-207, 227-229, 236, 252-254; indirect: 148, 220
2. NOTHING (report: asm-goto-entry)
3. redundant_cmp.c:199-200, 222, 250 (only NOPs and the JUMPIF lie between)
4. redundant_cmp.c:52-54, 81-82
5. NOTHING (report: barrel-shift)
6. redundant_cmp.c:79 (64-bit), 210 (CBZ, and by its #0 EQ/NE test the ADDS/ANDS stand-in)
7. NOTHING (report: deleted-flags-unprotected)
8. redundant_cmp.c:71

**Tried.**
- Conditions 2 and 7 broke: out/g2.c, out/g3.c, out/g4.c (asm goto), out/h.c, out/t1.c, out/a1.c (flags) (all "hit"). out/g1.c: rejected (ARM asm on the hosts).
- v1.c: signedness, narrow operands, store through alias, loop, volatile: same (39 of 50 lines).
- a2.c: SELECT/SETIF readers with loads, shifts, and/or arms: same (40 of 50 lines).

**Open.**  A computed goto into the fall-through run relies on is_jump_target (line 170); not attacked. Lines 207-211, 228-229 were not seen to run in the "same" programs. Codegen peepholes other than CBZ, ADDS/ANDS and flag liveness (CAS branch, SUBS) were read only in part.

## `rcmp_may_become_cbz`

- hash: 8ef188d385
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when the CMP at `keep` and its JUMPIF at `jmp` may become a CBZ/CBNZ in codegen (32-bit compare with an immediate 0 on either side, branched on EQ/NE or on a non-immediate condition), so the caller does not use that compare as the flag source for deleting a later one.

**Needs.**
1. Every CMP + JUMPIF pair that codegen can fuse into CBZ/CBNZ gives 1 (a superset is safe, a miss is not).
2. A 64-bit compare gives 0 only if codegen never fuses a 64-bit compare.
3. The zero may be either operand (codegen's test is on src2 only; both sides is conservative).
4. A JUMPIF whose condition is not an immediate is treated as fusable.
5. The JUMPIF at `jmp` is the compare's own branch (caller: `rcmp_next_real(ir, i + 1)` is a JUMPIF, redundant_cmp.c:199-200).

**Checked by.**
1. redundant_cmp.c:99-106 for EQ/NE. NOTHING for ULE/UGT: codegen.c:5587 calls `ir_codegen_cbz_form(..., zero_cmp = 1, ...)`, which also fuses `CMP x,#0` branched on unsigned `<= 0` / `> 0` (codegen.c:2287; CBNZ for UGT at 5590), and this function returns 0 for those tokens. Codegen's own guard `ir_codegen_flags_read_at` at j+1, the fall-through and the target (codegen.c:2305-2307) still refuses the CBZ when a flag reader follows directly.
2. redundant_cmp.c:97-98 against codegen.c:5578 (`!cbz_a.src1.is_64bit`).
3. redundant_cmp.c:99-100.
4. redundant_cmp.c:103-104.
5. redundant_cmp.c:199-200 (caller).

**Tried.**
1 (ULE/UGT): out/rc2.c (`x > 0u` / `x <= 0u` followed by a signed compare of x with 0, directly and after a store, and the same test twice): judge `same`. The disassembly at -O1 keeps the second `cmp r0, #0` in every function (`cbz r0` then `cmp r0, #0; ite lt`), so no compare was deleted; `x > 0u` likely reaches redundant_cmp already as NE.
out/rc1.c (the comment's `if (x != 0) { if (x < 0) ...}`, `0 != x`, `x == 0` then `x > 0`, two-register compares, unsigned, long long): judge `same`, 12 of 13 lines ran (not 104).

**Open.**  Whether a `CMP x,#0` with a ULE/UGT JUMPIF can reach ra:redundant_cmp at all (no program made one); line 104 (non-immediate condition) never ran. TEST_ZERO is also fused into CBZ (codegen.c TEST_ZERO case) but is not a CMP, so the caller never takes it as a flag source; not reviewed further.

## `rcmp_operand_same`

- hash: 5edd7f56a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when two CMP operands are bit-identical (whole vr word: vreg position and type, tag, lval,
btype, complex; the 4-byte payload; is_unsigned, symbol-ness, is_param, aux), so the second CMP of the pair would
recompute the same flags.

**Needs.**
1. Same value source: same vreg / stack slot / symbol, the same lval-ness (register vs memory read).
2. Same immediate, stack offset or pool entry (the payload).
3. Same width (btype) and signedness of the operand.
4. Same access marks (aux, is_param).
5. The value named is unchanged between the two CMPs (registers and memory).
6. 64-bit operands (whose CMP flags depend on the reader) are never matched.

**Checked by.**
1. 52 (`a.vr == b.vr`: the whole word holds position, vreg_type, tag, is_lval, btype, is_complex; 53 sym is implied)
2. 52 (`a.u.imm32 == b.u.imm32`, the whole 4-byte union)
3. 52 (btype inside vr; is_unsigned)
4. 53-54
5. redundant_cmp.c: tcc_ir_opt_redundant_cmp (the gap must hold NOPs only, the taken edge must be the only entry)
6. redundant_cmp.c: rcmp_can_drop 79-80 (and rcmp_may_become_cbz for the CBZ case)

**Tried.**
- 1-4: out/a1.c (int, unsigned, signed/unsigned mix on the same registers, immediates 7/7/9, signed char) and
  out/a2.c (static global operand, `*p` memory operand, binary search three-way compare, short vs unsigned short):
  same, 4 of 4 lines ran.

**Open.**  The cross layout's `ldbl` byte is not compared (x86_64 only; long double CMPs are 64-bit or calls, so not
reached on ARM).  Pool-indexed operands with equal values but different pool indices are refused (a missed
optimization, not a miscompile).

## `rcmp_next_real`

- hash: 60b1c2e2cf
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial helper: returns the smallest index `>= from` with `op != TCCIR_OP_NOP`, or `-1` if none exists before `n`.

**Needs.**  None beyond the types (`from >= 0`).

**Checked by.**  Callers in `tcc_ir_opt_redundant_cmp` (`redundant_cmp.c:199, 222, 250`) pass `i + 1 >= 1`, `L > j >= 1`, and `j + 1 >= 2`.

**Tried.**  `out/p09_trap_and_nc.c` (5/5 lines covered, `same`).

**Open.**  Nothing.

## `rcmp_is_terminator`

- hash: 5b88bb59b0
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 only when `op` unconditionally transfers control away (`JUMP`, `IJUMP`, `SWITCH_TABLE`, `RETURNVALUE`, `RETURNVOID`, `TRAP`) so the following instruction is unreachable by fall-through.

**Needs.**
1. Every `op` for which `rcmp_is_terminator` returns 1 must never fall through to `idx + 1` in emitted machine code.
2. Returning 0 for other ops (`JUMPIF`, `SWITCH_LOAD`, calls) is conservative and only inhibits the taken-edge optimization.

**Checked by.**
1. `redundant_cmp.c:122-123` (`JUMP`, `IJUMP`, `SWITCH_TABLE`, `RETURNVALUE`, `RETURNVOID`, `TRAP` all end their basic block with no fall-through).
2. `redundant_cmp.c:120-124`.

**Tried.**  `out/p08_rcmp_taken.c` (3/3 lines covered, `same`).

**Open.**  Nothing.

## `rcmp_is_entry`

- hash: fb3d1fdeed
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial bitmap lookup: returns bit `idx` of `entry`.

**Needs.**  None beyond the types (`0 <= idx < n` where `entry` has `(n + 7) / 8` bytes).

**Checked by.**  Callers in `tcc_ir_opt_redundant_cmp` (`redundant_cmp.c:206, 225, 228, 253`) pass `k` bounded by `0 <= i + 1 <= k <= j < n`, `0 < L < n`, `L + 1 <= k <= m < n`, and `j + 1 <= k <= m < n`.

**Tried.**  `out/p01_rcmp_cgoto.c`, `out/p13_rcmp_switch_multi.c` (2/2 lines covered).

**Open.**  Nothing.
