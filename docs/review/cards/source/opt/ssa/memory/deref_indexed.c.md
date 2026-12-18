## `di_try`

- hash: e1663d7b49
- status: draft
- report: deref-indexed-index-parameter-written-through-pointer.md, deref-indexed-load-moves-above-local-write.md, deref-indexed-loop-index-changed-after-add.md, deref-indexed-takes-dereferenced-constant-for-offset.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Folds a single-use `ADD` feeding a dereferenced operand (`src1` or `src2`) of an arithmetic consumer at `i` into a `LOAD_INDEXED` placed at `add_idx`.

**Needs.**
1. `deref` is a non-complex, non-64-bit, `INT8`/`INT16`/`INT32` `VREG` deref whose `avr` has a single def (`ADD` without barrel shift) in the same block, used only at `i`.
2. Offset/shift immediate operands (`amt`, `a2`) are plain values (`!is_lval`).
3. On the scaled-index path, index `idx` is unchanged along every control-flow path from `d` (`SHL`) to `add_idx`, including via writes through `&idx` or calls.
4. No instruction in `(add_idx, i)` writes memory (including direct assignments to address-taken `VAR`s), branches, joins, or touches volatile memory.
5. `dest` preserves the loaded width and signedness of `deref` and carries access marks onto `base`.

**Checked by.**
1. `deref_indexed.c:131-147`.
2. NOTHING (`amt.is_lval` / `a2.is_lval` unchecked at lines 164, 180 — open report `deref-indexed-takes-dereferenced-constant-for-offset.md`).
3. NOTHING (`di_holds` / `di_redefined` only scans linearly and ignores pointer/call writes to `&idx` — open reports `deref-indexed-loop-index-changed-after-add.md`, `deref-indexed-index-parameter-written-through-pointer.md`).
4. `deref_indexed.c:197` (`ir_range_safe`), which misses direct writes to address-taken `VAR`s (`ASSIGN` to `VAR` — open report `deref-indexed-load-moves-above-local-write.md`).
5. `deref_indexed.c:203-206, 214` (`irop_indexed_load_dest`, `irop_carry_access_marks`).

**Tried.**  `out/di_cover.c` (`same`, 62/78 lines); `out/ar_temp_cover.c` (`same`, 57/78 lines). Did not re-test the four known open bugs per instructions.

**Open.**  Four open reports listed above; `di_redefined` (`deref_indexed.c:102-115`) also ignores `LOAD_POSTINC`/`STORE_POSTINC` (not present in SSA) and `STACKOFF` writes.

## `di_consumer_op`

- hash: 73f344d914
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for the ten arithmetic/compare ops a deref operand is folded into.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `di_plain_reg`

- hash: 41e89a3b26
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the operand is a by-value VREG-tag register read (no lval, no local/llocal/const).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `di_base_ok`

- hash: 17f176af7b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a by-value register or a SYMREF address that the indexed forms may take as base.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  A SYMREF with an addend as base was not run.

## `di_single_def_single_use`

- hash: 4c65fc1342
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of the sole defining instruction of a TEMP that has exactly one use, an instruction use; else -1.

**Needs.**  1. vr is a TEMP (only TEMPs have vinfo).
2. Exactly one definition in total, phi included.
3. Exactly one use, in an instruction, so the use is the consumer that holds the deref (the load may then disappear into the ADD).
4. The use info is current (rebuilt after a change).

**Checked by.**  1. line 82 and ssa_opt_vinfo (use_def.c:17).
2. line 85: ssa_opt_def_total counts phi defs.
3. lines 85-86; that this use is the consumer i follows because di_try took avr from i's operand. A vreg used twice by one instruction gives use_count 2, so it is declined.
4. The pass changes the IR in place and rebuilds only after the whole loop (line 243); a rewrite changes the uses of the base/index regs (ADD replaced by LOAD_INDEXED keeps the same operands, so counts of the base/index stay valid) and removes the avr use (consumer gets dest). Not NOTHING in effect: the stale count for avr is never read again.

**Tried.**  p5.c f/g, p8.c f/g/h: the function ran to the end (8 of 8 lines) and the folded results agree on all hosts and levels.

**Open.**  Nothing.

## `di_single_def`

- hash: 05fafb7838
- status: draft
- report: deref-indexed-loop-index-changed-after-add.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Is the operand stable wherever read: no vreg, or a TEMP with at most one definition (phi included).

**Needs.**  1. A TEMP with total defs <= 1 holds one value at every point, on every path. A phi-only TEMP (def_count 0, phi 1) counts 1 but changes per loop iteration.
2. A non-TEMP vreg answers 0 (vinfo NULL), so it goes to the linear scan.
3. An operand with no vreg (a constant) is stable.

