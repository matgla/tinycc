# source/ir/type.c

## `tcc_ir_type_is_float`

- hash: 575a78873d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  True for float, double, long double, qfloat base types (also when VT_COMPLEX is set).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types (trivial)

**Tried.**  Ran in sw1.c and cx1.c (judge: same).

**Open.**  nothing

## `tcc_ir_type_is_double`

- hash: 1e6c5eb4e0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  True for double and long double base types.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types (trivial)

**Tried.**  Ran in cx1.c (same).

**Open.**  nothing; complex double also answers true, as the 8-byte test in is_64bit does for its own meaning.

## `tcc_ir_type_is_64bit`

- hash: 6ddf2cad14
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  True for double, long double, long long; for VT_COMPLEX types true for float/double/ldouble bases (comment says complex float is 8 bytes).

**Needs.**  1. A caller treats a true answer as 'occupies a register pair or more'.
2. For complex types the answer matches the real size.

**Checked by.**  1. put.c callers copy the type to dest only. 2. NOTHING (complex long long is not a GNU complex type here; complex double is 16 bytes yet answers the same as 8-byte).

**Tried.**  Complex float/double arithmetic with long long shifts (cx1.c): same at all levels; line 40 ran at -O0 (4 of 5 lines).

**Open.**  Complex double is 16 bytes, not 64 bits; no caller found that depends on the difference.

## `tcc_ir_type_op_needs_fpu`

- hash: 472c3d3c80
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  True when the op's property mask carries IROP_A_FP.

**Needs.**  1. ir_op_props has an entry for op (op < TCCIR_OP_COUNT).

**Checked by.**  1. NOTHING in the function; callers pass real ops (put.c).

**Tried.**  Ran in every program (same).

**Open.**  Table correctness for each op not reviewed.

## `tcc_ir_operand_needs_dereference`

- hash: d4cf779614
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  True if the SValue holds an lvalue whose address, not value, is in the register/slot; false for LLOCAL/CMP/JMP/JMPI and register params.

**Needs.**  1. VT_LLOCAL (spilled lvalue) never reaches a caller that needs its deref answer.
2. A param with VT_PARAM and no VT_LOCAL holds a value.

**Checked by.**  1. Only caller is switch lowering (block.c:1274), where vtop is a value of full width; LLOCAL is not seen there. 2. line 161.

**Tried.**  sw1.c: switch on param, *p, volatile *v, global, comparison, a++, --a+*p, with bodies modifying the variable: same at all levels (9 of 11 lines ran; 152, 156 not).

**Open.**  VT_LLOCAL/VT_CMP switch values not forced; no new caller to check.
