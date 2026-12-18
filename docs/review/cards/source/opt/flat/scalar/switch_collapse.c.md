# source/opt/flat/scalar/switch_collapse.c

## `tcc_ir_opt_switch_collapse`

- hash: 1572f6b795
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  When the default and every table target of a SWITCH_TABLE reach equivalent endpoints through NOPs and JUMPs, it turns the dispatch into a NOP, or into a JUMP to the default target.

**Needs.**
1. The default and every table entry are examined, and each chain ends at a real instruction (no cycle, no out of range).
2. Skipping NOPs and unconditional JUMPs loses no effect.
3. Equal endpoint index, or two RETURNVOIDs, means the same behaviour.
4. Two RETURNVALUEs judged equal return the same value: the source is a true constant (not a memory read), with the same width and extension.
5. After a NOP, fall-through from i + 1 reaches an equivalent endpoint.
6. The rewritten JUMP has a valid dest slot and target.
7. The dispatch has no other effect (the index is only read).
8. Other entries into the case blocks (labels, `goto *p`) stay valid.
9. The left-over switch table does not mislead later passes or codegen.

**Checked by.**
1. 89-100 (sc_resolve_chain: 23-24, 38)
2. 28-35
3. 45, 53-54
4. Partly: 59-62 compare tag and imm32 only. is_lval, btype and is_unsigned: NOTHING.
5. 107-109
6. 112-113; SWITCH_TABLE has two operand slots (src1, src2), so JUMP's dest uses the first. Target is `default_target`, resolved at 89-90.
7. NOTHING (rests on the IR meaning of SWITCH_TABLE)
8. 110-115: only the dispatch is rewritten, no block is removed here.
9. NOTHING

**Tried.** (all "same"; programs in out/)
- 4, memory read: a.c, b.c (`return *(int *)16` as default, cases `return 16`). The dump of a.c shows a separate LOAD into a temp, so RETURNVALUE never held an IMM32 lvalue and the rewrite did not run.
- 4, width/sign: c.c, fl.c, p.c (u64 returns of 0xffffffff, -1, narrow values through variables and inline functions). Not collapsed where values differ; in c.c the dump shows `#4294967295` and `#-1` kept apart. The 64-bit constant path on ARM makes I64-tag operands (tccir_operand.c:627-634), which line 63 rejects.
- 5, 6, 9: e.c (the rewrite ran, including lines 107-115; forward gotos and a loop).
- 7, 8, 9: q.c (computed goto beside a collapsed switch, `continue` targets, two switches in a row), d.c (void returns, mixed targets; not shown to collapse).

**Open.**
- Condition 4 rests on what produces RETURNVALUE operands. I did not search all passes for one that puts a lvalue or 64-bit IMM32 into a RETURNVALUE before this pass runs. A test of is_lval, btype and is_unsigned at lines 61-62 would close it.
- Condition 9: I did not read the later users of `switch_tables`.
- Lines 83 and 86 (invalid table id, empty table) never ran.

## `sc_endpoints_equiv`

- hash: db61898797
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when two settled instruction indices end the function the same way: same index, both RETURNVOID, or both RETURNVALUE of an equal IMM32 source; else 0.

**Needs.**
1. Indices a, b are in range before compact_instructions is read.
2. Equal op is a real exit: only RETURNVOID / RETURNVALUE count, anything else with a different index is "different".
3. RETURNVALUE with equal IMM32: the two operands mean the same value, i.e. flags (is_lval/is_local/is_sym) and btype agree, not only tag and imm32.
4. src1 is really the returned operand (tcc_ir_op_get_src1 not IROP_NONE for out-of-pool).
5. Nothing with an effect lies between the dispatch and the compared endpoint on any path (caller's chain walk passes only NOP/JUMP).
6. Both returns belong to the same function, so the return type/ABI is the same.

**Checked by.**
1. switch_collapse.c:47
2. switch_collapse.c:51-56, 63
3. NOTHING (only sa.tag and imm32 compared, lines 59-62; flags and btype are never read)
4. switch_collapse.c:59-60 (a NONE src1 on both sides has tag NONE and falls to return 0 at 63)
5. switch_collapse.c: sc_resolve_chain (lines 22-31, caller guarantee)
6. IR is per function (caller: tcc_ir_opt_switch_collapse)

**Tried.**
3. Dense 10-case switches whose arms all return the same int/long long/float/double/uchar/schar constant, with one odd arm or odd fall-through return (b1.c, b2.c, c1.c): same at every level, 16 of 21 lines ran. Could not build an IMM32 is_lval operand (absolute-address load) in a valid host-checkable program, so that variant of 3 was not run.
5. Arms with a store, a cleanup attribute, a different constant, or a return of a variable (b1.c, c1.c): same.

**Open.**  Lines 48, 54, 60 never ran in any program (bad index, both RETURNVOID, differing tags); 52 (unequal op) ran in b1/b2, 55-56 (equal non-return op) only in c1, 63 (equal non-IMM32 tag) only in b2. Small switches (< 10 cases) did not reach this pass at all (a1.c, a2.c missed). Whether an IMM32 operand with is_lval set can reach RETURNVALUE is not known. The function is weak: it only ran on all-return switches.

## `sc_resolve_chain`

- hash: 54703c905c
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Follows `TCCIR_OP_NOP` fall-throughs and unconditional `TCCIR_OP_JUMP` branches from `start` using `visited` to detect cycles, returning the first non-`NOP`/non-`JUMP` instruction index or `-1` on cycle or out-of-bounds.

**Needs.**
1. `ir` is non-NULL and `visited` is a zero-initialized array of at least `ir->next_instruction_index` bytes.
2. Every instruction skipped (`NOP` and unconditional `JUMP`) has no runtime side effect before reaching the returned instruction index.
3. No `JUMP` target or fall-through steps past `n` without returning `-1`.

**Checked by.**
1. `switch_collapse.c:74,88,95,107` allocates `n` bytes and `memset`s `visited` to 0 before each call.
2. `sc_resolve_chain:28-35` skips only `TCCIR_OP_NOP` and `TCCIR_OP_JUMP` (no side effects).
3. `sc_resolve_chain:23-26,38` loops only while `cur >= 0 && cur < n`, checks/sets `visited[cur]`, and returns `-1` if the loop exits.

**Tried.**
- `out/t15_cmpf_switch.c` (`same`, 12/16 lines) and `out/t30_cov.c` (`same`, 10/16 lines).

**Open.**
- Lines 25 (cycle), 33-34 (`JUMP` in chain — case bodies in `t15`/`t30` started with `ASSIGN`, not direct `JUMP`), and 38 (OOB return `-1`) were not hit at runtime.
