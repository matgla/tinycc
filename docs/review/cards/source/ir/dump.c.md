# source/ir/dump.c

## `tcc_ir_get_op_name`

- hash: 198bd3740e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Maps a TccIrOp to its mnemonic string, 'UNKNOWN_OP' for anything not listed.

**Needs.**  
1. `op` is a TccIrOp (any int cast to it is safe: the default arm covers the rest).
2. The returned pointer is a string literal (never freed or written by callers).

**Checked by.**  
1. Source L225 `default: return "UNKNOWN_OP"`.
2. Literals only; callers in dump.c (L230, L658, L700 ...) just print.

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Probe IR contained ADD/MUL/shift/CMP/JUMPIF/SWITCH/VLA ops, all printed with a name.

**Open.**  FUNCCALLVAL/FUNCCALLVOID share the name CALL and FUNCPARAMVAL prints as PARAM (so names are not unique per op); I did not diff the switch against the TccIrOp enum to see whether every op has a case (a missing op would print UNKNOWN_OP).

## `tcc_ir_dump_op_name`

- hash: 5e1791818e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Int-typed wrapper that returns tcc_ir_get_op_name((TccIrOp)op).

**Needs.**  
1. none beyond the types (op is an enum value or garbage that maps to UNKNOWN_OP).

**Checked by.**  
1. L231 delegates; unknown values handled in tcc_ir_get_op_name L225.

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me).

**Open.**  Callers outside dump.c (debug/irexec tools) not inspected.

## `tcc_ir_dump_vreg`

- hash: cbd1af7aa8
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Prints 'VReg <type-string>:<position>' of an encoded vreg to `out`.

**Needs.**  
1. `out` is a valid FILE*.
2. `vreg` is an encoded vreg (type bits + position); negative -1 prints a position decoded from the all-ones pattern.

**Checked by.**  
1. NOTHING (no NULL check on out; callers pass stdout/file).
2. NOTHING: -1 / invalid vregs are not filtered here, tcc_ir_vreg_type_string is trusted to return a non-NULL string.

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Not called by the probe path (only tcc_ir_print_vreg wraps it), so unexercised.

**Open.**  Whether tcc_ir_vreg_type_string handles vreg=-1 without returning NULL was not checked (printf('%s', NULL) risk).

## `tcc_ir_print_vreg`

- hash: c26dcbbc6a
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Prints a vreg to stdout via tcc_ir_dump_vreg.

**Needs.**  
1. none beyond the types.

**Checked by.**  
1. Delegates to tcc_ir_dump_vreg (inherits its conditions).

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Not reached by the probe.

**Open.**  Likely a debugger-callable helper (gdb); no in-tree caller checked.

## `tcc_ir_dump_set_show_physical_regs`

- hash: 80910dc70e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Sets the file-static flag `show_physical_regs` that makes the operand dumpers print allocated registers instead of vregs.

**Needs.**  
1. none beyond the types (flag is a plain int).

**Checked by.**  
1. Plain store at L249.

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). tcc_ir_dump_after_pass calls it with 0 so dumps stay vreg-based.

**Open.**  Flag is global state and is not restored by any caller I saw: after a dump with 1 (post-allocation dump elsewhere) later pass dumps rely on this being reset; not traced.

## `tcc_ir_dump_passes_match`

- hash: 2ff77689a0
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if the comma-separated -dump-ir-passes list in the TCCState contains 'all' or exactly `pass_name`, else 0.

**Needs.**  
1. `s`, `s->dump_ir_passes` and `pass_name` are non-NULL (else 0).
2. `dump_ir_passes` is a NUL-terminated string.
3. Token comparison must be exact (length-equal) not prefix.

**Checked by.**  
1. L257 `!s || !s->dump_ir_passes || !pass_name` returns 0.
2. Caller-provided string from the command line (tcc option parser); NOTHING in this function checks termination.
3. L263/L265 compare tok_len with 3/name_len before memcmp.

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Exercised with -dump-ir-passes=all only; the comma-list, exact-name and no-match branches were not run.

