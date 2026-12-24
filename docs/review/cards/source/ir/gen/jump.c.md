# source/ir/gen/jump.c

## `tcc_ir_backpatch`

- hash: 761af8ec25
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** Writes `target_address` into every JUMP/JUMPIF on the chain headed at `t` (each old dest is the next link) and marks the target as a jump target.

**Needs.**
1. `t` is -1 or the head of a chain whose links are all still-unresolved JUMP/JUMPIF.
2. A link whose next equals `target_address` really is the chain end. False when an earlier chain member sits at the target.
3. The walk terminates (no cycle in the chain).
4. A `t` that is not a pending chain (a case label position handed back by test_gen) is not walked.
5. The dest operand is the pool slot at `operand_base`.
6. The target, existing or next to be emitted, is marked `is_jump_target`.

**Checked by.**
1. Opcode only, line 26. "Still unresolved": NOTHING.
2. NOTHING. Line 49 assumes it.
3. Line 49, only for cycles through `target_address`; otherwise NOTHING.
4. NOTHING here. switch.c: gcase relies on `GE` always emitting a JUMPIF whose old dest is `p->ind`, so that line 49 stops there.
5. tccir.h: tcc_ir_op_get_dest, and line 36 uses the same slot.
6. Lines 43-46. A target beyond the next index is not marked.

**Tried.**
- 1, 3: out/chains.c (do/while/for with `&&`, `||`, ternary, break, continue, goto): same.
- 2: out/contfirst.c: the IR has `JMP to -1` at the loop head (`for (;;) { continue; l: if (c) continue; ... }`, the first `continue` is left unpatched). Judge says same, as the program never enters that jump.
- 4: out/constrange.c, out/constrange2.c (constant switch value with a range case; the value is copied to a temp, so no folding): same.
- 4: out/unsrange.c (`case 0 ... 5` on unsigned), out/llrange.c (64-bit ranges), out/jumpcase.c (range label sitting on break/continue/goto): same.

**Open.**
- Condition 2 is false in out/contfirst.c. Entering that `continue` should loop forever; with dest -1 it presumably leaves the function (codegen for -1 not checked, not run). The only effect found is on a program that must hang, which the judge cannot call a hit, so no bug report was filed. No chain member at the target that is not a self-loop was found.
- Line 28 (non-jump on the chain) never ran.
- tcc_ir_backpatch_first walks the same chains without the opcode or target test; not reviewed.

## `tcc_ir_backpatch_to_here`

- hash: 670c94a7ea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Patches the whole jump chain `t` to the next IR slot, and (if the chain is non-empty) marks a basic-block start and clears CODE_OFF_BIT.

**Needs.**
1. `t` heads a chain of JUMP/JUMPIF ending in -1 (the patching in `tcc_ir_backpatch` stops at the first non-jump).
2. The next slot is flagged as a jump target (`next_insn_is_jump_target`) so passes do not merge across it.
3. Clearing CODE_OFF_BIT is right only if the chain was reachable code (same contract as `gsym`).

**Checked by.**
1. jump.c:26 (`tcc_ir_backpatch` op check) and :49 (range/sentinel check).
2. jump.c:46 (`tcc_ir_backpatch`) and :69 (`basic_block_start`).
3. NOTHING beyond `t >= 0` (line 67): a chain can only be non-empty if IR was emitted, so the code was live.

**Tried.**  3: a program with nested &&/||, ternaries, a dead `if (0)` ternary, and a switch after a ternary inside a while loop. Verdict "same", 6 of 7 lines ran (58 is the NULL guard). Other hidden entries (computed goto, asm goto) are covered by the open reports for the passes, not by this function.

**Open.**  The line-76 clearing was not tried in a case where `t >= 0` but the code is dead through an outer `if (0)` that still emitted IR. The hidden-entry class is not guarded here: `is_jump_target` covers only counted jumps.

## `tcc_ir_backpatch_first`

- hash: c230e97b63
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Walks chain `t` to its last element and sets that element's target to `target_address`, which links the chain onto another chain.

**Needs.**
1. `t` is an unpatched chain whose end holds -1 or an out-of-range value.
2. Every element on the walk is a JUMP/JUMPIF, so reading `dest.u.imm32` gives the next link.
3. The chain has no cycle, so the loop terminates.
4. `target_address` is the head of another chain, not a label, so no `is_jump_target` flag is needed.

**Checked by.**
1. Callers: vstack.c `gvtst_set` via `tcc_ir_gjmp_append`, codegen.c `test_gen` and decl.c (setjmp forward chain). Each passes chains that were just created.
2. NOTHING: unlike `tcc_ir_backpatch` (line 26), there is no op check.
3. jump.c:90 stops on a link that is negative or >= next_instruction_index, but nothing stops a cycle.
4. Callers: the target is always a just-emitted jump.

**Tried.**  The program in `out/a.c` ran 6 of 8 lines. The missing lines are the `t < 0` return (line 84) and the out-of-range break (line 92). I did not build a program that gets a patched or non-jump link into a chain given to this function.

**Open.**  2 and 3 depend on the callers never passing a chain that was already patched backward to an in-range target. That was not proved for the decl.c setjmp path.

## `tcc_ir_gjmp_append`

- hash: cd05ee1b85
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  If chain `n` is valid, links its end to `t` and returns `n` as the merged head; otherwise returns `t`.

**Needs.**
1. `n` is -1 (empty) or a valid unpatched chain head.
2. `t` is a valid chain head or -1.
3. An invalid `n` (>= next_instruction_index) is never a real chain, because it would be silently dropped.

**Checked by.**
1. jump.c:99 (range test).
2. Callers: vstack.c `gvtst_set` passes the new jump just emitted.
3. NOTHING: n >= next_instruction_index returns `t` and drops `n`. No caller is known to produce this.

**Tried.**  3: `out/a.c`, all 5 lines ran, verdict "same".

**Open.**  Whether a stale `n` can arise after IR compaction during parsing.
