# source/ir/vreg.c

## `tcc_ir_get_vreg_temp`

- hash: e29d851a2d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to tcc_ir_vreg_alloc_temp: returns a new TEMP vreg (or -1 for ir==NULL). Trivial: a one-line legacy-name forwarder, no logic of its own.

**Needs.**  none beyond the types.

**Checked by.**  Same as the callee; ir non-NULL or -1 is handled.

**Tried.**  Verifier: out/w1.c (params, an address-taken local, float/double and long long temps) and out/w2.c: `same`, ran.

**Open.**  nothing

## `tcc_ir_get_vreg_var`

- hash: b307a10c3d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to tcc_ir_vreg_alloc_var: returns a new VAR vreg (or -1 for ir==NULL). Trivial: a one-line legacy-name forwarder, no logic of its own.

**Needs.**  none beyond the types.

**Checked by.**  Same as the callee.

**Tried.**  Verifier: out/w1.c (params, an address-taken local, float/double and long long temps) and out/w2.c: `same`, ran.

**Open.**  nothing

## `tcc_ir_get_vreg_param`

- hash: 1a2d95bfef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to tcc_ir_vreg_alloc_param: returns a new PARAM vreg. Trivial: a one-line legacy-name forwarder, no logic of its own.

**Needs.**  none beyond the types.

**Checked by.**  ir non-NULL: the callee (vreg.c:157-167) has no NULL test, unlike temp/var; callers (symtab.c, params.c) pass the live ir.

**Tried.**  Verifier: out/w1.c (params, an address-taken local, float/double and long long temps) and out/w2.c: `same`, ran.

**Open.**  nothing

## `tcc_ir_get_vreg_static_chain`

- hash: c75bb7dabe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to tcc_ir_vreg_alloc_static_chain: a VAR vreg whose interval is live-in from R10 at 0. Trivial: a one-line legacy-name forwarder, no logic of its own.

**Needs.**  none beyond the types.

**Checked by.**  Same as the callee; its ir==NULL path (alloc_var gives -1, then live_interval(-1) exits) is unreachable from function.c:1082.

**Tried.**  Verifier: out/w2.c (GNU nested function reading the outer local, stated output): `same`, ran.

**Open.**  nothing

## `tcc_ir_set_addrtaken`

- hash: 026276121c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to tcc_ir_vreg_flag_addrtaken_set: marks the vreg's interval addrtaken. Trivial: a one-line legacy-name forwarder, no logic of its own.

**Needs.**  none beyond the types.

**Checked by.**  vreg valid; the callee ignores negative and type-0 vregs (vreg.c:372).

**Tried.**  Verifier: out/w1.c (params, an address-taken local, float/double and long long temps) and out/w2.c: `same`, ran.

**Open.**  nothing

## `tcc_ir_set_float_type`

- hash: 09f0ec9471
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to tcc_ir_vreg_type_set_fp: sets is_float/is_double/use_vfp. Trivial: a one-line legacy-name forwarder, no logic of its own.

**Needs.**  none beyond the types.

**Checked by.**  vreg valid; the callee ignores negative and type-0 vregs (vreg.c:392).

**Tried.**  Verifier: out/w1.c (params, an address-taken local, float/double and long long temps) and out/w2.c: `same`, ran.

**Open.**  nothing

## `tcc_ir_set_llong_type`

- hash: 33a1493551
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to tcc_ir_vreg_type_set_64bit: sets is_llong. Trivial: a one-line legacy-name forwarder, no logic of its own.

**Needs.**  none beyond the types.

**Checked by.**  vreg valid; the callee ignores negative and type-0 vregs (vreg.c:406).

**Tried.**  Verifier: out/w1.c (params, an address-taken local, float/double and long long temps) and out/w2.c: `same`, ran.

**Open.**  nothing

## `tcc_ir_set_original_offset`

- hash: f51356f127
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to tcc_ir_vreg_offset_set: sets original_offset. Trivial: a one-line legacy-name forwarder, no logic of its own.