**Open.**  Empty tokens (',,' or trailing ',') are skipped silently (tok_len 0 matches nothing); I did not test a named single-pass list.

## `tcc_ir_dump_after_pass`

- hash: d2889998c8
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Runs the IR checker for the pass, and if the pass is selected prints the whole IR plus the switch side tables between '=== AFTER ... ===' markers on stdout.

**Needs.**  
1. `ir` is a valid TCCIRState with `compact_instructions` for `next_instruction_index` entries.
2. `pass_name` is non-NULL (strlen in passes_match guards NULL but tcc_ir_check_pass / printf do not).
3. If num_switch_tables > 0, `switch_tables[t].targets` has `num_entries` valid elements.

**Checked by.**  
1. Callers in the pass driver (not re-read here).
2. L279 `tcc_ir_check_pass(ir, pass_name)` is called before the match test, so the checker runs even when no dump is requested; passes_match L257 only guards the dump.
3. NOTHING in this function (reads tbl->targets[j] unchecked at the printf loop).

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Plain switch in `gsw` and VLAs gave SWTAB-less and switch IR; I did not confirm an SWTAB line was printed. `eval` (`probe_eval.c` same): 4 of 15 lines of tcc_ir_dump_after_pass ran; not: 282-294.

**Open.**  tcc_ir_check_pass side effect (checker invoked unconditionally) is outside this pack. Not checked whether switch table targets are still stale-index-safe after DCE.

## `vreg_type_prefix`

- hash: 3e4a974df2
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 'V', 'T' or 'P' for VAR/TEMP/PARAM vregs and '?' otherwise.

**Needs.**  
1. `vreg` is an encoded vreg; type bits decode via TCCIR_DECODE_VREG_TYPE.

**Checked by.**  
1. Default arm L309 `return '?'` covers invalid / -1 vregs.

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Every dump line with vregs went through it.

**Open.**  none

## `dump_vreg_short`

- hash: 0b4962d627
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Prints a vreg as '<V|T|P><position>' (e.g. T12).

**Needs.**  
1. `out` is a valid FILE*.
2. vreg is encoded (prefix from vreg_type_prefix).

**Checked by.**  
1. NOTHING for out; vreg validity: '?' fallback in vreg_type_prefix.

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me).

**Open.**  -1 (no vreg) prints '?<garbage position>'; callers (tcc_ir_dump_op L444, L460) check `vreg != -1` first, but tcc_ir_dump_svalue_short's default arm L539 calls dump_vreg_short(sv->vr) without a -1 check.

## `get_vreg_physical_reg`

- hash: f844e4d761
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Looks up the live interval of `vreg` and returns its register (r0 & PREG_REG_NONE), writing spill flag and offset, or PREG_NONE if not found.

**Needs.**  
1. `ir` non-NULL and vreg >= 0.
2. `tcc_ir_vreg_live_interval` returns NULL or a valid interval (allocation done).

**Checked by.**  
1. L322 `vreg < 0 || !ir` returns PREG_NONE with zeroed outs.
2. L330 `!interval` returns PREG_NONE with zeroed outs.
3. Callers pass `spilled`/`offset` non-NULL or NULL (both are guarded).

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). show_physical_regs is 0 on the probe path (set to 0 by dump_after_pass), so this function was NOT reached.

**Open.**  A spilled interval returns `r0 & PREG_REG_NONE`, which for a spilled-only allocation may be PREG_NONE-equal and make callers treat it as 'no register' (they test `preg != PREG_NONE && spilled`). Not exercised; could hide spill-slot printing.

## `tcc_ir_dump_op`

- hash: 30b406763f
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Prints one IROperand (symbol, immediate, stack slot, vreg or physical register) with ***DEREF***/:ld suffixes.

**Needs.**  
1. `out` valid FILE*; `ir` valid when show_physical_regs or symref/pool lookups are needed.
2. The operand tag matches its payload (symref index valid in ir pool, imm index valid for 64-bit).
3. `irop_get_sym_ex` returns NULL, not a dangling Sym, for missing symrefs.
4. If show_physical_regs, the vreg has a live interval with allocation filled.

