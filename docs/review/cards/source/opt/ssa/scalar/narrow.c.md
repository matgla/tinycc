# source/opt/ssa/scalar/narrow.c

## `narrow_float_demote`

- hash: c0705db0ed
- status: draft
- report: narrow-float-demote-moves-operand-read.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  It returns the number of calls to floor, ceil, trunc, round, fabs, nearbyint or rint that it
rewrote from the double form to the float form (`f2d(x) -> fn -> [d2f]` becomes `fnf(x)` [-> the d2f's
dest]), and `ssa_opt_narrow` rebuilds the SSA information when the count is not zero.

**Needs.**

1. The instruction is a direct call to one of the seven double functions, and for an argument that is
   a float value the float form gives the same result.
2. The argument is exactly a float value: a float widened by `__aeabi_f2d` or a CVT_FTOF, or a double
   immediate that is exactly a float.
3. The operand the widening read (`orig`) still holds that value where the math call's parameter is
   evaluated, because the rewrite moves that read from the widening's parameter to the math call's.
4. The widening's result has no other use, so removing the widening loses nothing.
5. When the result is converted back, the math call's result has no other use and the d2f's dest is a
   tracked TEMP the math call can write.
6. The callee rename succeeds before any operand is changed.
7. The rewritten call is not a call to the function being compiled.
8. No instruction index shifts while the loop still has calls to look at.
9. The use-def lists stay true for the whole loop: they are rebuilt only after the function returns.
10. The double immediate is encoded in a form the exactness test reads correctly.

**Checked by.**

