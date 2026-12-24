# source/backend/arch/arm/thumb/arm-thumb-fp.c

## `tcc_gen_machine_fp_mop`

- hash: b91451f56d
- status: draft
- report: complex-div-pointer-operand-wrong.md, complex-float-postincrement-value-as-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Emits one FP IR op (scalar or complex) as an inline VFP/DCP sequence or a runtime-library call and writes the result to dest.

**Needs.**
1. Each half of a complex operand is read from its own address, whatever the operand kind.
2. Loading fixed argument registers does not destroy a register that a later operand load reads.
3. An op that ends in BL is one the register allocator treats as a call.
4. A scalar (non-complex) operand of a complex mul/add/div is not split into halves.
5. A complex FNEG/FCMP/CVT does not reach the scalar path (it would handle the real half only).
6. The FCMP flags survive until their reader (no flag-writing code after the call).
7. FNEG's constant load and EOR do not disturb live flags or live registers.
8. Conversion helper is chosen by source/destination width and signedness.
9. SP-relative operand loads stay right while a helper has moved SP.
10. An op reaching the end has a helper name (no FMIN/FMAX or other op in the call path).

**Checked by.**
1. NOTHING (mach_make_complex_imag, line 296, MACH_OP_REG): fails, see report.
2. NOTHING: fails, see report.
3. arm-thumb-gen.c: arm_determine_fpu_config returns the soft table for soft ABI and -mfp-inline=none; for hardware tables NOTHING proves
   it for every op (regalloc.c:55 requires both has_f* and has_d*, so it errs towards "call" for the shipped tables).
4. Line 359-368 for double mul only; NOTHING for the other helpers (front end appears to decompose these first).
5. NOTHING in this function (comment at 1377 only); the front end decomposed every case run.
6. Line 1554 (no writeback for FCMP); the push/pop around the BL in fp_mop_do_bl does not write flags.
7. Lines 1438/1448 flags_safe(); registers: NOTHING (R0:R1 written without a check, relies on 3).
8. Lines 1516-1541 for signedness; for width `is_64bit`.
9. NOTHING for MACH_OP_SPILL/PARAM_STACK with an SP base (the helpers `sub sp` before loading operands; the runs used r7).
10. ir/gen/softfloat.c: ir_put_soft_call_fpu_if_needed rewrites FMIN/FMAX without inline support; line 1548 ICE.

**Tried.**
- 4: float and double complex+scalar, scalar-complex, complex*scalar, complex/float (`out/arith.c`): same.
- 5: neg, conj, ==, !=, widen, narrow, to int, from int (`out/unary2.c`): same, but 0 lines of this function ran.
- 9: not attacked.
- CVT_FTOF identity via long double (`out/conv.c`): 0 lines ran.

**Open.**
- Weak: the code hardly ran. The judge builds with -mfloat-abi=soft, where scalar FP ops are rewritten into calls at IR put time; lines 1385-1555
  and the VFP/DCP/hard-float paths (1359-1372, 1397-1426) were read only.
- Compiler errors, no report (not hit/o0): `out/gstore.c` (`g = a / b`, global `_Complex double`: "store_mop: unhandled dest kind 5"),
  `out/cfdiv.c` (in the first report).
- `out/mixed2.c` faults in `many` (`(a*b)+(c/d)...`, `_Complex float`): a division result used by the next complex op,
  docs/bugs/complex-div-result-used-as-address.md (float form; a reduced `a + c/d` faults at -O0 and -O1, its double form
  prints `1.5 2`, hosts `1.5 0.5`). `out/mixed.c` stops earlier at `st`, the same as `out/cdst.c`.