**Needs.**  none beyond the types.

**Checked by.**  vreg valid; the callee ignores negative and type-0 vregs (vreg.c:438).

**Tried.**  Verifier: out/w1.c (params, an address-taken local, float/double and long long temps) and out/w2.c: `same`, ran.

**Open.**  nothing

## `tcc_ir_get_reg_type`

- hash: f7407ccb13
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to tcc_ir_vreg_type_get: the register class of the vreg (INT for negative/type-0). Trivial: a one-line legacy-name forwarder, no logic of its own.

**Needs.**  none beyond the types.

**Checked by.**  vreg valid; the callee returns INT for negative and type-0 vregs (vreg.c:454).

**Tried.**  No program can reach it: grep finds no caller in the tree (only the definition, vreg.c:620, and the prototype, tccir.h:1626). Dead legacy name.

**Open.**  Unreachable: no caller. Delete it, or it stays untested.

## `tcc_ir_vreg_is_valid`

- hash: 1cdf275d1c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the vreg's type is VAR/TEMP/PARAM and its position is below that array's size.

**Needs.**
1. position is in 0..mask (the mask gives it).
2. other types (incl. negative vregs, arithmetic shift) answer 0.
3. size matches the allocation (callers of grow/resize/compact/fit keep it).

**Checked by.**  1: tccir_operand.h DECODE masks. 2: vreg.c:31. 3: vreg.c: ir_vreg_intervals_resize sets *size = cap after every realloc.

**Tried.**  none: a valid-looking vreg whose array is NULL has size 0, so is_valid is 0. v1-v4.c (verifier): `same`, 12 of 12 lines.

**Open.**  The size, not next_*, is tested: a position between next_* and size is 'valid' with a default interval; callers in dce only read is_volatile, which is 0 there.

## `tcc_ir_vreg_is_ignored`

- hash: b918bbc126
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reads bit 3*position+typebit of ir->ignored_vregs; 0 for other types or a missing/short bitmap.

**Needs.**
1. bit_offset does not overflow int (position < 2^17, so < 400k).
2. index in range (checked line 67).
3. `1 << bit` with bit 31 is an int shift into the sign bit.

**Checked by.**  1: tccir_operand.h POSITION_BITS 17. 2: vreg.c:67. 3: NOTHING.

**Tried.**  3: bit 31 only reaches the sign bit of an int; the result is only tested != 0, and ssa.c states ignored_vregs is never written, so the function always returns 0 in practice. No program. v1-v4.c (verifier): `same`, 18 of 21 lines.

**Open.**  Nothing writes ignored_vregs (ssa.c:1268), so the whole function is dead in effect.

## `ir_vreg_intervals_resize`

- hash: 2132e88730
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reallocates the array to exactly cap entries, zeroes and initialises a new tail, sets *size = cap.

**Needs.**
1. cap >= 1 where the array is used (realloc of 0 may free).
2. *size was the true old size.
3. no caller keeps an interval pointer across it.

**Checked by.**  1: grow gives cap >= need >= 1; fit gives max(count+headroom,1) (vreg.c:217). 2: every writer of *size is here. 3: NOTHING in this file; callers' duty (doc comment).

**Tried.**  3: read tcc_ir_vreg_alloc_static_chain (gets the pointer after the alloc) and sra_field_op (same). Did not audit the other ~10 callers of alloc_temp/alloc_var for a pointer held across the call. v3.c (verifier: 192 statements in one function, more than 32 temps): `same`, 8 of 8 lines.

**Open.**  A caller holding IRLiveInterval* across alloc_temp/alloc_var in a pass after fit (SRA, tail recursion elimination) is the one place to look.

## `ir_vreg_intervals_grow`

- hash: f7592f375c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Grows the array to at least need entries following tcc_grow_size's steps.

**Needs.**
1. need > *size (callers test it).
2. cap computed in unsigned long fits int (cap <= 2^17+).
3. result cap >= need.

**Checked by.**  1: the callers' if. 2: check_position bounds need to 2^17+1. 3: tcc_grow_size loops while n < need.

