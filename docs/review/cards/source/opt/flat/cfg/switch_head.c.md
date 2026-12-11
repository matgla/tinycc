# source/opt/flat/cfg/switch_head.c

## `tcc_ir_opt_switch_head`

- hash: 078a310634
- status: draft
- report: switch-head-leaves-frame-scopes.md, switch-head-moves-asm-goto-label.md
- by: Claude Opus 5.5, 2026-12-02
- kind: rewrites

**Says.** The compares (or the table) of a `switch` may stand in front of its case bodies: every path runs the same instructions in the
same order as with the dispatch behind them.

With `sh_shape_ok`, `sh_map`, `sh_uncond` and `sh_target`, which only this function uses. b is the jump to the dispatch, [d, e) the dispatch.

**Needs.**

1. The triple still describes a switch: the instruction at b jumps to d, and [d, e) is that dispatch.
2. Nothing falls from the bodies into the dispatch.
3. What fell out of the dispatch to e still gets to e, and the last body still gets there.
4. Every JUMP and JUMPIF into [b, e) reaches the same instruction as before.
5. Every switch table does too, default included.
6. `goto *p`: a label whose address is taken stays in front of its instruction.
7. `asm goto`: the label it names stays in front of its instruction, also when that is the jump at b.
8. Nothing else enters at b: the jump there goes away, and its place is taken by the dispatch.
9. A block's or an inlined body's frame scope, which is a pair of instruction indices, still covers its code.
10. Moving an inner switch leaves the outer triple true, and one move leaves the next triple true.
11. Passes that ran before have not made a triple true for other code.
12. `is_jump_target` is set on every instruction a jump, table or `asm goto` reaches.
13. Which instance, width, sign, volatile, traps: n/a, no operand but a jump target changes and nothing runs more or less often.

**Checked by.**

1. 87-91 for b and d. e is as the frontend recorded it (`frontend/gen/stmt/block.c:1335`), see 11.
2. 92-96: the last real instruction before d must be one of `sh_uncond`.
3. 142-145 and 169-175: a JUMP to e is put behind the dispatch when it can fall through. The bodies now end at e - 1, and the
   instruction before d was unconditional.
4. 147-156 with `sh_map`. A jump to d goes to b.
5. 157-163.
6. 126 (`func_has_label_addr`) and 108 (IJUMP): refused.
7. NOTHING. 165-166 maps the fallback index only; `frame.c: label_resolve` goes by the anchor's `orig_index`, and the anchor may be
   the jump at b.
8. 105 (JUMP, JUMPIF) and 117 (tables). Labels: NOTHING, as 7.
9. NOTHING. `loop_relayout.c:120` calls `tcc_ir_frame_scope_widen` for the same kind of permutation; this function has no such call.
10. `block.c:1333-1335` records a switch when it closes, so inner ones come first, and an inner [b, e) lies inside the outer (b, d). A
    second record for a switch already moved fails at 90.
11. `function_pipeline.c:435`: only `tcc_ir_opt_tail_recursion` runs before, and it does not update the triples. It need not: the move is right for
    **any** b < d < e that passes `sh_shape_ok`, a switch or not. b jumps to d (90), nothing falls into d (95), nothing from outside enters
    (d, e) (103, 117), nothing else enters b (105, 117), and what falls out of [d, e) gets a jump to e (169). 7 and 9 are the exceptions,
    with a true triple too. So 1 asks no more of e than that it lies behind d and in the function (87).
12. The flags inside [b + 1, e) travel with their instructions (181-184). At b: 188-194, which look at jumps only. A table that reaches b
    is refused at 117 before the move, and one that reached d after it is not looked for. `asm goto`: NOTHING, part of 7's report.

**Tried.** (`TCC_SH_TRACE=1` prints each switch that is moved.)

- 9, a stale start: harmless. The bodies only move up, so a stale start is too low, and `frame.c:2717`, the only reader in the layout, then keeps the
  object longer. The end is the bug, in two places (2684 and 2717).
- 9 with a short block, with the arrays next to each other, with an inlined callee: right, the stale end missed the gap between the two
  first uses, or fell before the first one, which `frame.c:2685` catches. The report has the shapes that fail.
