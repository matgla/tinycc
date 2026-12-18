# source/opt/util/expr_equal.c

## `ir_opt_pure_def_equal`

- hash: e8af1a7635
- status: draft
- report: cse-eq-vreg-redefined-by-back-edge.md, cse-eq-memory-stable-ignores-join-at-second-read.md, cse-eq-deref-ignores-access-width-sign.md, cse-eq-memory-stable-ignores-builtin-setjmp.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: fact

**Says.**  Returns 1 when the two defining instructions are taken to compute the same value.

**Needs.**
1. Same operation and condition.
2. Neither is a volatile access.
3. Each vreg operand holds one value at both reads, on every path.
4. Memory read is unwritten between the reads on every path, including a path entering at the later one.
5. No returns-twice point between the reads.
6. Dereferences have the same width and signedness.
7. The result widths/types of the two defs agree.
8. Operand order matters only for non-commutative ops.
9. Calls: same const helper, same argument count and values.
10. SETIF: the CMP found at def-1 is the one that sets its flags, with equal operands.
11. A nested function does not change an operand between the reads (static chain).

**Checked by.**
1. 183, 298
2. 187, 382
3. NOTHING (437-444 compares textual definitions) -- report
4. 191-194, 132-155, but not a join at `hi` -- report
5. NOTHING (128 gaps IR_HZ_NONLOCAL) -- report
6. NOTHING for vreg derefs (424) -- report
7. NOTHING
8. 206-232 (MLA 249-255)
9. 266-288
10. 301-315 (op test only; join between CMP and SETIF not tested)
11. 145, only when the operand is read as memory (191); not attacked

**Tried.**
7: out/q2.c (char/short/int copies of one value): missed, the defs did not reach the comparison.
10: out/s2.c (`x<y` vs `x<y`, signed vs unsigned): same, 40 of 99 lines; CMP equality path only partly ran.
11: out/p8.c rejected (clang has no nested functions); not attacked.
9: out/r4.c (isnan, f2d in a loop): same, 28 of 99 lines.

**Open.**  FUNCCALLVAL and MLA cases hardly or never ran. The other IR_LEGACY_GAP items (asm output, VLA ops,
LOAD_POSTINC pointer update) were not attacked. Other callers of `ir_opt_pure_expr_equal` (branch.c, self_copy.c)
share conditions 3-6 and were not tried.

## `ir_opt_nonvreg_expr_equal`

- hash: a9f9d4f148
- status: draft
- report: nonvreg-expr-equal-stackoff-ignores-is-unsigned.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if two non-vreg operands (stack slots or symbol references) denote the same memory read, by tag, flags, offset, symbol, addend and pool flags.

**Needs.**
1. Same tag.
2. Same slot identity: vreg, offset, local/llocal, param.
3. Same access type: btype (width) AND signedness AND lval-ness.
4. SYMREF: same sym, addend, pool flags (same object, not just alias).
5. Equal operands also hold the same value at both uses (no write between): caller's duty.
6. Constness/volatility of the access is irrelevant or checked by the caller.

**Checked by.**
1. expr_equal.c: 25.
2. expr_equal.c: 33.
3. btype: 34 and 44, lval: 33 and 42; signedness: SYMREF 43 only; STACKOFF NOTHING.
4. expr_equal.c: 56 (alias symbols just compare unequal, conservative).
5. NOTHING here; cmp_expr_fold.c callers (known open reports cover this).
6. cmp_expr_fold.c: 255 (volatile).

**Tried.**
3 (stack): out/c1.c, c2.c: hit, new report. out/b3.c f/h variants did not differ.
Global `unsigned char` read as signed vs unsigned (a2.c): same, SYMREF path rejects via is_unsigned.
Struct/array locals with sink(), same-slot reads around a store (b1, b2): missed, never reached the function.
a1, a3 (union/escape-free locals): missed, locals became vregs.

**Open.**  Weak coverage: the function ran only in a2.c (10 of 23 lines) and c1/c2 (stack branch). Not exercised: SYMREF addend/flags comparison, STRUCT btype aux_data symref index (line 1919 of tccir_operand.c), param slots, llocal. Did not read the earlier card.

