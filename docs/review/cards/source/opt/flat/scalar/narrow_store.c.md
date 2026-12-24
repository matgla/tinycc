# source/opt/flat/scalar/narrow_store.c

## `narrow_store_int_width`

- hash: 3dbf0105cb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps INT8/INT16/INT32 btype to 1/2/4 bytes, anything else to 0.

**Needs.**  none beyond the types

**Checked by.**  Trivial lookup; 0 for INT64/FP only makes the caller's guard false (safe).

**Tried.**  none.

**Open.**  nothing.

## `narrow_store_value_btype`

- hash: 9adec9a4a0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rewrites a STORE through an lval dest of INT8/INT16 so src1's btype becomes the dest's btype when src1 is a wider INT16/INT32 value.

**Needs.**  1. dest is an lval with INT8/INT16 btype.
2. src1 is a strictly wider integer (INT16/INT32), never INT64/FP (width 0).
3. Reading src1 with the narrow btype yields its low bytes (little-endian for lval memory operands, truncation for vregs/immediates).
4. If src1 is a memory lval, narrowing must not change a volatile access width.

**Checked by.**  1. lines 43-44. 2. line 45 (width 0 fails). 3. NOTHING (little-endian target, so low bytes coincide). 4. NOTHING.

**Tried.**  3,4: programs a.c and b.c (narrowing stores of int/unsigned/volatile values into char/short through pointers) judged 'same', but lines 46-47 never ran: the front end inserts a cast first, so the rewrite never fired.

**Open.**  Whether any IR shape reaches the rewrite with a volatile memory-lval src1 (volatile width change); not demonstrated. Signedness of an immediate src1 after retyping not examined.

## `tcc_ir_opt_narrow_store_value_btype`

- hash: eee51c8fc7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the narrow-store generator over the function's IR and returns the change count (0 when ir is NULL).

**Needs.**  none beyond the types

**Checked by.**  Trivial driver; line 58 handles NULL; the caller (regalloc.c) only runs it at optimize > 0.

**Tried.**  none.

**Open.**  nothing.
