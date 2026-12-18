# source/backend/arch/arm/thumb/thop_vfp.c

## `th_vdiv_f`

- hash: 67e18d758e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VDIV.F32 (sz==0) or VDIV.F64 from the table.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  h1.c (verifier, `// float-abi: hard`, all levels): `same`, 3 of 4 lines.

**Open.**  nothing

## `th_vminmaxnm_f32`

- hash: 1f396107ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VMAXNM.F32 or VMINNM.F32.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  h1.c (verifier, `// float-abi: hard`, all levels): `same`, 2 of 2 (FMIN/FMAX from @min/@max).

**Open.**  nothing

## `th_vfma_f32`

- hash: 723049be18
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VFMA/VFMS/VFNMS.F32 by kind (any other kind means VFMA).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  h1.c (verifier, `// float-abi: hard`, all levels): `same`, 3 of 3 (fmaf, -a*b+c, a*b+c).

**Open.**  nothing

## `th_vneg_f`

- hash: 729298e8cc
- status: draft
- report: asm-vfp-register-constraint-t-unknown.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VNEG.F32/F64.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  h3.c (verifier, hard float inline asm, stated output): `same`, 3 of 4 (inline asm vneg.f32, operands moved through s0/s1 with vmov). With the GCC constraint "t" on the operands (tcon.c) tcc refuses the program: asm-vfp-register-constraint-t-unknown.md (inline asm front end, not this encoder).

**Open.**  nothing

## `th_vcmp_f`

- hash: 9a30bd53c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VCMP.F32/F64.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  h3.c (verifier, hard float inline asm, stated output): `same`, 3 of 4 (inline asm vcmp.f32).

**Open.**  nothing

## `th_vpush`

- hash: ea3bb9c83a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VPUSH of the registers in the bit mask (S or D list).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  h1.c (verifier, `// float-abi: hard`, all levels): `same`, 3 of 4 (complex division saves s0-s15).

**Open.**  nothing

## `th_vpop`

- hash: 6a8ced0749
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VPOP of the registers in the bit mask.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  h1.c (verifier, `// float-abi: hard`, all levels): `same`, 3 of 4.

**Open.**  nothing

## `th_vldmstm`

- hash: 9d59937632
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds a VLDM/VSTM (IA or DB, any base) word and packs the register list through vfp_pushpop_emit.

**Needs.**
1. regs is one contiguous run, non-empty (the encoder takes first bit and popcount).
2. DB implies writeback.
3. D-register indexes < 16 / S < 32.