## `ir_opt_setif_cmp_operand_equal`

- hash: 699af66667
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-08
- kind: fact

**Says.** Returns 1 if two CMP operands are provably equal via recursive expression equality, STACKOFF identity, or constant evaluation, 0 otherwise.

**Needs.**
1. Neither operand names a volatile variable.
2. For STACKOFF operands: same vreg, offset, and all identity/attribute flags match.
3. For constants: both evaluate to the same u64 value.
4. The caller has proven memory stability between the two CMP sites.

**Checked by.**
1. L64–65 tests volatile.
2. L75–76 tests STACKOFF attributes.
3. L82–83 tests constant evaluation equality.
4. NOTHING (guaranteed by caller at L318 in `ir_opt_pure_def_equal` SETIF case).

**Tried.** For condition 4: no program reached this function; no verdict shows a line of it running.

**Open.** No program reached this function. The caller's memory-stability guarantee (condition 4) depends on the same masked-hazard weaknesses documented for `ir_opt_pure_def_memory_stable`.

## `ir_opt_collect_var_read_ids`

- hash: 68c4eb93ee
- status: draft
- report: global-reload-add-fold.md
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-08
- kind: fact

**Says.** Collects the vreg IDs of lvalue-named VAR/PARAM reads from an instruction's source operands into a caller-provided array, returning the updated count.

**Needs.**
1. Source operands are gathered only for opcodes that have src1, src2, or an MLA accumulator.
2. A source operand that is lval and has a valid VAR/PARAM vreg must be recorded; non-lval or non-VAR/PARAM operands must be skipped.

**Checked by.**
1. L95–100 check has_src1, has_src2, and MLA accumulator.
2. L105–108 check is_lval and vreg type.

**Tried.** r1_2.c ran 13 of 16 lines (not 98–100, 106). r2_6.c ran 12 of 16 lines (not 98–100, 106, 109). r1_3.c ran 11 of 16 lines (not 98–100, 107–109). The MLA accumulator path and the non-lval skip were never exercised. The recording path (L109) ran in r1_2.c.

**Open.** The MLA accumulator path (lines 99–100) and the non-lval skip (line 106) were never exercised by any program.

## `ir_opt_pure_def_memory_stable`

- hash: a3060d1cd5
- status: draft
- report: cse-eq-memory-stable-ignores-join-at-second-read.md, cse-eq-vreg-redefined-by-back-edge.md, cse-eq-memory-stable-ignores-builtin-setjmp.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when no instruction strictly between two defs/uses (by index) can change what a memory read or a VAR/PARAM lvalue read by them returns; 0 otherwise.

**Needs.**
1. No instruction between them writes memory (STORE, memory-naming dest, non-pure call, asm, VLA/stack ops).
2. No instruction between them redefines a VAR/PARAM vreg that either endpoint reads as an lvalue (pointer or variable).
3. A VAR/PARAM vreg read as a plain value (not lval) by the endpoint is not redefined between them.
4. Ops with a second dest or that update a source (post-increment writeback) are seen as redefinitions.
5. Straight-line index order equals execution order: no join/back-edge enters between or at the later point.
6. No returns-twice (setjmp) instruction between them.
7. Callee judged pure by name really is the library helper.

**Checked by.**
1. line 125-136 (hazard mask; IR_HZ_MEM_WRITE kept), 138-146 for calls.
2. lines 148-153 (dest vreg compared with collected lval read ids).
3. NOTHING here (collect skips non-lval at line 105); the callers' vreg recursion is assumed to compare those.
4. NOTHING (IR_HZ_UPDATES_SRC is masked out, line 127; only first dest is compared at 150).
5. NOTHING (JOIN_END, BRANCH masked out, lines 128-129) - known reports.
6. NOTHING (TRAP/NONLOCAL masked out) - known report.
7. source/opt/util/purity.c: ir_opt_helper_table_name (line 107, library-helper test).

