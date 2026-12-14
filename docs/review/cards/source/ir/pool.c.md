# source/ir/pool.c

## `tcc_ir_pool_capacity_for`

- hash: 390f3047ea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Returns the pool capacity, grown by a quarter plus 256 until it covers `needed`, capped at TCC_IR_POOL_MAX_SLOTS; errors past the cap.

**Needs.**
1. needed <= MAX (else error)
2. result >= needed
3. cap >= 0, no int overflow in `cap += cap/4+256`

**Checked by.**
1. line 24-25.
2. line 26-28: loop reaches needed, and the cap is >= needed because of 1.
3. cap starts non-negative at every caller; the loop stops at needed <= MAX (0x40000000), and cap+cap/4+256 stays below 2^31 from a value < MAX... a value just under MAX/1.25 cannot overflow int.

**Tried.**  big.c (3000 conditionals) grew the pool several times: same.

**Open.**  The small config (0x10000) is only compile-time; not run.

## `tcc_ir_pool_add`

- hash: f325195af5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Appends an operand to the pool, growing it, and returns its index.

**Needs.**
1. pool grown to >= count+1
2. realloc result valid
3. index fits operand_base (16 bits in small mode)

**Checked by.**
1. lines 33-37 via capacity_for.
2. line 38 (tcc_hot_realloc may itself abort).
3. capacity_for errors above MAX=0x10000, so index <= 0xFFFF.

**Tried.**  big.c ran lines 33-45 except the OOM path: same.

**Open.**  nothing

## `tcc_ir_settle`

- hash: 3b9a5c9451
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Compacts the operand pool to instruction order, dropping dead operands, and reseats the pool and instruction arrays at their real size plus slack.

**Needs.**
1. every instruction's slot count k matches the number of slots its users read (A_SLOT3 gives 4)
2. in place only when operands are ordered and non-overlapping, so each memmove goes down
3. cap >= wp
4. operand_base updated for every instruction
5. instructions sharing operand slots are copied separately

**Checked by.**
1. lines 65-67 and 82-84 use the same rule.
2. lines 71-74: base >= prev_end gives base >= wp by induction, so moves go down.
3. line 76 (capacity_for(slots+..., slots) >= slots; wp == slots).
4. line 95.
5. line 71: sharing makes base < prev_end, so in_place=0 and the copy path is used.

**Tried.**  big.c: lines 55-106 ran, except the short-pool padding path 93-94: same.

**Open.**  Padding path (93-94) was not reached; no program with a truncated pool built.

## `tcc_ir_pool_get`

- hash: 7acbf12baf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the operand at index, or a zeroed operand when out of range.

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  none. Opus verification: no caller in the tree (only the prototype, pool.h:36), so no program runs it.

**Open.**  nothing

## `tcc_ir_pool_set`

- hash: 6c28fc6545
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Stores an operand at index, ignoring an out-of-range index.

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  none. Opus verification: no caller in the tree (only the prototype, pool.h:39), so no program runs it.

**Open.**  nothing

## `tcc_ir_pool_ensure`

- hash: 408dca91ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Grows the pool so that n more operands fit.

**Needs.**
1. count+n does not overflow
2. capacity >= count+n afterwards
3. callers re-check capacity

**Checked by.**
1. n is a small constant (3 or 4) at callers.
2. lines 132-136 via capacity_for.
3. callers (disp.c, pack64.c) test capacity after.

**Tried.**  big.c ran the growth path: same.

**Open.**  nothing

## `tcc_ir_pool_jump_target_set`

- hash: cb57b33ffb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes the target into the first operand slot of the instruction at instr_idx.

**Needs.**
1. instr_idx in range
2. instruction is a jump whose slot 0 is the target imm32
3. operand_base valid

**Checked by.**
1. callers (gen/jump.c) pass chain entries.
2. callers.
3. pool invariants.

**Tried.**  out/bool.c (opus verification: `a || b < c`, `a && b < c` materialised as values, ternaries, `-(a < b)`): same, 5 of 5 lines ran.

**Open.**  nothing

## `tcc_ir_pool_jump_target_get`

- hash: 48e348f19c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads the target from the first operand slot of the instruction.

**Needs.**
1. instr_idx in range
2. instruction is a jump with target in slot 0

**Checked by.**
1-2. NOTHING needed: the function has no caller in the tree.

**Tried.**  none. Opus verification: no caller in the tree (only the prototype, pool.h:80), so no program runs it.

**Open.**  nothing

## `tcc_ir_iroperand_pool_add`

- hash: bd97b4bb53
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Alias of tcc_ir_pool_add.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  out/bool.c (if_convert SELECT rewrites): same, 2 of 2 lines ran.

**Open.**  nothing

## `tcc_ir_set_dest_jump_target`

- hash: 6f578b0cc3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Alias of tcc_ir_pool_jump_target_set.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  out/bool.c (codegen.c VT_CMP with pending jump chains, the skip/end jumps): same, 3 of 3 lines ran.

**Open.**  nothing
