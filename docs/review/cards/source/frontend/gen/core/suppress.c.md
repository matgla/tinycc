# source/frontend/gen/core/suppress.c

## `gsym`

- hash: 930100f8b2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Backend-side: patches a machine-code branch chain `t` to the current `ind` and clears CODE_OFF; does nothing for t <= 0.

**Needs.**
1. `t` is a machine-code chain (not an IR index), so 0 can never be a real chain head.
2. Only reached with `ind` meaning the current emission position.

**Checked by.**
1. `t > 0` at line 31; the only callers are in arm-thumb-emit.c (internal branch around a setif), where the chain is a code offset after a prologue.
2. Callers in the backend only.

**Tried.**  Nothing with NOTHING; the frontend uses gjmp_acs/IR backpatch, not this.

**Open.**  Nothing.

## `gind`

- hash: a3bf954f2e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of the next IR instruction as a label, clears CODE_OFF, starts a tcov block if debugging.

**Needs.**
1. The returned label is later marked a jump target by whoever jumps back to it.
2. A TEMP live on the vstack must not be coalesced into the instruction before the label (basic_block_start).

**Checked by.**
1. gjmp_addr_acs lines 80-83 (marks is_jump_target at the backedge).
2. NOTHING in gind itself (does not set basic_block_start or next_insn_is_jump_target).

**Tried.**  2: p1.c, a loop head inside a statement expression with a live temp (`*p + ({ do ... while })`, `for(;;)`): same at all levels. The first loop instruction is not an ASSIGN from the temp, so the coalesce needs a shape I did not find.

**Open.**  Whether any loop head can start with an ASSIGN of a live TEMP; not found.

## `gjmp_acs`

- hash: cd0e83fdeb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Emits an IR JUMP whose imm32 is the previous chain head `t` (forward chain), returns the new index as chain head, and sets CODE_OFF.

**Needs.**
1. `t` is -1 or a valid earlier jump index in the chain.
2. The chain is later backpatched (tcc_ir_backpatch marks the target as jump target).
3. When nocode_wanted is already on, the jump emitted is harmless.

**Checked by.**
1. Callers use -1 as the sentinel (block.c: `a = b = -1`); tcc_ir_backpatch stops at non-jump or t<0.
2. ir/gen/jump.c: tcc_ir_backpatch sets is_jump_target / next_insn_is_jump_target.
3. tcc_ir_put under nocode_wanted (put.c) handled by the caller.

**Tried.**  Not attacked beyond p1.c (which ran all 8 lines at every level, same). Chain head 0 (jump as first instruction) is handled in backpatch (`t >= 0`).

**Open.**  Chain value 0 vs `t > 0` tests in frontend callers was not audited.

## `gjmp_addr_acs`

- hash: b8458c0bb3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Emits a backward IR JUMP to instruction `a` and marks `a` as a jump target (or the pending flag when `a` is the next slot).

**Needs.**
1. `a` is a valid IR index or the next slot.
2. The target is flagged is_jump_target before optimization passes run.
3. Does not need CODE_OFF (the caller handles reachability).

**Checked by.**
1. Range test lines 80-83; a < 0 is silently left unmarked.
2. Lines 80-83.
3. NOTHING (no CODE_OFF after a backward jump, as in tcc gjmp_addr); callers set it where needed.

**Tried.**  3: loops in p1.c (do-while, for(;;)): same at all levels; lines 82-83 not reached.

**Open.**  `a == next_instruction_index` after the put means a jump to the following instruction; reachable path not found.

## `fe_check_on`

- hash: 9c38def7ef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether a frontend warning may be reported here: option on (or a diag pragma), not in inline expansion, not -w, not in `#if`, not in a system header.

**Needs.**  none beyond the types; a wrong "no" only drops a warning, outside the IR miscompile classes.

**Checked by.**  Lines 100-107.

**Tried.**  Not attacked (diagnostic filter, no code effect).

**Open.**  Nothing.

## `fe_checks_wanted`

- hash: 844f42033b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether any frontend check is on that needs a check-only reparse of uncompiled inline bodies.

**Needs.**  none beyond the types; the list of checks must match those fe_check_on is asked for (a missing one loses a warning only).

**Checked by.**  Lines 115-120.

**Tried.**  Not attacked.

**Open.**  Whether every warn_ option passed to fe_check_on is in the list (not compared).