**Tried.**  v3.c (verifier): `same`, 5 of 5 lines.

**Open.**  nothing

## `ir_vreg_check_position`

- hash: 40b9315f0f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Calls tcc_error when next exceeds the largest encodable position.

**Needs.**
1. position `next` is the one about to be encoded, so next == MASK is allowed and MASK+1 is not.

**Checked by.**  1: vreg.c:114 `next > MASK`.

**Tried.**  v1-v4.c (verifier): `same`, 3 of 4 lines (the error line needs over 2^N vregs).

**Open.**  nothing

## `tcc_ir_vreg_alloc_temp`

- hash: bbe051e241
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a new TEMP vreg, growing the interval array if needed; -1 when ir is NULL.

**Needs.**
1. position <= MASK (check_position).
2. array has a slot at next (grow when next >= size).
3. the slot holds a default interval (resize inits the new tail; compact/fit reset tails).
4. interval pointers held by the caller are invalidated.

**Checked by.**  1: vreg.c:122. 2: vreg.c:124. 3: ir_vreg_intervals_resize; compact_temps tail reset. 4: NOTHING (caller duty).

**Tried.**  4: see resize; allocation sites in infinite_self_recursion.c look the interval up after allocating. v3.c (verifier): `same`, 9 of 10 lines.

**Open.**  Slot at `next` after a compact/fit shrink: fit keeps size >= temp_count; relies on next_temporary_variable == temp_count when fit runs.

## `tcc_ir_vreg_alloc_var`

- hash: bc162020db
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a new VAR vreg, growing the array if needed; -1 when ir is NULL.

**Needs.**
1. position <= MASK.
2. slot exists and is default.
3. interval pointers invalidated.

**Checked by.**  1: vreg.c:138. 2: vreg.c:140 and resize init. 3: NOTHING (caller duty).

**Tried.**  3: as for alloc_temp. v3.c (verifier, 21 locals): `same`, 10 of 10 lines.

**Open.**  fit_intervals says no var is allocated after SSA rename, yet sra.c:1138 and infinite_self_recursion.c:654 allocate vars; grow handles it, so only stale pointers could matter. Not probed.

## `tcc_ir_vreg_interval_default`

- hash: fbd8e2083d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Resets one interval to the default (zero plus the init fields).

**Needs.**
1. iv points to a valid IRLiveInterval.
2. it equals what resize gives a new slot (same memset + init).

**Checked by.**  1: caller. 2: same two statements as vreg.c:89-90.

**Tried.**  v4.c (verifier, `// judge: tir`, the IR-file loader): `same`, 4 of 4 lines.

**Open.**  nothing

## `tcc_ir_vreg_alloc_param`

- hash: 089649b168
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a new PARAM vreg, growing the array if needed.

**Needs.**
1. ir not NULL (no check, unlike temp/var).
2. position <= MASK.
3. slot exists and is default.

**Checked by.**  1: callers pass the live ir. 2: vreg.c:159. 3: vreg.c:160 and resize init.

**Tried.**  v1-v4.c (verifier): `same`, 6 of 8 lines.

**Open.**  No NULL test, unlike its siblings; every caller dereferences ir anyway.

## `tcc_ir_vreg_alloc_static_chain`

- hash: 9626cecacf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Allocates a VAR vreg and marks its interval incoming in R10, start 0.

**Needs.**
1. interval non-NULL after the alloc (array grown, so yes).
2. start 0 is not INTERVAL_NOT_STARTED.
3. -1 returned for NULL ir is not then used: alloc_var(NULL) returns -1 and live_interval(-1) exits.

**Checked by.**  1: vreg.c:140 grows. 2: INTERVAL_NOT_STARTED differs from 0 by assumption. 3: NOTHING; ir is never NULL at the caller.

**Tried.**  3: the interval is looked up after the allocation. v2.c (verifier, GNU nested functions capturing a local, stated output): `same`, 8 of 8 lines.

**Open.**  nothing

## `ir_vreg_intervals_init`