**Checked by.**
1. NOTHING in the function; callers pass a contiguous mask ((1u<<n)-1 in arm-thumb-call.c: th_vldmstm call; the asm parser passes the user's set).
2. NOTHING here (comment says required).
3. NOTHING (asm parser).

**Tried.**  p1.c (hard-float, inline asm vldmia r!, {d8-d10} + vstmia): same, correct; no program for non-contiguous or empty sets. h1.c (verifier, `// float-abi: hard`, all levels): `same`, 5 of 5.

**Open.**  Non-contiguous or empty register sets from inline asm were not tried; whether the asm parser rejects them was not read.

## `th_vldr`

- hash: a472c58219
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VLDR Sd/Dd,[Rn,#±off] with imm8 = |off|/4 and the U bit from the sign.

**Needs.**
1. offset multiple of 4.
2. |offset| <= 1020.
3. offset != INT_MIN.

**Checked by.**
1. NOTHING here (imm8 is masked, low bits dropped silently); arm-thumb-call.c line 1657 tests (off&3).
2. NOTHING here (& 0xff wraps); arm-thumb-call.c line 1657 tests the range; other callers pass 0.
3. NOTHING; callers pass small constants.

**Tried.**  Read all callers: constant offsets or the range-checked one; no program can reach a bad offset. h1.c (verifier, `// float-abi: hard`, all levels): `same`, 5 of 6 (struct of three floats passed in s0-s2 from the frame).

**Open.**  No source path found that passes an out-of-range offset.

## `th_vstr`

- hash: 0fd2dd6ee3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VSTR with the same imm8/U packing as th_vldr.

**Needs.**
Same as th_vldr: offset multiple of 4, |offset| <= 1020.

**Checked by.**
NOTHING here; every caller passes constants 64..72 from SP (arm-thumb-fp.c lines 1306-1312).

**Tried.**  Read callers; constants only. h1.c (verifier, `// float-abi: hard`, all levels): `same`, 6 of 6 (complex division results).

**Open.**  Nothing.

## `th_vmov_register`

- hash: 278bb80db2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VMOV Sd,Sm / Dd,Dm.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  verifier: `same`, 3 of 4 lines in h1.c and h3.c.

**Open.**  nothing

## `th_vmov_gp_sp`

- hash: 0e9fd7de83
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VMOV between a core register and an S register.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  verifier: `same`, 2 of 2 lines in h1.c and h3.c.

**Open.**  nothing

## `th_vmov_2gp_dp`

- hash: 9d94b3ea7e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VMOV between two core registers and a D register.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  h1.c (verifier, `// float-abi: hard`, all levels): `same`, 2 of 2 (double complex division).

**Open.**  nothing

## `th_vmrs`

- hash: aa09a3de56
- status: draft
- report: vmrs-apsr-nzcv-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VMRS Rt,FPSCR.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  h3.c (verifier, hard float inline asm, stated output): `same`, 2 of 2 (inline asm vmrs rN, fpscr). `vmrs APSR_nzcv, fpscr` (vmrs_nzcv.c, GNU as takes it) is refused by the parser thumb_vmrs_opcode (arm-thumb-asm.c:3139-3143): vmrs-apsr-nzcv-rejected.md; th_vmrs itself encodes Rt = 15 right (`vmrs pc, fpscr` gives eef1 fa10).

**Open.**  the parser also takes `vmrs sp, fpscr` (UNPREDICTABLE, GNU as rejects it); noted in the report.

## `th_vmsr`

- hash: 41884e1e25
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VMSR FPSCR,Rt.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  h3.c (verifier, hard float inline asm, stated output): `same`, 2 of 2 (inline asm vmsr fpscr, rN).

**Open.**  nothing

## `vfp_pack_sp`

- hash: ef1a051668
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Splits an S-register number into D=bit0, Vd=bits4:1.

**Needs.**  1. reg < 32

**Checked by.**  NOTHING (callers pass allocator S0-S31)

**Tried.**  Tried 3 hard-float programs (out/a1.c a2.c a3.c: 18 SP args, S16-S31 pressure, float<->int, big frames); all judged same.

**Open.**  DP paths never ran: target is fpv5-sp-d16 (doubles are soft), so DP encoders are unreachable by the judge.

## `vfp_pack_dp`

- hash: bc27565974
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Splits a D-register number into D=bit4, Vd=bits3:0.

**Needs.**  1. reg < 32

**Checked by.**  NOTHING

**Tried.**  No program ran it: a1-a3 (and r1-r4 (claude-opus-5-5)) never reach a DP encoding. The judge's hard-float build is -mfpu=fpv5-sp-d16: doubles are soft and DP asm mnemonics are refused ("missing features: vfp_dp").

**Open.**  unreachable: every judged ARM build lacks vfp_dp: soft (-mfloat-abi=soft) and hard (-mfpu=fpv5-sp-d16, review_pipeline.py:177; QEMU cortex-m33 has a single-precision FPU only); callers vfp_arith3_emit/vfp_arith2_emit/vmov_reg_emit/thop_vfp.c:142/207/212 take the DP branch only for a DP opcode (base bit 8); the DP variants need .feat vfp_dp (thop_shapes_def.h:1162-1215), so codegen keeps doubles soft and the asm refuses DP mnemonics ('missing features: vfp_dp'). Rework 2026-12-10: #pragma comment(option, "-mfpu=fpv5-d16") does not switch the feature set (tccpp.c:5045 tcc_set_options after target init; vcvt.f64.f32 still refused), and x86_64-tcc does not link thop_vfp.c.

## `vfp_arith3_emit`

- hash: d38542836b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds a 3-register VFP opcode, SP or DP chosen by bit 8 of base.

**Needs.**  1. base bit8 matches operand kind
2. registers in range

**Checked by.**  1. thop tables (TH_V*_SP/DP); 2. NOTHING

**Tried.**  Tried 3 hard-float programs (out/a1.c a2.c a3.c: 18 SP args, S16-S31 pressure, float<->int, big frames); all judged same.

**Open.**  DP paths never ran: target is fpv5-sp-d16 (doubles are soft), so DP encoders are unreachable by the judge.

## `vfp_arith2_emit`

- hash: 874b678502
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds a 2-register VFP opcode (vneg/vcmp), SP or DP by bit 8.

**Needs.**  1. base bit8 matches operands

**Checked by.**  1. thop tables

**Tried.**  r4.c (claude-opus-5-5): inline asm vneg.f32 and vcmp.f32 + vmrs (one register input): same (6 of 8 lines; DP 66-67 not). r2.c (two float "r" inputs) is o0: asm-vfp-input-scratch-clobbers-earlier-input.md, not this encoder.

**Open.**  DP paths never ran: target is fpv5-sp-d16 (doubles are soft), so DP encoders are unreachable by the judge.

## `vmov_reg_emit`

- hash: f07bbf787b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds VMOV Sd,Sm / Dd,Dm.

**Needs.**  1. base bit8 matches operands

**Checked by.**  1. thop tables

**Tried.**  a1-a3, r1, r4: same (6 of 8 lines; DP 84-85 not).

**Open.**  DP paths never ran: target is fpv5-sp-d16 (doubles are soft), so DP encoders are unreachable by the judge.

## `vfp_pushpop_emit`

- hash: c9445f1294
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes VPUSH/VPOP from a bitmask a->imm: first set bit and popcount (doubled for DP).

**Needs.**  1. mask bits contiguous
2. mask non-empty
3. count <= 16 (SP) / 8 (DP, imm8 holds 2*n <= 32 but arch limit 16 D regs)
4. for DP, bits index D registers

**Checked by.**  NOTHING for 1-3 (callers build contiguous ranges)

**Tried.**  Tried 3 hard-float programs (out/a1.c a2.c a3.c: 18 SP args, S16-S31 pressure, float<->int, big frames); all judged same.

**Open.**  DP paths never ran: target is fpv5-sp-d16 (doubles are soft), so DP encoders are unreachable by the judge.

## `vfp_ldst_emit`

- hash: 7f411bb936
- status: draft
- report: asm-vldr-vstr-vabs-vsqrt-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds VLDR/VSTR; U bit cleared when imm2==0; imm8 truncated by &0xff.

**Needs.**  1. imm (word offset) <= 255
2. rn is a GPR
3. imm2 is the U flag

**Checked by.**  NOTHING for 1 here: th_vldr/th_vstr mask with &0xff, so a larger offset silently wraps; callers must range-check

**Tried.**  a1-a3 did not run it. r1.c (claude-opus-5-5): HFA struct arguments (3 and 4 floats, by value and through a pointer) loaded with vldr.f32: same (7 of 8 lines; DP 142 not). r5.c (claude-opus-5-5): inline asm vldr/vstr: error, the asm parser has no vldr/vstr (asm-vldr-vstr-vabs-vsqrt-rejected.md).

**Open.**  DP paths never ran: target is fpv5-sp-d16 (doubles are soft), so DP encoders are unreachable by the judge.

## `vmov_gp_sp_emit`

- hash: ce50d9c0f6
- status: draft
- report: asm-vfp-input-scratch-clobbers-earlier-input.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds VMOV Rt,Sn / Sn,Rt: Vn:N from rn, Rt from rd, direction from imm2.

**Needs.**  1. rn S-reg <32
2. rd GPR
3. imm2 in {0,1}

**Checked by.**  NOTHING (callers)

**Tried.**  a1-a3, r1, r4: same (5 of 5 lines). r3.c / r2.c (claude-opus-5-5): two float "r" asm inputs under hard float: o0 at every level, the second input's vmov goes through a scratch that is the first input's register (asm-vfp-input-scratch-clobbers-earlier-input.md; the encoding is right, the register choice in tcc_gen_mach_load_to_reg is not).

**Open.**  DP paths never ran: target is fpv5-sp-d16 (doubles are soft), so DP encoders are unreachable by the judge.

## `vmov_2gp_dp_emit`

- hash: 4a0c1e4ccb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds VMOV Rt,Rt2,Dm / reverse.

**Needs.**  1. rm D-reg <32
2. rd, rn GPR
3. imm2 in {0,1}

**Checked by.**  NOTHING (callers)

**Tried.**  Tried 3 hard-float programs (out/a1.c a2.c a3.c: 18 SP args, S16-S31 pressure, float<->int, big frames); all judged same.

**Open.**  DP paths never ran: target is fpv5-sp-d16 (doubles are soft), so DP encoders are unreachable by the judge.

## `vcvt_fd_emit`

- hash: 3a0b901788
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Builds VCVT.F64.F32 (Dd from Sm).

**Needs.**  1. rd D-reg, rm S-reg

**Checked by.**  1. table pairing

**Tried.**  No program ran it: DP only; the judge's hard-float build is fpv5-sp-d16 and refuses vcvt.f64.f32 / vcvt.f32.f64 in asm ("missing features: vfp_dp") (claude-opus-5-5).

**Open.**  unreachable: every judged ARM build lacks vfp_dp: soft (-mfloat-abi=soft) and hard (-mfpu=fpv5-sp-d16, review_pipeline.py:177; QEMU cortex-m33 has a single-precision FPU only); only call thop_customs_def.h:104 via TH_VCVT_FD (thop_vfp.c:300, vcvt.f64.f32), emitted only by the asm parser or DP codegen; the DP variants need .feat vfp_dp (thop_shapes_def.h:1162-1215), so codegen keeps doubles soft and the asm refuses DP mnemonics ('missing features: vfp_dp'). Rework 2026-12-10: #pragma comment(option, "-mfpu=fpv5-d16") does not switch the feature set (tccpp.c:5045 tcc_set_options after target init; vcvt.f64.f32 still refused), and x86_64-tcc does not link thop_vfp.c.

## `vcvt_df_emit`

- hash: 19742cb1dd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Builds VCVT.F32.F64 (Sd from Dm).

**Needs.**  1. rd S-reg, rm D-reg

**Checked by.**  1. table pairing

**Tried.**  No program ran it: DP only; the judge's hard-float build is fpv5-sp-d16 and refuses vcvt.f64.f32 / vcvt.f32.f64 in asm ("missing features: vfp_dp") (claude-opus-5-5).

**Open.**  unreachable: every judged ARM build lacks vfp_dp: soft (-mfloat-abi=soft) and hard (-mfpu=fpv5-sp-d16, review_pipeline.py:177; QEMU cortex-m33 has a single-precision FPU only); only call thop_customs_def.h:106 via TH_VCVT_DF (thop_vfp.c:303, vcvt.f32.f64), emitted only by the asm parser or DP codegen; the DP variants need .feat vfp_dp (thop_shapes_def.h:1162-1215), so codegen keeps doubles soft and the asm refuses DP mnemonics ('missing features: vfp_dp'). Rework 2026-12-10: #pragma comment(option, "-mfpu=fpv5-d16") does not switch the feature set (tccpp.c:5045 tcc_set_options after target init; vcvt.f64.f32 still refused), and x86_64-tcc does not link thop_vfp.c.

## `vcvt_fp_int_emit`

- hash: 25b82cc776
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds VCVT between float/double and int; direction from imm!=0, signedness from imm bit0 / imm2.

**Needs.**  1. imm is 0 for int->fp, 4/5 for fp->int
2. sz from base bit 8 matches register kinds
3. imm2 only used for int->fp

**Checked by.**  1. table/callers; others NOTHING

**Tried.**  a1-a3 did not run it (float<->int conversions are calls there). r4.c (claude-opus-5-5): inline asm vcvt.s32.f32 (7.75, -3.5) and vcvt.f32.s32 (9): same (12 of 14 lines; DP 207, 212 not).

**Open.**  DP paths never ran: target is fpv5-sp-d16 (doubles are soft), so DP encoders are unreachable by the judge.

## `th_vadd_f`

- hash: 56fdc13e93
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Selects SP or DP VADD table and emits.

**Needs.**  1. sz in {0,1}

**Checked by.**  trivial

**Tried.**  n/a

**Open.**  DP paths never ran: target is fpv5-sp-d16 (doubles are soft), so DP encoders are unreachable by the judge.

## `th_vsub_f`

- hash: 397c55c7ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Selects SP or DP VSUB table and emits.

**Needs.**  1. sz in {0,1}

**Checked by.**  trivial

**Tried.**  n/a

**Open.**  DP paths never ran: target is fpv5-sp-d16 (doubles are soft), so DP encoders are unreachable by the judge.

## `th_vmul_f`

- hash: f2fbb6cc89
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Selects SP or DP VMUL table and emits.

**Needs.**  1. sz in {0,1}

**Checked by.**  trivial

**Tried.**  n/a

**Open.**  DP paths never ran: target is fpv5-sp-d16 (doubles are soft), so DP encoders are unreachable by the judge.

## `th_vcvt_fp_int`

- hash: c0c98eef81
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial two-way wrapper dispatching `is_double == 0` to `TH_VCVT_FP_INT_SP` and non-zero `is_double` to `TH_VCVT_FP_INT_DP`.

**Needs.**  None beyond the types (and `opc` width 4 checked by `THOP_SHAPE_VCVT_FP_INT_SP`/`DP`).

**Checked by.**  `thop_vfp.c:450-452` and `thumb.c:652,746` (`thop_emit_in` checks target `vfp_sp`/`vfp_dp` and 4-bit `opc`).

**Tried.**  `out/vcvt_sp.c` (`same`, 3 of 4 lines ran; line 452 verified via `armv8m-tcc -c` disassembly on `out/vcvt_dp_reg.c`).

**Open.**  Nothing.

## `th_vcvt_convert`

- hash: e5820a26e1
- status: draft
- report: asm-vcvt-half-fixed-forms-rejected.md, asm-vcvt-dp-register-halved.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Selects and emits the VFP `VCVT` opcode for register numbers `vd`, `vm` and type strings `dest_type`, `src_type`, returning `{size = 0}` if unsupported.

**Needs.**
1. All FPv5-SP conversion type pairs (`f16` half-precision and fixed-point forms) are handled or properly dispatched.
2. Double-precision register arguments `vd` (in `f64 <- f32`) and `vm` (in `f32 <- f64`) are passed unchanged as `0..15` D-register indices matching `asm_parse_vfp_regvar(t, 1)` and `vcvt_fd_emit`/`vcvt_df_emit`.
3. `dest_type` and `src_type` register widths match the caller's parsed operand register classes (`OP_VREG32` vs `OP_VREG64`).
4. `f64 <-> {s32,u32}` conversions pass `0..15` D-register index unchanged to `th_vcvt_fp_int`.

**Checked by.**
1. NOTHING (`asm-vcvt-half-fixed-forms-rejected.md`: `f16` and fixed-point forms are not recognized).
2. NOTHING (`thop_vfp.c:476,480` divide `vd / 2` and `vm / 2`, halving any D-register `>= d1`; filed as `asm-vcvt-dp-register-halved.md`).
3. NOTHING (neither `th_vcvt_convert` nor `arm-thumb-asm.c:thumb_vcvt_opcode` checks `ops[0].type`/`ops[1].type` against `s32`/`u32`/`f32`/`f64`).
4. `thop_vfp.c:462-473` (passes `vd`, `vm` unchanged; `vcvt_fp_int_emit` at lines 204-217 uses `vfp_pack_dp`).

**Tried.**  `out/vcvt_sp.c` (`same`, 10 of 17 lines ran for SP paths); `out/vcvt_dp_reg.c` (`o0`, disassembled with `armv8m-tcc -c` vs `arm-none-eabi-gcc` confirming `vcvt.f64.f32 d2, s0` -> `d1` and `vcvt.f32.f64 s0, d2` -> `d1`, while `s32.f64`/`u32.f64`/`f64.s32`/`f64.u32` encode `d9` correctly).

**Open.**  Condition 3 (`ops[i].type` not checked for mismatched S/D/GPR registers in inline asm `vcvt`); QEMU execution of DP paths (blocked because `mps2-an505` lacks DP FPU hardware).
