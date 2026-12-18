# source/backend/arch/arm/thumb/arm-thumb-callsite.c

## `thumb_build_call_layout_from_ir`

- hash: 790bc51b77
- status: draft
- report: abi-argument-alignment-256-truncated-to-zero.md, complex-narrow-int-argument-size-differs-caller-callee.md, va-arg-struct-alignment-differs-from-caller.md, hardfloat-indirect-variadic-call-uses-vfp.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.** Collects the FUNCPARAMVAL operands of one call_id and builds each argument's ABI class and register/stack location.

**Needs.**
1. argc equals the number of arguments of this call.
2. The nearest FUNCPARAMVAL backwards with this call_id and index belongs to this call (ids unique, params precede the call).
3. Each param's src1 carries the btype/complex flag of the argument's declared type (no pass rewrites it to an int/float twin).
4. Struct size is the type's size.
5. Struct alignment is what the callee (named or va_arg) assumes.
6. Alignment and size fit the descriptor fields.
7. Complex element size matches the callee's.
8. HFA classification matches the callee's.
9. layout->hard_float / is_variadic match the callee's real type.
10. Every index 0..argc-1 is found; call_id and index fit 16 bits.

**Checked by.**
1. arm-thumb-call.c: tcc_gen_machine_func_call_mop (TCCIR_DECODE_CALL_ARGC of the call)
2. 207-211 (id and first-found); uniqueness and ordering: NOTHING
3. NOTHING
4. 236
5. 244-245 for named params (matches ir/gen/params.c:207-208); va_arg does not (report)
6. NOTHING (open report)
7. 251-255; narrow integer complex wrong (open report)
8. 277-287; callee side not compared line by line
9. thumb_call_layout_abi_flags (direct calls only; indirect: report)
10. 302-306 for presence; 16-bit limits: NOTHING

**Tried.**
- 2: out/k.c, calls in unrolled/inlined loops with conditional arguments: same.
- 3: out/d.c, out/j.c, hard float, union/memcpy punned float and double arguments: same.
- 5: out/a.c (o0, led to the report), out/f.c, out/i.c o0; out/g.c named parameter same.
- 7: out/b.c, complex float/double/int/long long named and variadic: same.
- 9: out/c.c indirect variadic same by luck (value still in r2:r3); out/h.c o0.

**Open.** Legacy argc_hint < 0 path (143-164) and the argc <= 0 path never ran. More than 65535 calls or arguments not tried. HFA structs not attacked. Condition 3 weakly attacked (two programs).

## `TCC_SMALL_SEQUENCE_DEFINE`

- hash: 3592fe4dec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Macro instantiating inline-first sequence types (ThumbAbiArgSequence of TCCAbiArgDesc, ThumbFoundSequence of uint8_t) with THUMB_CALL_INLINE_ARGS inline slots; the card's code is thumb_free_call_sites which frees every call site's argument list and the table.

**Needs.**  none beyond the types

**Tried.**  out/c1.c (Opus verification): same; the judge cannot count lines of the macro name, but thumb_free_call_sites runs at the end of every function (arm-thumb-frame.c:1027/1036, arm-thumb-gen.c:3547), so c1.c ran it.

**Open.**  Not read: the macro body (memory/small_sequence.h not found at the guessed path). thumb_free_call_sites assumed called once per function by codegen; not checked.

## `thumb_ensure_call_site_capacity`

- hash: b28f365c0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Grows call_sites_by_id (doubling from 16) so call_id is a valid index, zeroing the new tail.

**Needs.**  1. call_id >= 0
2. new_size is computed without int overflow
3. entries beyond the old size are zeroed
4. pointers into the old table are not used after a grow

**Checked by.**  1. line 40.
2. lines 46-53: loop stops at INT_MAX>>1 and the result is re-tested against call_id (line 53).
3. memset lines 57-58 from old size.
4. NOTHING here; callers: arm-thumb-call.c: the FUNCPARAMVAL handler (5913) takes the pointer and uses it locally.

**Tried.**  4: read the caller around 5913 only; it uses call_site within one handler with no second get_or_create in between. No program run. out/c1.c (Opus verification, >16 call sites in one function so the table grows): same, 13 of 15 lines ran (not 41, 49).

**Open.**  Whether any caller keeps a ThumbGenCallSite* across a later get_or_create (a realloc would dangle it).