- hash: 47639ef329
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets start, incoming regs, allocation regs and offset of count intervals to the not-allocated defaults.

**Needs.**
1. count >= 0 and the range is in the array.
2. other fields are zero from the caller's memset.

**Checked by.**  1: all callers pass a count bounded by the array. 2: callers memset first (resize, default, compact).

**Tried.**  v1-v4.c (verifier): `same`, 9 of 9 lines.

**Open.**  nothing

## `ir_vreg_intervals_fit`

- hash: 897764e1fe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Resizes the array to count+headroom when it is smaller than count or has more than headroom slack.

**Needs.**
1. count >= 0, headroom >= 0.
2. count must cover every live position, else the shrink drops live intervals.
3. the shrink does not cut below next_*.

**Checked by.**  1: callers. 2,3: NOTHING here; fit_intervals passes temp_count and next_local_variable.

**Tried.**  2,3: temp_count is the SSA rename's own count, which must be >= next_temporary_variable; not verified in ssa.c. v3.c (verifier): `same`, 4 of 4 lines.

**Open.**  Whether temp_count can be below a temp still named in IR.

## `tcc_ir_vreg_compact_temps`

- hash: be45537cc5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Moves temp intervals from old to new positions by a monotone map, resets slots past the array to the default and the tail above new_n.

**Needs.**
1. map is monotone with map[i] <= i, so in-place copy never overwrites an unread source.
2. d < new_n for kept temps.
3. slots d that no live i maps to are reset or irrelevant.
4. an i past the array gets a fresh default for d.

**Checked by.**  1: the caller's contract (ssa.c ssa_compact_temps). 2: caller. 3: tail reset line 246. 4: lines 237-241.

**Tried.**  1,2: NOTHING here; read as consistent with the doc comment. A hole slot d < new_n not mapped by anyone keeps an old interval; harmless since no vreg names it. v3.c (verifier): `same`, 17 of 17 lines.

**Open.**  Interval fields copied wholesale, including start/end from before renaming; assumed recomputed by liveness.

## `tcc_ir_vreg_compact_vars`

- hash: b7a4365150
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Moves var intervals down by a monotone map, resets the tail above new_n, sets next_local_variable = new_n.

**Needs.**
1. map monotone with map[i] <= i.
2. map has old_n entries.
3. new_n <= n, else the reset is skipped (fine).
4. map[i] < size, since iv[map[i]] is written.

**Checked by.**  1: caller (ssa_compact_vars). 2: caller. 3: line 264. 4: map[i] <= i < n <= size if monotone.

**Tried.**  1,4: NOTHING here. v3.c (verifier, dead locals): `same`, 11 of 11 lines.

**Open.**  Unlike compact_temps, vars with i >= size are not given a fresh default; they are skipped, so a mapped d keeps its old interval.

## `tcc_ir_vreg_fit_intervals`

- hash: 6d99453c9e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Resizes the temp array to temp_count plus headroom and the var array to next_local_variable plus headroom.

**Needs.**
1. temp_count >= next_temporary_variable (cycle-breaker temps come later and grow).
2. no interval pointer held (end of ssa_rename).
3. next_temporary_variable is consistent with temp_count.

**Checked by.**  1: NOTHING here; ssa.c caller. 2: doc comment. 3: NOTHING.

**Tried.**  1,3: not checked in ssa.c. v1-v4.c (verifier): `same`, 6 of 6 lines.

**Open.**  Whether next_temporary_variable is updated by the caller to temp_count.

## `tcc_ir_vreg_live_interval`

- hash: cf59a2d020
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the address of the IRLiveInterval of a VAR/TEMP/PARAM vreg, NULL if that array is not allocated; exit(1) on a negative vreg, unknown type or position >= size.

**Needs.**
1. vreg >= 0 and its type is VAR, TEMP or PARAM
2. position < size of the array of that type (or the array is NULL)
3. the returned pointer is used before the arrays are reallocated

