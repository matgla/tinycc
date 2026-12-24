# source/ir/gen/live.c

## `tcc_ir_get_live_interval`

- hash: 6f640292b8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns a pointer to the live-interval entry for an encoded vreg (VAR, TEMP or PARAM array). It exits the compiler with code 1 on a negative vreg, a position past the array, or an unknown type.

**Needs.**
1. vreg >= 0, so the "no vreg" sentinels (type 7) never index an array.
2. The type is VAR, TEMP or PARAM.
3. The position is below that array's size.
4. The array pointer is non-NULL whenever its size is above 0, so the returned address is valid.
5. The position is the true one, not one masked down from an oversized index.
6. Callers that can see "no vreg" test for it first. The `if (!interval)` tests after the call can never fire.

**Checked by.**
1. live.c:16 (the only guard; it also catches types 4-7, because the sign bit is set).
2. live.c:22 and the default case at live.c:51.
3. live.c:26, 35 and 44.
4. ir/gen/state.c:53-84 allocates every array with its size at init. The growth code in ir/vreg.c was not read.
5. NOTHING in this function. TCCIR_DECODE_VREG_POSITION masks to 15 or 17 bits, so an oversized encode wraps. The encoder's tcc_error limit is claimed in a comment in tccir_operand.h and was not tested.
6. arm-thumb-gen.c:487 (vreg<0 and type test); x86_64-gen.c:659 (m->vreg<0). Other callers loop over next_parameter, which is not checked against parameters_live_intervals_size.

**Tried.**
- out/a.c: 18 parameters, one address-taken. Same at every level.
- out/b.c: 300 locals plus many temporaries in one function. Same at every level.
- Neither program reached a quarter of the error lines (18-19, 28-29, 37-38, 46-47, 51-53), as expected for the error branches.

**Open.**
- Weak: only the success path ran (13 of 24 lines).
- The error exits were not triggered.
- The resize code in vreg.c and the 17-bit overflow path were not exercised.
- x86_64 callers were not run.
- The 3 open reports are about other functions in this file.

## `tcc_ir_try_get_live_interval`

- hash: c672771f50
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial bounds-checked lookup returning the `IRLiveInterval *` for `vreg`, or `NULL` when `ir` is null, `vreg` is negative, its type is unknown, or its position is out of bounds.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  `out/union_arr_sub_licm.c` (`same`, 13 of 19 lines ran; unreached lines are null/negative guard `65`, `VAR`/`PARAM` out-of-bounds guards `71, 75, 79`, `PARAM` lookup `80`, and `default` `82`).

**Open.**  none