- `out/cdst.c` (`*r = *p / h2 - *r`): both complex-div-pointer-operand-wrong.md (deref'd divisor) and
  complex-div-result-used-as-address.md (`*r = p / h2 - *r` with p by value is still wrong, `-1.5 -1`).
- `out/unary.c` stops at its `inc` (`a++` on `_Complex float`): complex-float-postincrement-value-as-address.md.
- o0 programs of the first report: `out/clob*.c`, `out/cddiv*.c`, `out/imag2*.c`; of the second: `out/inc.c`, `out/inc_np.c`.
- `out/imag.c` gives the same "store_mop: unhandled dest kind 5" compile error as `out/gstore.c` (global complex double
  destination of a division); not in docs/bugs, not reported (compile error, not hit/o0).

## `get_softfp_func_name`

- hash: 54254c5c50
- status: draft
- report: complex-mul-result-temp-not-held-across-widening.md, pragma-float-abi-soft-after-hard-fpu-ops-become-unmodelled-calls.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Maps FADD/FSUB/FMUL/FDIV and is_double to the __aeabi name, NULL otherwise.

**Needs.**  none beyond the types

**Checked by.**  trivial; NULL makes the caller (line 1548) tcc_ice, never wrong code.

**Tried.**  No program ran it, out/fneg_cdiv.c (verifier: double/float negation, f2d/d2f, complex double and float division, complex add/sub) included: under the judge's -mfloat-abi=soft the scalar FADD/FSUB/FMUL/FDIV are turned into __aeabi calls in IR before the backend (inferred from the comment at lines 1388-1395 and the line counts). out/cm1.c and out/sc1.c (`o0`, complex products) are the front-end bug complex-mul-result-temp-not-held-across-widening.md, not this group. Rework (2026-12-10): the one route to line 1545 is a float ABI switched to soft after arm_init chose a hardware FPU table: out/pab2.c (`// float-abi: hard`, then `#pragma comment(option, "-mfloat-abi=soft")`; FMUL/FDIV/FADD stay inline ops in IR, line 1419 skips VFP, line 1545 calls it) ran lines 42-53 for FADD/FMUL/FDIV (coverage build; judge gives no counts on o0), judged o0: 5 on the hosts, 4 at every tcc level (operands loaded into r0/r1 over live values, the BL not modelled by the allocator): new report pragma-float-abi-soft-after-hard-fpu-ops-become-unmodelled-calls.md. out/pab1.c (pragma between functions): o0 too.

**Open.**  FSUB (48-49), FNEG and default (54-58) not run. Otherwise unreachable: with a consistent ABI every table that keeps an FADD..FDIV inline also has its emitter (single: VFP at 1419-1424 when the ABI is not soft; double: only the RP2350 DCP table keeps dadd/dsub, emitted at 1399-1404), and -mfloat-abi=soft resolves to the soft table (arm-thumb-gen.c:3377-3380), which turns them into calls in IR (softfloat.c:66-95).

## `fp_mop_load_double_arg`

- hash: 9d7f3a1fe8
- status: draft
- report: complex-div-pointer-operand-wrong.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loads a 64-bit operand into (lo_reg, hi_reg); a deref'd register is resolved through scratch registers first.

**Needs.**  1. A deref'd REG operand's base register is not R0..R3 overwritten by an earlier argument load.
2. High word is at +4 of the low word (PARAM_STACK: same base mode).
3. Halves are loaded as one 32-bit word each.

**Checked by.**  1. NOTHING (the open report: the base in R0/R1 is clobbered by the previous component load).
2. lines 186-188 and mach_make_hi_half.
3. fp_mop_load_arg lines 76-82.

**Tried.**  out/fneg_cdiv.c (verifier: double/float negation, f2d/d2f, complex double and float division, complex add/sub): 12 of 21 lines, judge `same`; the deref path (172-180) did not run. 1. Not run on a deref'd operand: the report owns it.

**Open.**  Whether the add/sub helper is reachable at all (see the complex helpers).

## `fp_mop_do_bl`

- hash: a01c235142
- status: draft
- report: pragma-float-abi-soft-after-hard-fpu-ops-become-unmodelled-calls.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Emits a BL to a soft-float helper by name; pushes/pops R9,R12 around it when the helper is in another module under text+data separation.

**Needs.**  1. The symbol has a callable type.
2. R0-R3 are untouched between argument setup and the BL.
3. Push and pop are balanced and nothing SP-relative runs between them.

**Checked by.**  1. line 207 (func_old_type).
2. the push touches only R9/R12/SP (line 214).
3. lines 212/214/217 share save_r9.

**Tried.**  No program ran it, out/fneg_cdiv.c (verifier: double/float negation, f2d/d2f, complex double and float division, complex add/sub) included (the soft-float ops that call it are lowered to __aeabi calls in IR under -mfloat-abi=soft). text_and_data_separation is not reachable from the judge flags. Rework (2026-12-10): out/pab2.c runs it 3 times from line 1551 (coverage build: lines 205-213, 215-216, 218; not 214/217, the R9 save), judged o0: pragma-float-abi-soft-after-hard-fpu-ops-become-unmodelled-calls.md. Its other callers are the complex multiply paths (lines 355-460, 920-986, 1043-1073), which the front end bypasses (complex +, -, * decomposed in frontend/gen/op/op.c:1062-1086; a const×const product is folded by gen_opif).

**Open.**  The R9 save (214, 217: text_and_data_separation, a YasOS PIC build the judge refuses).

## `fp_mop_writeback_result`

- hash: 4092eb4404
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes R0 (float) or R0:R1 (double) to dest through mach_writeback_dest on the halves.

**Needs.**  1. Halves of dest are addressed correctly.
2. Writing the lo half does not clobber R1 before the hi half is written (dest not in R1).
3. mach_writeback_dest scratch is not R0/R1.

**Checked by.**  1. mach_make_lo_half/hi_half.
2. NOTHING; the allocator never gives a destination in caller-saved R1 across a call.
3. mach_writeback_dest (other file).

**Tried.**  out/fneg_cdiv.c (verifier: double/float negation, f2d/d2f, complex double and float division, complex add/sub): 7 of 8 lines, judge `same`. 2. sc1.c (double mul/div, complex mul at -O0): its `o0` is the front-end bug complex-mul-result-temp-not-held-across-widening.md, not this function.

**Open.**  A double dest in a register pair starting at R1.

## `mach_make_complex_real`

- hash: 96a7359e93
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Real half of a complex operand: whole operand marked 64-bit non-complex (double), lo half (float).

**Needs.**  none beyond the types

**Checked by.**  trivial: the real half is at the base address for every kind.

**Tried.**  out/fneg_cdiv.c (verifier: double/float negation, f2d/d2f, complex double and float division, complex add/sub): 7 of 8 lines, judge `same`.

**Open.**  nothing

## `mach_make_complex_imag`

- hash: 1976ca56a5
- status: draft
- report: complex-div-pointer-operand-wrong.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Imaginary half of a complex operand: base +8 for a complex double, hi half for a complex float.

**Needs.**  1. Every operand kind shifts its address by 8.
2. A deref'd REG operand (address in a register) addresses +8.

**Checked by.**  1. Cases at 281-295 shift SPILL, FRAME_ADDR, PARAM_STACK, CHAIN_REL, SYMBOL; REG and IMM (default) do not.
2. NOTHING (line 296-299).

**Tried.**  out/fneg_cdiv.c (verifier: double/float negation, f2d/d2f, complex double and float division, complex add/sub): 13 of 27 lines (not 284-286, 290-296, 299-301, 306), judge `same`. 2. Open report covers the deref REG (division); IMM complex double not tried.

**Open.**  IMM and VFP_REG complex double.

## `fp_mop_save_double_to_sp`

- hash: 602bf8d6ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores R0:R1 at [SP+off] and [SP+off+4].

**Needs.**  none beyond the types

**Checked by.**  trivial.

**Tried.**  out/fneg_cdiv.c (verifier: double/float negation, f2d/d2f, complex double and float division, complex add/sub): all lines, judge `same`.

**Open.**  nothing

## `fp_mop_load_double_from_sp`

- hash: 799d591d90
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loads (lo_reg, hi_reg) from [SP+off], [SP+off+4].

**Needs.**  none beyond the types

**Checked by.**  trivial (the STR-cache elision is dropped by the BL in between, callers reload after calls).

**Tried.**  out/fneg_cdiv.c (verifier: double/float negation, f2d/d2f, complex double and float division, complex add/sub): all lines, judge `same`.

**Open.**  nothing

## `complex_pair_writeback`

- hash: 8c3819132a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes (lo_reg, hi_reg) into two destination halves, saving hi in R2/R3 if the lo writeback would clobber it.

**Needs.**  1. tmp (R2/R3) is neither lo_reg nor hi_reg nor a destination register.
2. mach_writeback_dest's own scratch is not lo_reg/hi_reg/tmp.
3. Branch 1 and 2 behave alike (identical bodies).

**Checked by.**  1. lines 485/494: for (lo,hi)=(R2,R3) tmp=R3=hi_reg, but both callers pass (R0,R1)/(R1,R0) (lines 999 and 1333).
2. NOTHING.
3. identical.

**Tried.**  out/fneg_cdiv.c (verifier: double/float negation, f2d/d2f, complex double and float division, complex add/sub): 9 of 20 lines (not 483-489, 494-498, 503-504: the clobber-avoidance branches), judge `same`. Sonnet's scadd2.c did not reach it.

**Open.**  A destination half in R2/R3.

## `vfp_operand_to_sreg`

- hash: c95552ebe0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the s-register holding a float operand: its own if VFP_REG, else a GPR vmov'd into scratch_s.

**Needs.**  1. The GPR taken is not the other operand's register or base (excl).
2. scratch_s is not the other operand's s-register.

**Checked by.**  1. vfp_operand_regs at the caller (line 642).
2. VFP_SCRATCH0/1 are distinct.

**Tried.**  No program can run it: hard-float/VFP only; the judge builds -mfloat-abi=soft. Rework (2026-12-10): out/hf1.c (`// float-abi: hard`: a*b+c, c-a*b, a loop over a global array, 17 float arguments so some arrive on the stack, operands through a pointer, fminf/fmaxf): same, 6 of 6 lines ran.

**Open.**  A VFP_REG operand living in the reserved scratch s-register (not built on purpose).

## `vfp_operand_regs`

- hash: 48d4331bfa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Mask of the hardware GPR a REG operand names, else 0.

**Needs.**  none beyond the types

**Checked by.**  trivial: only an exclusion set; a 32-bit float has no second register.

**Tried.**  No program can run it: only called from the VFP path (hard float); the judge builds soft. Rework (2026-12-10): out/hf1.c (`// float-abi: hard`): same, 4 of 4 lines ran.

**Open.**  nothing

## `tcc_machine_has_ffma`

- hash: 6b8f68ec3e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the FPU has fused multiply-add and the ABI is not soft.

**Needs.**  none beyond the types

**Checked by.**  trivial: false is always safe.

**Tried.**  cadd1.c, cadd2.c, scadd1.c, scadd2.c, fneg_cdiv.c: 3 of 3 lines, judge `same`.

**Open.**  nothing

## `thumb_emit_dcp_cmp_mop`

- hash: e3abd18af0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Compares two doubles on the RP2350 DCP and leaves AEABI-style flags.

**Needs.**  1. Both operands' registers are excluded from scratch allocation.
2. Nothing writes the flags between RCMP and the branch.
3. A deref'd operand is resolved before its base is overwritten.

**Checked by.**  1. lines 849-862.
2. lines 875-877 (RCMP after mach_release_all).
3. lines 864-865 with excl.

**Tried.**  No program ran it (the judge builds soft float, DCP compares not selected).

**Open.**  unreachable: called only from tcc_gen_machine_fp_mop (arm-thumb-fp.c:1399-1406) when architecture_config.fpu is the RP2350 DCP table (rp2350-dcp.c:75), selected only by -mfpu=rp2350 (libtcc.c:5097); the judge takes no -mfpu flag (FLAG_OK: -g, -f, -D/-U, -W; `// float-abi: hard` fixes fpv5-sp-d16) and its QEMU board (mps2-an505) has no DCP coprocessor on CP4. Deref'd SPILL/PARAM_STACK and IMM operands not checked.

## `thumb_process_complex_op_double_mop`

- hash: 5e5009c4c7
- status: draft
- report: complex-div-pointer-operand-wrong.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Complex double add/sub: four components saved on the stack, two __aeabi_dadd/dsub calls, results written to dest.

**Needs.**  1. Operand base registers survive the loads into R0..R3.
2. SP-relative operands (spill/param) are addressed right after SUB SP, 32.
3. Writeback is after the stack reload.

**Checked by.**  1. NOTHING (same shape as the open report).
2. NOTHING.
3. lines 932-935.

**Tried.**  cadd1.c, scadd1.c (soft float): did not run; complex add/sub never reached this function (disassembly shows direct __aeabi_dadd calls).

**Open.**  unreachable: its only caller is tcc_gen_machine_fp_mop line 1360, for an FADD/FSUB whose operand is complex; the front end never emits one: every complex-float + and - (mixed scalar/complex included) is decomposed into scalar ops in frontend/gen/op/op.c:1062-1066 (gen_complex_float_arith, which folds a const+const pair itself), gen_opif folds a complex constant pair (frontend/gen/op/float.c:84-136), no optimisation pass creates an FADD/FSUB (only ir/gen/float.c:59-68), and ir/gen/put.c:214 keeps a complex op uncalled only for the backend, which nothing feeds. Only a hand-written tcc_ir body could, which the judge refuses.

## `thumb_process_complex_op_mop`

- hash: 51b8137ffe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Complex float add/sub through 16 stack bytes and two __aeabi_fadd/fsub calls.

**Needs.**  1. SP-relative spill/param operands are addressed right after SUB SP, 16.
2. A pointer base survives the R0 loads.
3. complex_pair_writeback gets (R1 real, R0 imag).

**Checked by.**  1. NOTHING.
2. NOTHING.
3. line 999.

**Tried.**  cadd2.c, scadd2.c: did not run.

**Open.**  unreachable: the same as thumb_process_complex_op_double_mop (its only caller is line 1361, a complex-float FADD/FSUB the front end never emits: op.c:1062-1066 decomposes every complex + and -).

## `thumb_emit_vfp_arith_mop`

- hash: c174501114
- status: draft
- report: pragma-float-abi-soft-after-hard-fpu-ops-become-unmodelled-calls.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits one inline single-precision FPU op (vadd/vsub/vmul/vdiv/vminnm/vmaxnm.f32) for an IR float op; hard-float uses real S registers and s14/s15 as scratch, softfp goes through GPRs and s0/s1.

**Needs.**
1. Every VFP-resident source is a single-precision register number the encoder can express, and the op is one of the six handled.
2. A GPR/imm/spill source goes through a scratch that is not the other source's register or deref base.
3. The scratch s14/s15 is not live across the op and does not collide with a VFP-allocated operand or dest.
4. A non-VFP dest gets its result from sd, and the write-back (spill or store through pointer) does not use a register that is still needed.
5. Scratch pushes are released in reverse order and leave sp-relative operands right.
6. The softfp path: rd, rn, rm are three distinct registers when needed, and rd does not clobber rn/rm before they move to s0/s1.
7. FMIN/FMAX only reach here where the FPU has vminnm.
8. The float ABI the emitter tests is the one of the whole unit (open report).

**Checked by.**
1. 654-660: the switch with tcc_ice default; ot_check on each encoder.
2. 642, 649-650: src_regs passed as excl to both loads.
3. 647-651: s14/s15 are the scratch; the allocator reserves them (not checked here: arm-thumb-fp.c caller).
4. 662-667: vmov rd, sd then mach_writeback_dest.
5. mach_release_all 668 (LIFO).
6. 674-679: rd excludes src_regs, rn excluded for rm.
7. arm-thumb-fp.c:1421-1424 (fpu->has_fminmax).
8. NOTHING (open report pragma-float-abi-soft-after-hard-fpu-ops-become-unmodelled-calls.md).

**Tried.**
- 2, 4 (hard): out/a1.c, a2.c, b1.c, c1.c: pointer/struct/array operands, 18-20 live floats, globals, volatile, varargs, union, @min/@max (`#ifdef __TINYC__`), dest in memory: b1.c, c1.c same (20 of 53 lines ran; non-VFP dest path 662-667 ran). a1.c and a2.c are `o0` only through their fminf/fmaxf calls, which are implicitly declared (see Open); with prototypes added they match the hosts at -O0 (verification, claude-opus-5-5). a2.c's g4 then differs from the hosts by 1 ulp at -O1/-O2 hard-float: a vfma.f32 from contracting `s*v[i&15] + v[...]`, legal under the default -ffp-contract=on (one expression, C11 6.5p8); -ffp-contract=off gives the hosts' value. Not a bug.
- 8: not tried (open report).

**Open.**
- Softfp path (674-710, 40 lines) never ran: the pack builds hard-float only.
- Line 660 (ICE default) unreachable by a valid program.
- The `o0` verdicts of a1.c, a2.c, m1.c, m2.c, m3.c are not a compiler bug (fminf-hard-float-library-wrong.md rejected): the judge's `tests/ir_tests/libc_includes/math.h` declares no fminf/fmaxf, so the call is an implicit declaration (`int fminf()`, -w hides the warning): the floats go as promoted doubles in d0/d1 and the int result is converted with __aeabi_i2f. The hosts' math.h has the prototype. m4.c (missed) never reaches this function.

## `thumb_process_complex_div_mop`

- hash: c46297b04c
- status: draft
- report: complex-float-div-divisor-in-r0-clobbered.md, complex-div-pointer-operand-wrong.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Lowers soft-float `_Complex float` `FDIV` to a call to `__divsc3` using a 16-byte stack staging/result area and writes the returned pair to `dest`.

**Needs.**
1. `src1` and `src2` components are staged without `R0` overwriting an operand still living in `R0` (e.g. `src2` real in `r0:r1`).
2. Pointer-deref operands (`needs_deref`) address `+4` for the imaginary half rather than splitting a single pointer register with `mach_make_hi_half`.
3. `sub sp, #16` does not invalidate frame-relative operand loads (`need_frame_pointer == 1`), and `text_and_data_separation` saves `{r9, r12}` outside the 16-byte area.

**Checked by.**
1. NOTHING — `docs/bugs/complex-float-div-divisor-in-r0-clobbered.md` (open).
2. NOTHING — `docs/bugs/complex-div-pointer-operand-wrong.md` (open).
3. `source/ir/codegen.c:4373` forces `need_frame_pointer = 1` for soft-float ops; `arm-thumb-fp.c:1113-1117, 1158-1161`.

**Tried.**  `out/fp_div_mop_kinds.c` (`same`, 35/37 lines ran; only `text_and_data_separation` lines 1114, 1161 unhit).

**Open.**  PIC (`text_and_data_separation`) lines 1114, 1161 not run (judge uses `-fno-pic`).

## `thumb_process_complex_div_double_mop`

- hash: 9bdf423c1e
- status: draft
- report: complex-div-pointer-operand-wrong.md, complex-div-result-used-as-address.md, complex-double-division-store-to-global-ice.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Soft-float complex-double `src1/src2` -> `dest`: builds the __divdc3 frame (3 stack doubles, R2:R3 = a_re, R0 = result buffer), calls it, copies the 16-byte result to dest.

**Needs.**
1. No operand is read through a pointer (needs_deref REG); its imag half is at +8 and the pointer survives argument setup.
2. SP-relative operand addresses are not shifted by the 40-byte frame (and the 8-byte PIC push).
3. Loading R0:R1 for each stack arg does not clobber a source still to be read (a_re goes to R2:R3 last; s1_real is read after R0/R1 were used).
4. Each operand kind (SPILL, PARAM_STACK, FRAME_ADDR, CHAIN_REL, SYMBOL, IMM) splits into real/imag at +0/+8.
5. dest kinds are writable by mach_writeback_dest for both halves (spill, param, symbol, deref).
6. In PIC mode r9/r12 are saved before the frame and restored after; SP stays 8-aligned (push of 2 regs + 40 = 48).
7. Operands that are the result of an earlier complex op are addressable (not a vreg value).
8. R0-R3 holding live values at this point are not needed (caller treats the op as a call).

**Checked by.**
1. NOTHING (fp_mop_load_double_arg handles deref only via mach_resolve_deref_64 at +0; known report)
2. fp_mop_load_arg:109 uses param_frame_offset/frame pointer; spill via tcc_machine_load_spill_slot (SP-relative cases ran fine: h1, h2, h4 with alloca)
3. 1204-1214 order: b_im, b_re, a_im loaded via R0/R1 before a_re into R2/R3; a REG-pair source in R2/R3 not checked
4. mach_make_complex_imag 279-302 (REG case unhandled, assumed force-spilled)
5. NOTHING (symbol dest ICEs in store_mop: known report)
6. 1196-1200, 1236-1239 (never ran: judge is -fno-pic and the flag is refused)
7. NOTHING (known report)
8. NOTHING (not examined)

**Tried.**
1. out/e1.c (`arr[n] / ...`, array element through a computed address): wrong at -O0, known complex-div-pointer-operand-wrong (still wrong with `1.0i` for `1i`). out/e3.c (operands copied from pointers, dest `*o`): right. out/e2.c (volatile operands): wrong only because of `b*1i`, see 9.
2. out/h1.c h2.c h4.c (stack params, alloca frame, params as divisor/dividend): right
3. out/e7.c (a/a), h3.c (constant operand): right
4. out/e4.c (`(a/b)+(c/d)`, division result as operand of `+`): HardFault at -O0, known complex-div-result-used-as-address. out/g2.c (`(x/y)/(u/v)`): a division result as operand of the next division is right once `1i` is written `1.0i` (verified 12-11).
5. out/e5.c (`k ? r : a/(b+1.0)`): hit at -O1/-O2/-Os, imag 0: known cond-complex-double-loses-imaginary-part.md (`?:` on `_Complex double` keeps only the real part; that report's own reproducer is wrong at -O0 and -O1 today, and `cd q = a/(b+1.0); return k ? r : q;` is wrong at -O0). Not this function.
7. out/d4.c: inf/nan edge: tcc `1 inf nan`, i386 host `1 inf 0`. x86_64 libgcc `__divdc3(1e300,1e300,1e-300,1e-300)` gives `inf -nan` too: the i386 host's x87 excess precision differs, not a tcc fault.
9. out/g1.c g3.c e6.c e2.c g2.c (and the combos d1.c, d2.c, d3.c): operands built as `a + b*1i` (double times `_Complex int` constant): `cd x = a + b*1i` alone gives imag 0 at -O0/-O1 (hosts `2 3`, tcc `2 0`). Known complex-int-with-floating-operand-not-converted.md. With `1.0i` g1, g2, g3, e6, e2 are right at -O0. d1 = d1.f1 right + g2; d2 = e1 + e2 + e3; d3 = e4 + e5 + e6.

**Open.**  PIC path (1197, 1239) never ran: judge builds -fno-pic and refuses -mpic-data-is-text-relative. REG-pair complex source and hard-float path not reviewed. Weak: the function ran, but every wrong result found matches an open report; several programs were spoiled by the `1i` constant bug.

## `thumb_process_complex_div_hard_mop`

- hash: b289b67ab2
- status: draft
- report: complex-div-pointer-operand-wrong.md, complex-float-div-hard-divisor-in-r0-clobbered.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Emits the hard-float complex division: saves s0-s15 and the optional r9/r12, loads the four component words into s0-s3 or d0-d3, calls __divsc3/__divdc3, stores the s0,s1/d0,d1 result above the save area, restores the VFP bank and writes the result into dest.

**Needs.**
1. Every source word is read from its operand before any argument register it lives in is overwritten (R0/R1 staging).
2. Stack-relative operands (spill, param, frame address) are still addressed correctly after SP moved by res_sz+64(+8).
3. A pointer operand (needs_deref) is resolved to its real address and its imaginary half is at +element size.
4. SP is 8-byte aligned at the call, and the frame (result area above the VFP save) matches the vstr offsets 64/72/68.
5. Live VFP caller-saved registers survive (s0-s15 saved and restored).
6. The dest halves are written without one writeback clobbering a register the other still needs (R0/R1 are reused).
7. Pending flags are not needed across the call (flags_safe on SP adjustments).
8. r9/r12 are saved and restored when text_and_data_separation is set.

**Checked by.**
1. NOTHING (loop 1280-1292 loads in order through R0; divisor in r0:r1 is clobbered).
2. NOTHING by a line; tried (a1, d1/e2 etc.), no failure seen.
3. NOTHING (known report complex-div-pointer-operand-wrong.md).
4. 1277-1278 (res_sz 8/16 + 64 = 72/80, plus optional 8): 8-multiple; offsets 1306-1312 match.
5. 1278, 1314.
6. 1333 complex_pair_writeback (float); double path writes d_real then d_imag via R0/R1 (1318-1321).
7. 1277, 1322, 1330 (flags_safe).
8. 1275-1276, 1323-1324, 1331-1332.

**Tried.**
- a1.c: float/double division with 18 float params and complex args on the stack, two divisions: same.
- e2/e3: live floats across the call, complex args: same (d1.c holds the same functions but dies earlier, in big(): see below).
- b2.c, f2.c, f3.c: complex in volatile/array spill slots, large frame: same.
- k2.c: double a/(c/d): same (the float form k1.c is o0 at every level: complex-float-div-hard-divisor-in-r0-clobbered.md).
- a3, b1, c2, c4: store of complex-double division to a global: ICE (c1, c3 missed), known complex-double-division-store-to-global-ice.md.
- d2.c: arr[n-1]/b through VLA pointer: ICE, same as the pointer-operand report.
- d1/e0/e1/f1 (`arr[0]/arr[1] + arr[2]/arr[0]`, hard and soft, float and double): o0, HardFault at run time; also without the large frame. The IR feeds the FDIV result vreg to `ADD #4` and dereferences it: known complex-div-result-used-as-address.md, not this function.
- f0/h0/i0/i3/j1 (`a*b + c*a` and similar sums of two complex products): o0, wrong at -O0 and -O1, soft float too: both products are stored to the same frame slot (-O0 IR), known complex-mul-result-temp-not-held-across-widening.md (its Second way), not this function.
- a2.c (`*o = *p / *q`, float): error `mach_make_hi_half: 64-bit REG operand has invalid r1=31`, known complex-div-pointer-operand-wrong.md (its cfdiv case).

**Open.**  text_and_data_separation (1276, 1324, 1332) never ran. Condition 2 with a no-frame-pointer SP-based spill was not forced. Flags live across the call (7) not tried. Weak: the hard-float path ran, but most of the paths were passed over by simple programs.

## `fp_mop_load_arg`

- hash: 9863042256
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Loads a 32-bit `MachineOperand` (or one split 32-bit half of a 64-bit operand) into fixed argument register `target_reg`.

**Needs.**
1. 64-bit `INT64`/`FLOAT64` halves split by `fp_mop_load_double_arg` are narrowed to `INT32` / `!is_64bit` so `load_from_base` loads one word rather than a pair.
2. Each operand kind (`VFP_REG`, `REG`, `SPILL`, `PARAM_STACK`, `IMM`, `SYMBOL`, `FRAME_ADDR`, `CHAIN_REL`) loads (and dereferences when `needs_deref`) into `target_reg` without clobbering `target_reg` prematurely.
3. `MACH_OP_SPILL` loads narrow `INT8`/`INT16` `VAR` slots at their own width/signedness if integer-to-float conversion ever reaches this helper.
4. `MACH_OP_CHAIN_REL` does not receive `needs_deref == true` (double indirection).

**Checked by.**
1. `arm-thumb-fp.c:69-82`.
2. `arm-thumb-fp.c:83-157`.
3. `arm-thumb-fp.c:96` calls `tcc_machine_load_spill_slot` (32-bit word load, not `mach_load_slot`); safe today because `softfloat.c` lowers all `CVT_ITOF` (`has_itof == 0` on all ARM FPUs), NOTHING enforces narrow width if `has_itof` were enabled.
4. NOTHING checks `op->needs_deref` on `MACH_OP_CHAIN_REL` (`arm-thumb-fp.c:136-150`); relies on captured operands naming the parent frame slot directly.

**Tried.**  `out/fp_div_mop_kinds.c` (36/62 lines), `out/fp_load_all_kinds.c` (19/62 lines), `out/rev64_cdiv_double.c` (covers 64-bit split at 78-81; `same`).

**Open.**  `MACH_OP_VFP_REG` (lines 88-89) and `MACH_OP_CHAIN_REL` (138-150) were not reached directly because scalar FP ops lower in `softfloat.c` and complex locals/captures load via temps before `FDIV`.