**Checked by.**
1. lines 310-314 and 357-360 (exit)
2. lines 328, 339, 350 (exit); NULL case 326-327, 337-338, 348-349
3. NOTHING (callers must not hold it across a realloc of the arrays)

**Tried.**  3: a1.c (-O0..-Os, same); no caller found that holds a pointer across array growth; not pursued.

**Open.**  Callers that pass a vreg without tcc_ir_vreg_is_valid get exit(1) instead of a diagnostic; only a compiler abort, never wrong code.

## `tcc_ir_vreg_flag_addrtaken_set`

- hash: 38b3d72fb0
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Sets `interval->addrtaken = 1` on `vreg`'s `IRLiveInterval` when `vreg >= 0` has a non-zero vreg type and an allocated interval.

**Needs.**
1. If `vreg >= 0` and `TCCIR_DECODE_VREG_TYPE(vreg) != 0`, `ir` is non-NULL and `vreg`'s position is within `ir`'s live-interval array bounds (or that array is NULL).
2. Every construct that takes or aliases a `VAR`/`PARAM` address (`&x`, `&param.field`, nested capture, `NL_SETJMP`, inline asm `"m"`, `LEA`, `tir` load) calls `tcc_ir_vreg_flag_addrtaken_set`, and no pass clears `addrtaken` while another non-`LEA` alias remains.

**Checked by.**
1. `source/ir/vreg.c:372-375` guards `vreg < 0 || TCCIR_DECODE_VREG_TYPE(vreg) == 0` and `interval != NULL` (`tcc_ir_vreg_live_interval` exits on out-of-bounds position); `!ir` is NOT checked when `vreg >= 0`.
2. Callers in `put.c:373`, `unary.c:166`, `primary.c:283`, `nested.c:964,1185`, `decl.c:2893`, `tccasm.c:3294`, `tir.c:1881`, `ubsan.c:194`, `regalloc.c:555` set it; `body_essential.c:962` clears `iv->addrtaken = 0` after removing dead `LEA`s before an infinite loop if no `LEA` remains.

**Tried.**  `t02_struct_param_field_addr.c`, `t04_nested_nlgoto.c`, `t05_slot_reuse_empty.c` (6 of 6 lines ran), `t06_tir_roundtrip.c`, `t08_inline_asm_m.c`, `t09_complex_spill_and_ternary_addr.c`: all judged `same`.

**Open.**  `ir == NULL` is unchecked when `vreg >= 0`; `body_essential.c:962` clears `addrtaken` checking only surviving `LEA`s (not inline asm `"m"` or nested captures in a function with an infinite loop, not tested under `judge`).

## `tcc_ir_vreg_flag_addrtaken_get`

- hash: 8030b89ec2
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns `1` iff `vreg >= 0`, `TCCIR_DECODE_VREG_TYPE(vreg) != 0`, and `tcc_ir_vreg_live_interval(ir, vreg)` returns a non-NULL interval with `addrtaken` set; otherwise returns `0`.

**Needs.**
1. If `vreg >= 0` and `TCCIR_DECODE_VREG_TYPE(vreg) != 0`, `ir` is non-NULL and `vreg`'s position is within `ir`'s live-interval array bounds (or that array is NULL).
2. Agrees with `tcc_ir_vreg_flag_addrtaken_set` on the same `IRLiveInterval.addrtaken` bit, and callers do not restrict the query to `VAR` while skipping `PARAM`.

**Checked by.**
1. `source/ir/vreg.c:383-386` guards `vreg < 0 || TCCIR_DECODE_VREG_TYPE(vreg) == 0` and `interval != NULL`; `!ir` is NOT checked when `vreg >= 0`.
2. Both `tcc_ir_vreg_flag_addrtaken_set` and `tcc_ir_vreg_flag_addrtaken_get` use the identical type check and `tcc_ir_vreg_live_interval(ir, vreg)`; callers honor it except `source/opt/flat/loop/iv_analysis.c:331`, which gates on `TCCIR_VREG_TYPE_VAR` only (tracked by open report `ivsr-param-limit-addrtaken-skipped.md`).

