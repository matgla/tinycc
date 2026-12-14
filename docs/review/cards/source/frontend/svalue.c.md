# source/frontend/svalue.c

## `svalue_init`

- hash: ac1c57d53f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Resets an SValue to a clean constant-less state: both physical registers NONE, vr=-1, r=0, type empty, c.i=0, sym=NULL, all flag bits (underaligned, volatile_access, sso_reversed, packed_addr, spilled) cleared.

**Needs.**
1. every field of SValue is in a defined state afterwards (nothing stale from an uninitialised struct)
2. flag bits inside `r` (union_member, nonconst, mustbound...) are zero: r=0 covers them
3. the unions (jtrue/jfalse vs c, cmp_op/cmp_r vs sym) read as zero

**Checked by.**
1. lines 25-38 set every named member; the anonymous bitfield bytes are all covered (pr0/underaligned/volatile in byte 0, pr1/spilled/sso/packed in byte 1)
2. line 33 (r = 0 clears the whole short)
3. line 37 clears only c.i (8 bytes) and line 38 the sym pointer: the upper bytes of c beyond 8 (long double on a 16-byte-LDOUBLE host, complex-double imag part) are NOT cleared: NOTHING for those bytes, but no caller of this function reads them without writing c first

**Tried.**  Read svalue.h layout; callers in function.c set type/r/c.i explicitly. No program: CValue wider than 8 bytes is only read after being written (complex/long double constants set both halves). Verification (Opus): s1.c (calls with int, long long and six arguments) ran 16 of 16 lines, judged same.

**Open.**  Whether LDOUBLE_SIZE>8 on the ARM target leaves jfalse/upper c uninitialised for some caller that copies SValue wholesale and compares with memcmp; not looked for.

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
