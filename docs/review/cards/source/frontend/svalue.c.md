# source/frontend/svalue.c

## `svalue_init`

- hash: 7c9f9c3104
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  (trivial) Initializes all `SValue` fields to clean defaults (`pr0_reg`/`pr1_reg = PREG_REG_NONE`, `vr = -1`, flags/type/value/sym zeroed).
**Needs.**  none beyond the types (`sv != NULL`).
**Checked by.**  callers pass valid `&local` / `SValue *`.
**Open.**  none.

## `svalue_const_i64`

- hash: f7d192d4dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a VT_CONST SValue (no sym, vr=-1, empty type) whose c.i is the 64-bit pattern of v.

**Needs.**
1. the SValue is otherwise clean (svalue_init)
2. c.i holds exactly v's bits (signed to unsigned conversion is modular, defined)

**Checked by.**
1. line 44
2. line 46

**Tried.**  nothing needed. Verification (Opus): s1.c ran 5 of 5 lines, judged same.

**Open.**  type.t=0 (not VT_INT): consumers must not rely on the type of such an operand; IR consumers of these param/call operands read c.i only.

## `svalue_call_id`

- hash: a7d5356daa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the const SValue encoding (call_id, param index 0) for FUNCPARAMVAL.

**Needs.**
1. call_id fits in 16 bits (upper half of the 32-bit word)
2. decoders read the value as uint32 (c.i is sign-extended from int32 when call_id>=0x8000)

**Checked by.**
1. NOTHING in this function: higher bits are silently dropped by the shift; practically unreachable (65536 calls in one function with live ids; next_call_id++ in the caller)
2. TCCIR_DECODE_* cast through uint32_t (tccir.h:332-333), so the sign extension is harmless

**Tried.**  Not run: a function with >65535 calls would need a huge program; the check would belong in the allocator of call ids, not here. Verification (Opus): not reachable: no caller in the tree; its only user is the inline wrapper tcc_ir_svalue_call_id (source/include/tcc.h:3192), which nothing calls (dead code).

**Open.**  nothing.

## `svalue_call_id_argc`

- hash: 672910a1ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the const SValue encoding (call_id, argc) for FUNCCALLVOID/FUNCCALLVAL.

**Needs.**
1. call_id and argc each fit in 16 bits
2. decoders mask through uint32 as above

**Checked by.**
1. NOTHING: argc is masked with 0xFFFF silently (a call with >=65536 arguments would wrap); the call_id likewise
2. tccir.h:339-341 / TCCIR_DECODE_CALL_ARGC

**Tried.**  Not run: a 65536-argument call is impractical within the 40-program judge budget and no check exists upstream either. Verification (Opus): s1.c ran 2 of 2 lines, judged same.

**Open.**  Same as svalue_call_id.