**Checked by.**  1. line 98 (def_total). The phi-only case: the value changes along a back edge, which the pass does not look at; the open report deref-indexed-loop-index-changed-after-add.md is that missing condition (SHL to ADD along a path).
2. line 97-98: `vi &&` gives 0.
3. line 95-96.

**Tried.**  p8.c h: index redefined (`i = w`) after the pointer was formed: stayed correct. p5/p8 reached line 98 on the TEMP index. Short ranges only (di_redefined loop body never ran).

**Open.**  A phi-only TEMP index across a back edge: covered by the open loop report; no separate program made.

## `di_redefined`

- hash: 2a7b1fdaf7
- status: draft
- report: deref-indexed-loop-index-changed-after-add.md, deref-indexed-index-parameter-written-through-pointer.md, deref-indexed-load-moves-above-local-write.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when an instruction strictly between lo and hi has a non-lval dest naming vreg vr.

**Needs.**  1. Every write to vr in the range appears as a non-lval dest of an instruction with has_dest (calls with a return, ALU, LOAD, ASSIGN).
2. The instruction order lo..hi is the execution order on every path from lo to hi (no branch re-enters or leaves the range).
3. Writes to vr that are not instruction dests (a store through the address of a parameter/local, a call that takes its address) are absent or harmless.

**Checked by.**  1. lines 107-112 (only dests with has_dest; second destinations of multi-result ops are not examined: not seen to exist for a vreg dest).
2. NOTHING in this function; di_try checks only ADD and the consumer are in one block (142), not the SHL.
3. NOTHING: open reports deref-indexed-index-parameter-written-through-pointer.md and deref-indexed-load-moves-above-local-write.md.

**Tried.**  Only short ranges: the loop (106-113) never ran on the programs p5-p8 (lines 105-112 not reached), so the scan itself was not exercised dynamically; read for the dest rule only.

**Open.**  Whether the scan counts a CALL whose result goes into vr (has_dest) and an ASSIGN with an lval-less dest: read, not run, because no program got the pass to fold across a longer range. Condition 2 is covered by an open report.

## `di_holds`

- hash: 96d665b42c
- status: draft
- report: deref-indexed-loop-index-changed-after-add.md, deref-indexed-index-parameter-written-through-pointer.md, deref-indexed-load-moves-above-local-write.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the index operand read at the SHL (`from`) may be read again at the ADD (`at`) with the same value.

**Needs.**  1. A single-def TEMP, or no redefinition in the instruction range between, implies same value at `at`.
2. The same on every path from `from` to `at`, not only the textual range.
3. No store/call through a pointer changes the vreg's variable in between (address-taken parameter or local).

**Checked by.**  1. lines 120-122.
2. NOTHING (known: deref-indexed-loop-index-changed-after-add.md).
3. NOTHING (known: deref-indexed-index-parameter-written-through-pointer.md, deref-indexed-load-moves-above-local-write.md).

**Tried.**  p8.c h and p5.c: folds taken with a TEMP index, and a redefined index declined or kept correct; no new program beyond the known ones.

**Open.**  Nothing new; both NOTHINGs are open reports.

## `ssa_opt_deref_indexed`

- hash: ca00501dfd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For each consumer op (not a barrel-shifted one) tries di_try on both sources, then rebuilds the use info if any change.

**Needs.**  1. The pass runs only with a CFG and opt_indexed_memory.
2. A consumer carrying a barrel shift is skipped (its orig_index operand slot differs).
3. After the first side's rewrite the second side sees the updated ADD/LOAD_INDEXED (the use data is stale until line 243).
4. A CMP consumer: the flags it sets are unchanged when its operand becomes a register.

**Checked by.**  1. line 229.
2. line 235.
3. the second side's avr has its own ADD; di_single_def_single_use reads vinfo built before, but its facts for the other side's vreg are unchanged by the first rewrite; the range check at 193 treats the first ADD (now LOAD_INDEXED, a memory read) as allowed (MEM_READ not masked).
4. NOTHING needed: only the operand kind changes; no flag hazards between ADD and consumer are moved (the load is moved up, loads do not touch flags).

**Tried.**  p5.c f/g (consumer XOR/SUB/CMP over a loaded pointer plus a loaded offset): folded and agree at every level; p8.c f/g/h with SHL scale 1 and 2. CMP with the deref on either side in p1-p4 never reached the pass because the flat fusion already folded those: only shapes with a pointer loaded from memory reach the SSA pass.

**Open.**  Both-sides case where the same ADD feeds two derefs (use_count 2, declined). Consumers other than XOR/SUB/CMP at the SSA pass not exercised: AND/OR/SHL/SHR/SAR/MUL read the same way. Dest narrowing of the load (irop_indexed_load_dest) not attacked beyond short/uchar loads.