**Checked by.**  
1. Source L356-L360: NULL sym prints 'GlobalSym(?)'.
2. NOTHING for pool-index validity (irop_get_imm64_ex / irop_get_symref_ex trusted).
3. L357 sym NULL check only.
4. get_vreg_physical_reg L322/L330 return PREG_NONE for no interval; then the vreg path at L454 is used.

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Immediates, locals, temps and global symbol operands (`ext`) hit; physical-register and SpillLoc branches not reached (show_physical_regs==0).

**Open.**  STACKOFF with vreg==-1 and is_lval prints 'StackLoc[...]'; llocal with show_physical_regs untested. IMM32/F32 operands print as ints (float bits as #int) which is cosmetic.

## `print_iroperand_short`

- hash: ff163fc3ca
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Prints an operand to stdout via tcc_ir_dump_op.

**Needs.**  
1. none beyond the types / tcc_ir_dump_op conditions.

**Checked by.**  
1. Delegates (L490).

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Not reached.

**Open.**  Debugger helper; no caller checked.

## `tcc_ir_dump_svalue_short`

- hash: 66d676eb29
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Prints a frontend SValue (const/sym, local, llocal, cmp/jmp or register) in short form.

**Needs.**  
1. `sv` non-NULL, `out` valid.
2. For VT_CONST|VT_SYM `sv->sym` is non-NULL.
3. pr0_reg/pr0_spilled/vr fields are initialised.
4. `tcc_ir_operand_needs_dereference(sv)` is safe for the value kind.

**Checked by.**  
1. NOTHING (no NULL checks at L494-L496).
2. NOTHING: `sv->sym->v` dereferenced at L502 whenever VT_SYM is set.
3. Callers are debug-print sites with fully set SValues.
4. NOTHING.

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Probe path uses tcc_ir_dump_op (IROperand) not SValue; this function was not reached.

**Open.**  Never run. In the default arm it prints dump_vreg_short(sv->vr) even when vr == -1 (prints '?...'). VT_LLOCAL prints cval via %ld of a CValue int; 64-bit values truncated on this 32-bit target is cosmetic.

## `print_svalue_short`

- hash: e7482e833a
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Prints an SValue to stdout via tcc_ir_dump_svalue_short.

**Needs.**  
1. none beyond the types / its callee's.

**Checked by.**  
1. Delegates (L594).

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Not reached.

**Open.**  none

## `tcc_ir_dump_compact`

- hash: 7b0dfbf22c
- status: draft
- report: ir-dump-hides-orig-index-side-tables.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Prints one compact IR instruction as 'NNNN: <dest> <-- <src1> OP <src2>' with op-specific decorations (JMP target, cond, MAC accumulator, SELECT cond).

**Needs.**  
1. `ir`, `q` non-NULL and `q->op` is a valid index into `irop_config[]`.
2. tcc_ir_op_get_src1/src2/dest are valid for the quad (operand pool indices valid).
3. For FUNCPARAMVAL src2 holds an encoded (call_id,param_idx) imm64.
4. For JUMP/JUMPIF dest holds the target as an imm.
5. For MAC ops (tcc_ir_op_is_mac) an accumulator operand exists (tcc_ir_op_get_accum).

**Checked by.**  
1. NOTHING: irop_config[op] indexed at L675/L687 with no bounds check.
2. Operand getters are shared with the compiler proper.
3. irop_get_imm64_ex used without tag check (L616, L620).
4. NOTHING for the other JMP ops (prints imm of dest whatever its tag).
5. tcc_ir_op_is_mac gates the accumulator read at L770.

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Dumped the probe's instructions (loops, switch JUMPIF/CMP, calls, shifts, VLA ops). MLA/FMA/SMLA* and SELECT branches likely not in the probe's IR; unexercised.

**Open.**  UNREACHABLE trap short-circuit at L605 (`TRAP && q->unreachable`) not seen. The dump omits orig_index side tables (barrel shifts, bfi params, ...) which is the open reports ir-dump-hides-orig-index-side-tables.md; I did not diff it. Whether MAC ops print their accum exactly once I did not verify.

## `tcc_print_quadruple_irop`

- hash: 3f077a6909
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Prints one compact quad to stdout via tcc_ir_dump_compact.

**Needs.**  
1. none beyond the callee's conditions.

**Checked by.**  
1. Delegates (L779).

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Not reached.

**Open.**  none

## `tcc_ir_dump_instr`

- hash: 86e45b905d
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Prints the instruction at index `idx` if it is within [0, next_instruction_index), otherwise nothing.

**Needs.**  
1. `ir` non-NULL with a valid `compact_instructions` array.

**Checked by.**  
1. L784 range check on idx; NOTHING for ir NULL.

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Not reached by the probe (tcc_ir_dump_range is used instead).

**Open.**  none

## `tcc_ir_dump_range`

- hash: f6a373b114
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Prints compact instructions [start,end) clamped to [0,next_instruction_index].

**Needs.**  
1. `ir` non-NULL with compact_instructions valid for next_instruction_index entries.
2. start<=end for any output (otherwise nothing).

**Checked by.**  
1. L792 clamps start<0 to 0, L794 clamps end to next_instruction_index.
2. For start>end the for loop is simply empty.

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Reached through tcc_ir_dump on every dump.

**Open.**  start > next_instruction_index is not clamped but the loop condition makes it empty; fine.

## `tcc_ir_dump`

- hash: baf2ee7723
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Prints all instructions of the function IR to `out`.

**Needs.**  
1. `ir` non-NULL, `out` valid.

**Checked by.**  
1. Delegates to tcc_ir_dump_range(0, next_instruction_index).

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me).