**Tried.**  `t01_spills_mix.c`, `t02_struct_param_field_addr.c`, `t05_slot_reuse_empty.c`, `t07_spill_pool_reuse.c`, `t08_inline_asm_m.c`: all judged `same`, covering 4 of 5 lines (line 384 did not run because callers check `vreg >= 0` before calling).

**Open.**  `ir == NULL` is unchecked when `vreg >= 0`.

## `tcc_ir_vreg_type_set_fp`

- hash: 3762bdde7d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records is_float/is_double and use_vfp (from tcc_state float ABI) in the vreg's interval.

**Needs.**
1. is_float/is_double match the vreg's type
2. use_vfp reflects the ABI of the function being compiled
3. a call with is_float=0 does not clear a flag set earlier by a wider use

**Checked by.**
1. callers (put.c 306-309, regalloc_phi.c 519)
2. line 399 uses the global tcc_state
3. NOTHING (overwrites unconditionally)

**Tried.**  3: out/a1.c float and double params/temps, same at all levels.

**Open.**  A vreg reused with different types (union-like reuse) was not probed.

## `tcc_ir_vreg_type_set_64bit`

- hash: 854ceea278
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets is_llong on the vreg's interval.

**Needs.**
1. the vreg really holds a 64-bit integer
2. set before register type is queried

**Checked by.**
1. callers (put.c 311-313, regalloc_phi.c, symtab.c)
2. NOTHING in this function; caller ordering

**Tried.**  out/a1.c with long long params and locals: same.

**Open.**  nothing

## `tcc_ir_vreg_type_set_complex`

- hash: 4fd2915cf6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets is_complex on the vreg's interval.

**Needs.**
1. the vreg holds a complex value
2. is_double already set (else type_get returns COMPLEX_FLOAT)

**Checked by.**
1. callers (symtab.c, regalloc_entry.c)
2. NOTHING here; callers set the fp type first in put.c

**Tried.**  out/v2.c (claude-opus-5-5): float complex loop-carried value, double complex local with its address taken: same (5 of 6 lines).

**Open.**  Order of set_complex against set_fp in regalloc_entry.c 3090-3103 not examined.

## `tcc_ir_vreg_type_set_cx_ldouble`

- hash: 4288770880
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  x86_64: sets is_complex and is_cx_ldouble on the vreg's interval.

**Needs.**
1. the vreg holds _Complex long double (32-byte slot)

**Checked by.**
1. regalloc_entry.c 3100 (irop_is_ldouble && irop_is_true_complex)

**Tried.**  Only under LDOUBLE_SIZE == 16 (x86_64, regalloc_entry.c:3099-3101). Rework x1 (complex long double a*b+a in a callee) is lowered to scalar long double halves before RA: missed, 0 of 5 lines. Rework x2 (whole-value _Complex long double copies: parameter/return, ?: select, struct member, array element, global, ~conj, compound literal), judged on x86_64-tcc (`eval --func source/ir/vreg.c:tcc_ir_vreg_type_set_cx_ldouble`, x86 mode by the reach data): same at every level, 5 of 5 lines ran.

**Open.**  Whether every user of is_cx_ldouble (vreg.c:478, the 32-byte slot) sizes the slot right was not checked beyond x2's output.

## `tcc_ir_vreg_offset_set`

- hash: 9f49e5f64b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stores original_offset in the vreg's interval.

**Needs.**
1. the offset is the original stack offset of the variable

**Checked by.**
1. callers (legacy tcc_ir_set_original_offset, frontend)

**Tried.**  out/a1.c ran it: same.

**Open.**  nothing

## `tcc_ir_vreg_type_get`

- hash: 3f33f8df14
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the register class (INT, LLONG, FLOAT, DOUBLE_SOFT, COMPLEX_*) from the interval's type flags; INT for non-vregs or no interval.

**Needs.**
1. the flags is_llong/is_complex/is_float/is_double/use_vfp are complete when queried
2. is_llong wins over float flags; doubles are soft (GPR pair) on ARM
3. a float without use_vfp is INT (soft float)
4. vreg valid (live_interval exits otherwise)