**Tried.**
- 3: out/t1.c, t3.c: `x + g` / `(x^g)+3` with x reassigned between reads: same.
- 2, 4: out/t4.c, t5.c, t6.c: p reassigned, p++, `*pp` with (*pp)++, pointer returned by a call, in loops: same.
- 1: out/t2.c, t3.c, t5.c: store through alias pointer, asm memory clobber, call that writes global, narrower store into the int: same.

**Open.**  Weak: only 6 programs, all same; line 152 ran only in t3.c and 153 in none (judge line data). Not tried: ops with two dests (UMULL, asm outputs), ARM inline-asm redefinition of a pointer (the hosts cannot build it, would need stated output), atomics, VLA ops. (The flag-compare helper path 145-146 ran in t3.c and t5.c, `same`.)

## `ir_opt_pure_def_has_memory_read`

- hash: ab15135781
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-08
- kind: fact

**Says.** Returns 1 if an instruction's source operands include an lvalue (memory read), 0 otherwise.

**Needs.**
1. The instruction has src1, src2, or an MLA accumulator operand.
2. An lval source operand indicates a memory read.

**Checked by.**
1. L161–166 check has_src1/has_src2/MLA and is_lval.

**Tried.** r1_2.c ran 5 of 8 lines (not: 162–166). r1_4.c ran 5 of 8 lines (not: 162–166). r2_6.c ran 3 of 8 lines (not: 163–167). r1_3.c ran 3 of 8 lines (not: 163–167). The src2 lval path (lines 163–164) and the MLA accumulator lval path (lines 165–166) were never exercised.

**Open.** The src2 lval path and the MLA accumulator lval path were never exercised by any program.

## `ir_opt_load_temp_addr`

- hash: e97826b2f7
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-08
- kind: fact

**Says.** Returns 1 and outputs the address operand and definition index if the operand is a non-lval VREG whose single definition is a LOAD from an lvalue source, 0 otherwise.

**Needs.**
1. The operand is a non-lval VREG with a valid vreg ID.
2. The vreg has exactly one definition.
3. That definition is a LOAD instruction.
4. The LOAD's source operand is an lvalue.

**Checked by.**
1. L340–341 checks is_lval and tag.
2. L343 checks vreg validity and single def.
3. L349 checks LOAD opcode.
4. L352 checks src is_lval.

**Tried.** No program reached this function; no verdict shows a line of it running.

**Open.** No program reached this function. The alias/symbol and stability concerns from Paths 6, 3, 5, and 7 apply to its callers.

## `ir_opt_pure_expr_equal`

- hash: 0db82ec96c
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-08
- kind: fact

**Says.** Returns whether two operands are provably equal by delegating to `ir_opt_pure_expr_equal_impl`.

**Needs.**
1. (Trivial one-line delegation; no independent condition.)

**Checked by.**
1. NOTHING (the delegation itself has no condition to test; correctness depends entirely on `ir_opt_pure_expr_equal_impl`).

**Tried.** No program ran a line of this wrapper directly, though its callee was reached indirectly.

**Open.** Nothing; it is a trivial wrapper with no independent logic.

## `ir_opt_pure_expr_equal_impl`

- hash: e86167b29a
- status: draft
- report: cse-eq-vreg-deref-ignores-memory-store.md, cse-eq-deref-ignores-access-width-sign.md, cse-eq-memory-stable-ignores-builtin-setjmp.md, cse-eq-memory-stable-ignores-join-at-second-read.md, cse-eq-vreg-redefined-by-back-edge.md, nonvreg-expr-equal-stackoff-ignores-is-unsigned.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 only when operands `a` (at `a_use_idx`) and `b` (at `b_use_idx`) evaluate to the same runtime value.