## `thumb_get_or_create_call_site`

- hash: b782454eff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the table entry for call_id after growing the table and stamping call_id, or NULL for a negative id or on failure.

**Needs.**  1. call_id >= 0
2. the table covers call_id
3. an existing entry is not reset (its argument list survives)

**Checked by.**  1. line 67.
2. line 71.
3. line 75 only writes call_id; the entry is not cleared.

**Tried.**  The IR assigns fresh call_ids per function; reuse of a call_id across functions relies on thumb_free_call_sites running between functions. Not run. out/c1.c (Opus verification): same, 7 of 9 lines ran.

**Open.**  Where thumb_free_call_sites is called (per function?) and whether stale entries of a previous function are visible.

## `thumb_get_call_site_for_id`

- hash: 5d3781ecda
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Bounds-checked lookup of an existing call site, NULL when out of range.

**Needs.**  none beyond the types

**Tried.**  out/c1.c (Opus verification): same, 3 of 4 lines ran.

**Open.**  nothing

## `thumb_callee_sym_is_aeabi`

- hash: 7d5e881646
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if `sym` names a runtime helper using the base (soft-float) PCS (`__aeabi_*` or the six 16-bit float conversion helpers) even under `-mfloat-abi=hard`, and 0 otherwise.

**Needs.**
1. Every base-PCS runtime helper called through `thumb_build_call_layout_from_ir` / `handle_return_value_mop` under `-mfloat-abi=hard` is matched.
2. `sym == NULL` (indirect calls) and non-helper user functions return 0.
3. Argument layout and return-value handling query the same predicate.

**Checked by.**
1. `arm-thumb-callsite.c:94-95, 101-105` (matches `__aeabi_*` and all 6 `_Float16`/`__bf16` helpers emitted by `cast.c`).
2. `arm-thumb-callsite.c:96-100, 106`.
3. `arm-thumb-callsite.c:118` (`thumb_call_layout_abi_flags`) and `arm-thumb-call.c:2238` (`mach_callee_is_aeabi`).

**Tried.**  `out/aeabi_fp16_bf16.c` (`same` under `// float-abi: hard`, 10/12 lines ran; lines 97 and 106 covered across other tests).

**Open.**  Only checks `sym->v` (not `asm_label` if a user function were given an `__asm__("__aeabi_...")` alias).

## `thumb_call_layout_abi_flags`

- hash: 6fd0d13d3c
- status: draft
- report: hardfloat-indirect-variadic-call-uses-vfp.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets hard_float (hard-float ABI and callee not an __aeabi_ helper) and is_variadic (callee type is FUNC_ELLIPSIS) on the call layout.

**Needs.**  1. hard_float only when the target is hard-float
2. is_variadic is true for every variadic callee, direct or indirect
3. the call emitter and the frame pre-pass agree (same function used)
4. a variadic call's fixed-argument part is still passed as for a prototype

**Checked by.**  1. line 107 tcc_state->float_abi.
2. line 108 covers only a sym with a function type; indirect calls (sym NULL) are not covered: NOTHING (open report).
3. both reach here through tcc_gen_machine_call_layout_abi_flags.
4. NOTHING here; the ABI assigner's concern.

**Tried.**  2: known report hardfloat-indirect-variadic-call-uses-vfp.md; not reproduced as instructed. 4: not examined. out/c1.c (Opus verification, direct, indirect and variadic calls, soft-float): same, 4 of 4 lines ran.

**Open.**  Whether sym->type.ref is the function type for a call through a function-pointer variable symbol (is_variadic then true via the pointer's ref) versus a pointer in a struct member (sym NULL).

## `tcc_gen_machine_call_layout_abi_flags`

- hash: 4c58ff679d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper forwarding to thumb_call_layout_abi_flags.

**Needs.**  none beyond the types

**Tried.**  out/c1.c (Opus verification): same, 3 of 3 lines ran.

**Open.**  nothing

## `tcc_gen_machine_call_layout_from_ir`

- hash: 2247da4755
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper forwarding to thumb_build_call_layout_from_ir without output sequences.

**Needs.**  none beyond the types

**Tried.**  out/c1.c (Opus verification): same, 2 of 2 lines ran.

**Open.**  The callee thumb_build_call_layout_from_ir is outside this group; its leak of args_owner/found_owner on the cleanup_error path was seen but not investigated.