**Checked by.**
1. NOTHING here; the set_* callers (put.c, regalloc_entry.c 3090-3125) run before regalloc
2. lines 472, 488-489
3. line 490
4. line 454 only rejects type 0, not position >= size

**Tried.**  1: out/a1.c (llong, float, double params and temps) at all levels: same.

**Open.**  Type flags are sticky: a vreg given two types (reuse) would take the first matching branch (llong before complex before float).

## `tcc_ir_vreg_type_string`

- hash: 24788d4c7d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  "VAR", "TMP", "PAR" or "UNK" by vreg type, for dumps.

**Needs.**  none beyond the types

**Tried.**  Not run: its only caller is the IR dump (dump.c:237), which a judged program cannot switch on.

**Open.**  unreachable: only caller tcc_ir_dump_vreg (dump.c:235-238), whose only caller tcc_ir_print_vreg (dump.c:240) has no caller in source/ (debugger helper): IR dump only, dead in a judged build.

## `tcc_ir_vreg_frame_offset_get`

- hash: 7b8cea2c90
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the allocated frame offset of a valid vreg, 0 when invalid or no interval.

**Needs.**
1. the offset was assigned by regalloc before the query
2. 0 for an invalid vreg is not mistaken for a real offset

**Checked by.**
1. NOTHING here; caller order
2. line 519 (tcc_ir_vreg_is_valid); callers cannot tell "invalid" from offset 0

**Tried.**  Not run: no caller anywhere in source/ (declared in vreg.h only): dead code (claude-opus-5-5).

**Open.**  unreachable: no caller in source/ (grep 2026-12-10: definition in vreg.c, prototype in vreg.h only), dead code. Callers' handling of the 0 fallback not examined.

## `tcc_ir_vreg_preg_get`

- hash: 55021bb68d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns allocation.r0 of a valid vreg, PREG_NONE if invalid or no interval.

**Needs.**
1. regalloc has assigned r0 (else the stale value)
2. valid vreg

**Checked by.**
1. NOTHING here; callers after allocation
2. line 532

**Tried.**  Not run: no caller anywhere in source/ (declared in vreg.h only): dead code (claude-opus-5-5).

**Open.**  unreachable: no caller in source/ (grep 2026-12-10: definition in vreg.c, prototype in vreg.h only), dead code.

## `tcc_ir_vreg_preg_set`

- hash: 1cfd5bf1aa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Stores preg in allocation.r0 of a valid vreg; no-op for an invalid one.

**Needs.**
1. preg is the register chosen by the allocator

**Checked by.**
1. callers

**Tried.**  Not run: no caller anywhere in source/ (declared in vreg.h only): dead code (claude-opus-5-5).

**Open.**  unreachable: no caller in source/ (grep 2026-12-10: definition in vreg.c, prototype in vreg.h only), dead code.

## `tcc_ir_vreg_preg_hi_get`

- hash: 0b0c1bdba3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns allocation.r1 of a valid vreg, PREG_NONE if invalid or no interval.

**Needs.**
1. r1 assigned for 64-bit/double vregs, else stale

**Checked by.**
1. callers

**Tried.**  Not run: no caller anywhere in source/ (declared in vreg.h only): dead code (claude-opus-5-5).

**Open.**  unreachable: no caller in source/ (grep 2026-12-10: definition in vreg.c, prototype in vreg.h only), dead code.

## `tcc_ir_vreg_preg_hi_set`

- hash: 34a0f71822
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Stores preg in allocation.r1 of a valid vreg; no-op for an invalid one.

**Needs.**
1. none beyond the types

**Checked by.**
n/a

**Tried.**  Not run: no caller anywhere in source/ (declared in vreg.h only): dead code (claude-opus-5-5).

**Open.**  unreachable: no caller in source/ (grep 2026-12-10: definition in vreg.c, prototype in vreg.h only), dead code.