1. 541-542, 544-557.
2. 573-589, with `narrow_f2d_def` 389, `narrow_cvt_f2d_def` 495, `tcc_ir_ssa_narrow_f64_imm_exact_f32` 435-439.
3. NOTHING.
4. 389 (`def_count == 1 && use_count == 1`) and 570 (the operand is this call's parameter 0).
5. 592-593 with `narrow_d2f_use` 459, 476.
6. 602, 629, 657, 680.
7. 563-564, and only for the function's own name: an inlined copy of floorf's body is not covered.
8. 627-646: the one inserting path returns at once; the soft-float paths never insert.
9. NOTHING.
10. NOTHING: 413-416 takes IMM32+FLOAT64 for an integer-valued double without a test, and no pass in
    the tree builds that encoding (a double constant is always an F64 pool operand).

**Tried.**

3. Report `narrow-float-demote-moves-operand-read.md`; `p2_param_redef.c`, `p4_global_store.c`,
   `p5_addrtaken_param.c`, `p8_loop_read.c`, `p13_call_writes.c`, `p16_two_calls.c` are all `hit`.
7. `p7_selfcall_control.c` (`missed`: inside floorf's own definition the guard at 563-564 sends the
   pass away); `p6_inlined_floorf.c` (`same`, but tcc did not inline the static always_inline floorf --
   `f` calls the external floorf -- so the inlined-copy shape was never built).
9. `p15_nested.c` (two demotions in one chain), `p16_two_calls.c` (two calls in one function, the
   second rewrite after the first), `p18_loop_carried.c` (a loop-carried phi feeding the f2d): `same`.
   Every re-check reads the instruction's opcode, so an instruction an earlier rewrite NOPed is refused.
10. `probe_fold.c` (all seven functions with 1.4999999999999998, a double that is not a float): the
   pass refused all seven, IR unchanged. `probe2_imm.c` (six double immediates that are exactly float
   values): the frontend folds every one, so the accepting branch of 586 never ran.

**Open.**

- Lines 595-647 (the CVT_FTOF cases and the instruction insertion) never ran: the judged target is
  `-mfloat-abi=soft`, where float to double is a call. The read-moving writes at 604 and 634 have the
  same defect as 660 but were not executed.
- The accepting branch of the immediate path (586 with a double that is exactly a float) never ran.
- Whether an inlined copy of floorf's body can reach this pass in a function with another name is not
  settled.
- `probe_fold.c` is `o0`, not a hit: tcc calls nearbyint and rint and converts the result with
  `__aeabi_i2f`, so `nearbyint(1.4999999999999998)` prints 0.000 instead of 1.000 at -O0 too. Not in
  docs/bugs/README.md, and not this function (it is there at -O0, which does not run the pass).

## `narrow_copy_src`

- hash: 64df8aac63
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds a plain-vreg copy operand of vreg vr with dest's type bits; lval cleared.

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  out/n4.c (verification): ubfx_noop rewrites of narrow call results / a bool: all 7 lines ran, `same`.

**Open.**  nothing

## `narrow_shr`

- hash: fc526a3882
- status: draft
- report: narrow-bfx-shift-source-redefined-between.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  (x SHL n) SHR n -> x AND ((1<<(32-n))-1).

**Needs.**
1. both shift counts equal immediates in 1..31
2. 32-bit only
3. x holds at the SHR the value it had at the SHL (x not redefined, not memory)

**Checked by.**
1. lines 45-47
2. line 48
3. NOTHING for a PARAM/VAR vreg x (line 49 only excludes lval/local operands); the dest of the SHL being a single-def TEMP is checked by opt_dsl_pair_find, x is not

**Tried.**  a1/b1/a3 shapes with x reassigned between: narrow_shr never ran (the pair is fused earlier), so unproven. out/n1.c (verification): `(a + b) << 7 >> 7` and `(a ^ b) << 20 >> 20` (TEMP sources): 13 of 13 lines ran, `same`.

**Open.**  Whether narrow_shr is reachable at all; if so it has the same missing condition as narrow_bfx_shift.

## `narrow_ubfx_noop`

- hash: e5d29308e7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  UBFX(x,#0,#w) -> copy when the def of x already fits in w bits.

**Needs.**
1. lsb 0, 0<w<32, no HI_HALF, 32-bit
2. def of src1 is single-def TEMP and its result fits w bits (UBFX/AND/unsigned narrow load/bool/unsigned narrow call)

**Checked by.**
1. lines 162-169
2. opt_dsl_pair_find (single def); fits lines 172-199. The result of the def is read from the TEMP itself, so redefinition cannot intervene

**Tried.**  c1.c: AND mask, narrow UBFX, narrow call and load shapes: same, correct (21 of 36 lines ran).

**Open.**  Call branch (190-197) and load branch not reached; a callee defined elsewhere that does not extend its narrow result is not checked.

## `narrow_bfx_shift`

- hash: 98d5e896bb
- status: draft
- report: narrow-bfx-shift-source-redefined-between.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  UBFX/SBFX(x SHR/SAR n, lsb, w) -> UBFX/SBFX(x, lsb+n, w) when the shift is single use.

**Needs.**
1. shift is imm 1..31, no HI_HALF, lsb+n+w<=32, 32-bit
2. shift result single-def single-use
3. x holds at the extract the value it had at the shift

**Checked by.**
1. lines 229-241
2. PAIR single_use line 226
3. NOTHING

**Tried.** a1.c/a2.c: `t = x >> 4; x = k; (t >> 3) & 0xff` judged `hit` at -O1/-O2/-Os (the report); n1.c (TEMP sources) `same`.

**Open.**  Address-taken/volatile x is a separate open report (shift-pair-ubfx-addrtaken-source-written-between.md) for the sibling pass.

## `narrow_ubfx`

- hash: be027999b2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Dispatches UBFX to the noop rule, else to narrow_bfx_shift.

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  none

**Open.**  nothing

## `narrow_sbfx`

- hash: 3aed47aaef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Dispatches SBFX to narrow_bfx_shift.

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  out/n1.c (verification): `(short)(x >> 4)`, `(short)((a*b+16384) >> 15)`, `(signed char)(x >> 3)`: ran, `same`.

**Open.**  nothing

## `narrow_callee_name`

- hash: a6df82d990
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Name of the direct callee of a FUNCCALLVAL, else NULL (NULL means no rewrite).

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  none

**Open.**  nothing

## `narrow_param_owner_call`

- hash: 74a0bbaa5a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the call owning a FUNCPARAMVAL by scanning to the next call and matching call_id; -1 otherwise.

**Needs.**
1. only params/NOPs between param and call
2. call_id equal

**Checked by.**
1. lines 372-375
2. line 377

**Tried.**  none; a mismatch only returns -1. out/n2.c (verification): floor/ceil/trunc of a float widened to double: 11 of 15 lines ran, `same`.

**Open.**  Not reached by any program (float demote needs libm calls).

## `narrow_f2d_def`

- hash: 3903d8eb42
- status: draft
- report: narrow-float-demote-moves-operand-read.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the lone __aeabi_f2d call defining a single-def single-use TEMP, else -1.

**Needs.**
1. single def, single use, direct call named __aeabi_f2d

**Checked by.**
1. lines 386-392

**Tried.**  Hazard of the later move of the f2d operand is the open report. out/n2.c, n3.c (verification): ran (f2d TEMP and a double parameter), `same`.

**Open.**  Not run.

## `tcc_ir_ssa_narrow_f64_imm_exact_f32`

- hash: f4b340b95c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Turns a double immediate that is exactly a float into an F32 immediate.

**Needs.**
1. value is exactly representable as float (bit round trip)
2. integer-valued IMM32 shorthand

**Checked by.**
1. line 438
2. line 415 (int32 to double exact, float rounding of large ints is accepted by the comment: ints up to 2^31 may not be exact in float)

**Tried.**  out/n3.c (verification): `(float)floor(d)` with a double parameter reaches it (5 of 26 lines, non-immediate reject), `same`; the immediate forms are folded before SSA in n2.c.

**Open.**  IMM32+FLOAT64 with |imm| > 2^24 is not round-trip tested (float(d) rounds); the comment argues floor is identity, but the result passed to the float function is (float)d, which differs from d. Not tried.

## `narrow_d2f_use`

- hash: d06a7c38c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the __aeabi_d2f call whose param 0 is the sole use of v2, else -1.

**Needs.**
1. single use as FUNCPARAMVAL 0 of an owning __aeabi_d2f call
2. its dest is a tracked TEMP

**Checked by.**
1. lines 459-473
2. line 476

**Tried.**  out/n2.c (verification): 17 of 22 lines ran, `same`.

**Open.**  Not run.

## `narrow_cvt_f2d_def`

- hash: 7893a2307b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the CVT_FTOF float->double defining a single-def single-use TEMP, else -1.

**Needs.**
1. single def/use, non-lval, F32->F64

**Checked by.**
1. lines 486-496

**Tried.**  out/n3.c (verification): 5 of 13 lines ran (soft float: no CVT, returns -1), `same`.

**Open.**  Not run.

## `narrow_cvt_d2f_use`

- hash: 7f4ec58c17
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the CVT_FTOF double->float that is the only use of v2, else -1.

**Needs.**
1. single use, non-lval, F64->F32 reading v2, dest tracked TEMP

**Checked by.**
1. lines 506-514

**Tried.**  out/n2.c (verification): 8 of 14 lines ran (soft float), `same`.

**Open.**  Not run.

## `narrow_imm_cvt_ok`

- hash: c1869893b1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether the imm-argument demote may insert a CVT: true only on x86_64 when no f2d exists.

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  out/n2.c (verification): ran (ARM: returns 0), `same`.

**Open.**  nothing

## `ssa_opt_narrow`

- hash: f7f43dc55b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the narrow generators, then the float demote, rebuilding use info after a demote.

**Needs.**
1. use info valid for the generators (kept by their retire calls)

**Checked by.**
1. line 695 rebuild after demote only; generators maintain edges themselves

**Tried.**  none

**Open.**  nothing