**Needs.**
1. Recursion terminates cleanly (`depth <= 12`).
2. Immediates match in value, width, and signedness/FP-ness (`IMM32` vs `I64` vs `F32` vs `F64`).
3. Volatile variable reads and volatile memory derefs (`SYMREF`, `STACKOFF`, or `VREG` with `is_lval`) are never equated.
4. Cross-tag comparison (`LOAD` temp vs direct `SYMREF`/`STACKOFF`) requires matching address/type/sign and stable memory between `lidx` and `use_idx`.
5. Non-vreg comparisons (`SYMREF`/`STACKOFF`) require matching address, access width/sign (`btype`, `is_unsigned`), and stable memory between `a_use_idx` and `b_use_idx` when `is_lval`.
6. Vreg comparisons require matching `is_lval`, matching access type/width/signedness (`btype`, `is_unsigned`), stable memory between `a_use_idx` and `b_use_idx` when `is_lval`, and a single common value on every path (not merely equal textual `tcc_ir_find_defining_instruction` index or `addrtaken` stability).

**Checked by.**
1. Lines 369-370 check `depth > 12`.
2. Lines 372-377 check `irop_get_imm64_ex(ir, a) == irop_get_imm64_ex(ir, b)` without checking tag/width/`is_unsigned` (`IMM32` sign-extends in `irop_get_imm64_ex`: NOTHING).
3. Lines 382-383 call `tcc_ir_operand_names_volatile_var` (catches volatile `VAR`/`PARAM` only); volatile `SYMREF`, `STACKOFF`, and `VREG` derefs (`irop_access_is_volatile`) are NOT checked at lines 404, 408, 414, 425 (NOTHING).
4. Lines 397-410 call `ir_opt_load_temp_addr`, `ir_opt_nonvreg_expr_equal` (open report `nonvreg-expr-equal-stackoff-ignores-is-unsigned.md`), and `ir_opt_pure_def_memory_stable` (open reports `cse-eq-memory-stable-ignores-builtin-setjmp.md`, `cse-eq-memory-stable-ignores-join-at-second-read.md`).
5. Lines 412-421 call `ir_opt_nonvreg_expr_equal` and `ir_opt_pure_def_memory_stable` (same open reports).
6. Line 424 checks `a.is_lval != b.is_lval`; `btype` and `is_unsigned` are checked ONLY for `a_vr < 0 || b_vr < 0` at 433-434 (missing for `a_vr >= 0`: open report `cse-eq-deref-ignores-access-width-sign.md`, and NOTHING for non-lval `VREG`s); `a_def_idx < 0 || a_def_idx == b_def_idx` at 440-457 returns 1 before `tcc_ir_vreg_has_single_def` (open report `cse-eq-vreg-redefined-by-back-edge.md`); `a.is_lval` VREG derefs NEVER call `ir_opt_pure_def_memory_stable(ir, a_use_idx, b_use_idx)` at 425-462 (NOTHING -> confirmed `hit` in `t10_isnan_deref_store.c`).

**Tried.**
- `t10_isnan_deref_store.c`: `hit` (`__isnanf(*p)`, `isnan(*p)`, `isnan((double)*p)` separated by `*q = NaN` print `1\n1\n1\n` at `-O1`/`-O2`/`-Os`, expected `0\n0\n0\n`; `TCC_DISABLE_PASS=cmp_expr_fold` restores `0\n0\n0\n`, filed as `cse-eq-vreg-deref-ignores-memory-store.md`).
- `t02_expr_eq_chains.c`, `t08_expr_eq_types_imm_load.c`, `t09_expr_eq_deep_and_addrtaken.c`, `t11_expr_eq_coverage.c`, `t12_expr_eq_more.c`, `t15_expr_eq_imm_and_struct.c`, `t20_copy_fwd_big.c`: `same` for `IMM32`/`I64` (`f_imm_types`, `f_imm_u32_i64`), non-lval `btype`/`is_unsigned` (`f_narrow_vreg`, `f_char_param_sign`), and volatile `SYMREF`/`VREG` derefs in single-threaded RAM.

**Open.**  Lines 404-409 (`ir_opt_load_temp_addr` return branch) did not run even with `struct Big10` in `t20`; volatile `SYMREF`/`VREG` derefs in `ir_opt_pure_expr_equal_impl` cannot fail single-threaded RAM judge runs without MMIO/ISR.
