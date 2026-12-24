# source/ir/op_props.h

## `ir_op_has`

- hash: 8e141cfc45
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial table lookup: returns 1 when `ir_op_props[op]` has any bit of `mask` set.

**Needs.**  None beyond the types (caller supplies `0 <= op < TCCIR_OP_COUNT`).

**Checked by.**  `op_props.h`: 80-83.

**Tried.**  Ran 2/2 lines in all 36 `same`-judged programs.

**Open.**  Nothing.

## `ir_opset_has`

- hash: 9ccbd19b19
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial bitset lookup: returns 1 when bit `op` is set in `IROpSet s`.

**Needs.**  None beyond the types (caller supplies valid `op` within `IROpSet` width).

**Checked by.**  `op_props.h`: 98-101.

**Tried.**  Ran 2/2 lines in all 36 `same`-judged programs.

**Open.**  Nothing.