- 8: a non-local goto from a nested function to a label directly in front of the switch: right, the switch was not moved
  (the resume point's JUMPIF has b as its target: 105). To labels
  inside a case and behind the switch: right, and the switch was moved.
- 11: a tail call behind the switch: `tail_recursion` and `switch_head` both changed the function; right. Tail calls in the cases of nested
  switches, or an early return in front of the switch: right, `tail_recursion` ran and the stale triple was refused.
- Duff's device, a `long long` switch with a case range: right, moved. A switch in a switch in a loop with `continue`, `return` and a `goto`
  into a case: right, one of the two was moved.
- The IR interpreter does not read the scopes after this pass: `irexec.c: tcc_ir_exec_begin` copies them when optimisation starts, and
  `xv_enter_blocks` runs only on the frontend's IR. What it reports of the open bug: `docs/bugs/switch-head-leaves-frame-scopes.md`.

**Open.**

- Tables indexed by instruction: the fields of `TCCIRState` were searched by comment, not all read. `self_exp` is dropped before the next pass
  (`function_pipeline.c:437`), the yasc checks run before (`backend/generators/function.c:1328`).

## `sh_uncond`

- hash: 067ca0be2a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 for ops after which control never reaches the next instruction (jump, ijump, switch table, returns, trap, longjmps, builtin return), else 0.

**Needs.**  none beyond the types. A 'no' is safe in both callers (shape rejected / an extra JUMP to E is kept); a 'yes' needs the op never to fall through: SWITCH_TABLE carries its default_target, so it does.

**Checked by.**  none

**Tried.**  Programs a1-a3 (nested/ranged/table switches) ran it: same.

**Open.**  nothing

## `sh_target`

- hash: 9f478f02d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the destination index immediate of instruction i.

**Needs.**  none beyond the types; callers only use it on JUMP/JUMPIF.

**Checked by.**  none

**Tried.**  nothing needed

**Open.**  nothing

## `sh_map`

- hash: c0bd814f6b
- status: draft
- report: switch-head-leaves-frame-scopes.md, switch-head-moves-asm-goto-label.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Maps an old instruction index to its new one when [d,e) moves before [b,d): outside unchanged, dispatch to b+(x-d), b to b, bodies shifted by e-d.

**Needs.**  1. Every referencing index is mapped (jumps, tables, label fallbacks) and only those.
2. x==b means 'enter the switch' and nothing else enters at b.
3. Indices in (d,e) never come from outside.

**Checked by.**  1. switch_head.c: tcc_ir_opt_switch_head maps JUMP/JUMPIF, switch tables and label_pos; frame scopes and asm goto labels are NOT mapped (open reports).
2. sh_shape_ok:105 rejects any other jump to b; tables line 117.
3. sh_shape_ok:103, 117.

**Tried.**  a1-a3: goto into a case body from outside, nested switches, continue/return in bodies, ranges, table switch: same.

**Open.**  Scopes and asm-goto: open reports only.

## `sh_shape_ok`

- hash: 59fc453f29
- status: draft
- report: switch-head-leaves-frame-scopes.md, switch-head-moves-asm-goto-label.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if the recorded (b,d,e) still is JUMP->d; bodies ending unconditional; dispatch, with no branch or table entry from outside into the dispatch past its first instruction and no jump to b other than the one at b.

**Needs.**  1. Indices in range, op at b is JUMP to d.
2. Last non-NOP before d is unconditional.
3. No outside JUMP/JUMPIF into (d,e), none to b.
4. No IJUMP anywhere.
5. No switch table entry at b or in (d,e).
6. No asm goto label anchored at b; frame scopes inside the region.

**Checked by.**  1. lines 87-91.
2. lines 92-96.
3. lines 100-106.
4. line 108-109 (and func_has_label_addr in the caller).
5. lines 111-120.
6. NOTHING

**Tried.**  a1-a3 with gotos into bodies, nested switches: same. 6 is covered by open reports.

**Open.**  Whether outer records stay valid after an inner move was reasoned (inner region lies inside outer [B,D)), not tested more.