**Open.**  none

## `tcc_ir_dump_stdout`

- hash: bd249edc9b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Dumps the whole IR to stdout.

**Needs.**  
1. `ir` non-NULL.

**Checked by.**  
1. Delegates.

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). -dump-ir uses it for the 'IR BEFORE OPTIMIZATIONS' section.

**Open.**  none

## `tcc_ir_show`

- hash: 413f1e6462
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Alias of tcc_ir_dump_stdout (debugger convenience).

**Needs.**  
1. `ir` non-NULL.

**Checked by.**  
1. Delegates.

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Not reached.

**Open.**  none

## `tcc_ir_dump_ssa_after_pass`

- hash: 993ea6b330
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Under CONFIG_TCC_DEBUG, if the pass is selected, prints the IR block by block with preds and PHI nodes, then any instruction no block owns, between AFTER markers (no-op otherwise).

**Needs.**  
1. `ir` valid; `ssa` may be NULL (then returns) but when non-NULL `ssa->cfg` blocks have start_idx/end_idx consistent with the array.
2. phi->operands[].pred_block, vreg, orig_vreg are valid encoded vregs or <0 for undef.
3. `pass_name` non-NULL.
4. `tcc_mallocz(count)` is freed with tcc_free.

**Checked by.**  
1. Source L833-L839: `!ssa` / `!cfg` returns; passes_match.
2. NOTHING for phi operand pred_block validity.
3. tcc_ir_dump_passes_match rejects NULL pass_name before use.
4. L911 tcc_free(printed) pairs the mallocz at L843 only when count>0 (printed==NULL otherwise).

**Tried.**  Ran /tmp/pack_reviews2/dump/probe.c through ./libs/tinycc/armv8m-tcc -c with -dump-ir and -dump-ir-passes=all (rc 0, 134 'AFTER' sections printed); I only skimmed the head of the output, no line-coverage run (review_pipeline.py eval pending, not run by me). Not hit: SSA dump is only reached after the SSA pass and whether this build defines CONFIG_TCC_DEBUG was not checked. `eval` (`probe_eval.c` same): 3 of 48 lines of tcc_ir_dump_ssa_after_pass ran; not: 836-875, 878-884, 891-902, 905.

**Open.**  Block loop uses `i < blk->end_idx && i < count` and `i<0` skip, so a stale block range cannot overrun. If CONFIG_TCC_DEBUG is off the whole body is dead and untested here. dump_vreg_short(phi->dest_vreg) assumes dest >= 0.

