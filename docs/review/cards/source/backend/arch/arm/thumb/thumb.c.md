# source/backend/arch/arm/thumb/thumb.c

## `thop_emit_in`

- hash: c9f96e1716
- status: draft
- report: asm-shift-by-zero-encodes-shift-by-32.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Returns the opcode of the first variant in `table` whose features, width, registers, S-bit, shift type, PUW and immediate accept `a`; size 0 when none does.

**Needs.**
1. The variant's features are a subset of the target's.
2. A forced 16/32-bit width is honoured.
3. Every register fits its field and is architecturally allowed there.
4. Tied registers (Rdn forms) are equal.
5. SET gets a flag-setting encoding; BLOCK gets a non-setting one.
6. In an IT block a 16-bit form is not relied on to set flags.
7. The shift type is one the variant can express.
8. An immediate shift amount is normalized (right shift/rotate by 0 is no shift) and fits the shift fields.
9. The immediate is encodable; a variant with no immediate field is not given a nonzero one.
10. Raw split fields (imm2, split imm2/imm3, puw) are in range.
11. A register list holds only registers the variant can express.
12. NOT_IMPORTANT (which may pick a flag-setting 16-bit form) is passed only where the flags are dead.

**Checked by.**
1. 652
2. 658, 663
3. 669-688 (relies on each shape's constraints; many shapes have none, e.g. DSP_REG3, MUL_T16, so custom emitters or callers must check)
4. 690, 695
5. 701, 706; custom emitters do their own part (thop_mov.c: mov_reg_t1_shift_emit, mov_imm_t1_emit)
6. 711, 716, only when the caller sets in_it_block (only th_mov_reg takes it)
7. 725, 730
8. NOTHING here; compiler callers bound it (opt/flat/fusion/barrel_shift.c refuses right shift 0 and >31; index scales are limited to 0..3 in gens_fusion.c, ssa_opt_arm.c, iv_analysis.c); the inline assembler does not: report
9. 746 for shapes with an immediate; NOTHING for IMM_NONE shapes; IMM_PACK_10_11_0 has no range test
10. NOTHING (masked at 817-824)
11. 754, 759, 764; bits outside the placed width are masked, NOTHING
12. NOTHING (callers)

**Tried.**
- 8: out/sh0.c, out/idx.c same; out/asm_sh.c, out/asm_shift0.c o0 (report).
- 9, 10: out/asm_ext.c, out/asm_misc.c same (valid operands only).
- 12: out/flags.c same.

**Open.**  Custom emitters other than the two MOV ones, VFP, coprocessor, system and register-list encodings were not audited. `lsl #32` and `ldr [r,r,lsl #4]` are accepted silently (noted in the report; not judgeable). Inline asm `uxtab` was rejected by tcc as unknown (probably; the failing line was not isolated). The producers in 8 were checked by grep, not exhaustively.

## `th_shift_value_to_sr_type`

- hash: 73b252fa4f
- status: draft
- report: asm-shift-by-zero-encodes-shift-by-32.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Maps a thumb_shift type to the 2-bit SType field (LSL/NONE 0, LSR 1, ASR 2, ROR/RRX 3).

**Needs.**  1. shift.type is a valid enum value (else falls to return 0 = LSL).
2. For RRX the caller must put value 0 (ROR #0 is RRX); for LSR/ASR #32 the caller must pass value 0 or 32 (imm5 field wraps to 0).

**Checked by.**  1. thumb.c:566 default return 0 (safe fallback); callers pass enum values.
2. NOTHING in this function; callers normalise (open report asm-shift-by-zero... covers the asm path where #0 is not normalised).

**Tried.**  p1.c: shifted-operand add/xor/sub/orr/bic with LSL, LSR #7, ASR #31, ROR (rotate idiom) at all levels: same, 10/11 lines ran.

**Open.**  Whether RRX with nonzero value is reachable from codegen.

## `th_generic_op_reg_shift_with_status`

- hash: d179cf8ec5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds a 32-bit data-processing register opcode from op, registers, S flag and shift type/amount.

**Needs.**  1. rd, rn, rm <= 15.
2. shift.value fits 5 bits and is normalised for the type.
3. op fits the high halfword without overlapping rn (op<<16 | rn<<16).

**Checked by.**  1. thumb.c:580 tcc_ice.
2. NOTHING (value masked by &3 and >>2&7 silently).
3. NOTHING.

**Tried.**  p1.c never ran it: no caller found in the thumb directory besides the declaration, so it is dead code at present.

**Open.**  No live caller, so no program can reach it.

## `th_sym_t`

- hash: d320cd58a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Adds a local $t mapping symbol at the current offset.

**Needs.**  none beyond the types

**Checked by.**  caller map_sym_t skips dry run and nocode_wanted.

**Tried.**  none needed

**Open.**  Line 609 (trace) not run.

## `th_sym_d`

- hash: f80e83cb78
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Adds a local $d mapping symbol at the current offset.

**Needs.**  none beyond the types

**Checked by.**  caller map_sym_d skips dry run and nocode_wanted.

**Tried.**  none needed

**Open.**  Line 618 (trace) not run.

## `thop_feat32_subset`

- hash: 2e543f52b8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if every feature bit in sub is set in sup (32-bit sub widened to the low bits of sup).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  none needed

**Open.**  nothing

## `thop_emit`

- hash: 3198b83f38
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to thop_emit_in with the global shape table.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  none needed

**Open.**  nothing

## `thop_emit_table`

- hash: d8ea9b2d4b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Counts variants up to THOP_SHAPE_END and calls thop_emit.

**Needs.**  1. table terminated by THOP_SHAPE_END.

**Checked by.**  static tables built by TH_TABLE.

**Tried.**  none needed

**Open.**  nothing

## `thop_feats_from_mfpu`

- hash: 5d0e350584
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Maps an -mfpu name to its FPU feature set; unknown name gives an error and NONE.

**Needs.**  1. every accepted name maps to the right bits; 2. NULL/"none" gives no FP.

**Checked by.**  1. lines 193-207, each name has its own return; 2. line 191.

**Tried.**  Read all names; only fpv5-d16 / fp-armv8-full / rp2350 untested at run time (judge run did not reach 192-196, 202-208). out/t1.c (claude-opus-5-5, `.fpu fpv5-d16` directive) ran 202-203: same.

**Open.**  Whether fpv5-d16 should set vfp_dp is in the THOP_FPU_* definitions, not read.

## `thumb_resolve_features`

- hash: d149950821
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Combines the -march profile, extra bits and -mfpu into one feature set and rejects mve.fp without FP or cmse without a mainline/v8-M base.

**Needs.**  1. features are ORed, not replaced; 2. mve.fp implies an FP unit; 3. sec/sec_tt need t32 or movw_movt.

**Checked by.**  1. lines 214-217 (thop_feat_or); 2. line 219; 3. line 221.

**Tried.**  Lines 220-222 (the errors) not reached by the judge; read only.

**Open.**  Error paths not run. -mcpu is only reached through thumb_march_for_mcpu (see that card).

## `thumb_march_for_mcpu`

- hash: 904865d7ed
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Writes the -march string of an -mcpu core, keeping the +ext tail; errors on an unknown core.

**Needs.**  1. a name containing '+' as part of the core name (cortex-m0+) is matched; 2. the buffer holds the result; 3. unknown core errors.

**Checked by.**  1. NOTHING: line 242 cuts the name at the first '+', so "cortex-m0+" becomes core "cortex-m0" with tail "+" and the table entry on line 236 is dead; 2. snprintf bound by size (line 248; arm.c passes 64); 3. line 251.

**Tried.**  Ran armv8m-tcc -mcpu=cortex-m0+ : 'warning: ignoring unknown -march extension '+''. Code and features are still right (armv6-m), so only a spurious warning; no program for the judge (it takes no -mcpu), so no bug file. -mcpu=cortex-m4+nofp gives the same kind of warning (unknown ext, intended).

**Open.**  The warning with cortex-m0+ is a real defect, a warning only. Fix: test for a table match of the whole name before splitting at '+'. Long tails are cut by snprintf silently (size 64).

## `thumb_resolve_fpu`

- hash: c0f754c889
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns thop_feats_from_mfpu(mfpu) for the assembler's .fpu directive.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  out/t1.c (claude-opus-5-5): a top-level `__asm__(".fpu fpv5-d16")`, both lines ran, same.

**Open.**  nothing

## `thop_emit_error`

- hash: 7b49007a9d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to thop_emit_error_in with the global shape table; diagnostic only.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  Not reached by any program: the function has no caller in source/ (thop_emit_table calls thop_emit_error_in directly, thumb.c:836; only the declaration in thumb.h remains), so no program can run it (claude-opus-5-5).

**Open.**  nothing

## `th_packimm_10_11_0`

- hash: 6677676596
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Packs a byte offset into the S, imm10, J1, J2, imm11 fields of B.W / BL.

**Needs.**  1. J1/J2 = NOT(I XOR S); 2. offset within +-16MB (bits above 24 are dropped).

**Checked by.**  1. lines 377-378 match the ARM ARM; 2. NOTHING: neither this function nor th_patch_call (arm-thumb-emit.c:726) checks the range.

**Tried.**  Branch of about 3 KB at -O0 / -O1..-Os: same. A 16 MB branch cannot be built in the sandbox.

**Open.**  Out-of-range B.W is silently wrapped; not reachable by a judge program.

## `th_packimm_3_8_1`

- hash: 88b917a6d9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Packs a 16-bit value into i:imm4:imm3:imm8 for MOVW/MOVT/ADDW.

**Needs.**  imm < 65536 (bits above 15 ignored).

**Checked by.**  fields match; range by thop_try_imm / callers.

**Tried.**  ran, same

**Open.**  nothing

## `th_pack_const`

- hash: d87915476e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the 12-bit ThumbExpandImm encoding (i:imm3:imm8 form) of a constant, 0 when not encodable (and for 0, which is 0 too); cached.

**Needs.**  1. result decodes to imm; 2. 0 returned only for imm 0 or non-encodable; 3. cache entry matches imm.

**Checked by.**  1. lines 416-453 (checked each pattern and the rotation i=8..31, j=i-8: bit and mask are right); 2. callers test `packed==0 && imm!=0`; 3. line 412 compares imm.

**Tried.**  Read; ran ~, ~0xff000000, ~0x3fc00, 0x00ab00ab: same.

**Open.**  Line 428 not run; the cache is a static without a lock (single-threaded compiler).

## `th_encbranch_b_t3`

- hash: f5710e1982
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Packs a 20-bit halfword offset into the B<c>.W T3 fields.

**Needs.**  offset within +-1MB.

**Checked by.**  field positions right (S19, J2 18, J1 17, imm6, imm11); range: NOTHING (th_patch_call line 717).

**Tried.**  Function of ~2 KB with a conditional: same.

**Open.**  Out-of-range T3 branch wraps; not reachable with a small program.

## `th_encbranch`

- hash: 007852c4f6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the byte offset addr - pos - 4.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `th_encbranch_8`

- hash: ea8f3cdc98
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes the 8-bit conditional branch offset, ICE when out of range.

**Needs.**  range +-128 halfwords.

**Checked by.**  line 482.

**Tried.**  out/t2.c (claude-opus-5-5: short if/else, loop with continue/break; codegen emits narrow placeholder branches that th_patch_call patches): 4 of 5 lines ran (not the ICE), same.

**Open.**  Callers rely on the widened form to avoid the ICE.

## `th_encbranch_11`

- hash: 7077a48e5a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes the 11-bit B T2 offset, ICE when out of range.

**Needs.**  range +-1024 halfwords.

**Checked by.**  line 493.

**Tried.**  out/t2.c (claude-opus-5-5): 4 of 5 lines ran (not the ICE), same.

**Open.**  nothing

## `th_encbranch_20`

- hash: 71c27c38a3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the halfword offset (addr-pos-4)>>1 unchecked for the T3/T4 branch.

**Needs.**  caller checks the range.

**Checked by.**  NOTHING in this function or in th_patch_call.

**Tried.**  See th_packimm_10_11_0.

**Open.**  same as above

## `th_shift_type_to_op`

- hash: 951ff9579a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Maps a shift type to the T16 register-shift op bits (ASR 4, LSL 2, LSR 3, ROR 7).

**Needs.**  none beyond the types

**Checked by.**  trivial (values match the ARM ARM; unknown type is an ICE)

**Tried.**  out/t1.c (claude-opus-5-5: inline asm `lsls Rd, Rs` and `rors Rd, Rs`): the LSL and ROR cases ran, same (expected output stated with `// expect:`).

**Open.**  nothing

## `th_shift_imm_normalize`

- hash: f7ba2d1a72
- status: draft
- report: asm-shift-by-zero-encodes-shift-by-32.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rewrites a #0 LSR/ASR/ROR immediate shift to LSL #0 and checks the range (LSR/ASR <=32, LSL/ROR <=31).

**Needs.**  1. #0 right shift becomes LSL #0; 2. out of range rejected; 3. every encoder calls it.

**Checked by.**  1. lines 539-540, 543-544; 2. lines 536-545; 3. thop_mov.c:60 only; the other encoders are the open report.

**Tried.**  Known report covers the inline asm path.

**Open.**  Lines 540-545 not run.

## `thop_feats_from_march`

- hash: b84b0a0fe7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Turns an `-march=BASE[+ext...]` string into a thop_feat set: the base profile from a six-entry table, then each `+ext` ORed in. NULL gives armv8-m.main. An unknown base is an error. An unknown extension is a warning.
The t32-less profiles are accepted but not implemented: docs/plans/thumb1_baseline_target.md.

**Needs.**
1. The base name matches exactly (whole name, not a prefix), and an unknown one is an error.
2. Each known `+ext` sets all the bits it implies (dsp; fp, fp.dp give vfp_sp(+dp); mve gives mve_int; mve.fp gives mve_int and mve_fp; pacbti; sec; lob).
3. A set of bits that cannot exist together is not produced, or is refused later: `+dsp` on a profile with no t32 (armv6-m, armv8-m.base).
4. mve.fp is paired with an FP unit, or the caller refuses it (thumb_resolve_features checks it).
5. The extension loop ends and every byte of the string is consumed: empty `+`, `++`, trailing `+`.
6. The answer agrees with the preprocessor's `predef_march_has_dsp` (tccpp.c), which reads the same option separately.
7. Every profile in the table has the bits the code generator needs for the instructions that profile is documented to have (e.g. MULS on v6-M).

**Checked by.**
1. thumb.c:144 (strlen equal and strncmp), error at :151
2. thumb.c:160-179 (each branch sets its bits; mve.fp also needs fp16 per the commented bundle at :99, NOT set: nothing needs it yet)
3. NOTHING
4. thumb.c:219 (thumb_resolve_features)
5. thumb.c:155-184 (`plus = next`; a lone `+` gives ext_len 0 -> warning branch at :181)
6. NOTHING (predef_march_has_dsp uses a separate prefix match on the base name: "armv8-m.mainX" is an error here but the macro would be defined; harmless because the compile stops)
7. NOTHING (thumb.c:65: armv8-m.base has no `.div`; see report)

**Tried.**
- 3: `-march=armv6-m+dsp` and `-march=armv8-m.base+dsp` run on armv8m-tcc directly: accepted with no diagnostic; dsp=1 without t32 (the DSP intrinsics would be unencodable). Not judged (no judge path for -march), so no report.
- 5: `armv8-m.main+`, `armv8-m.main++dsp`, `armv7-m+dsp+bogus`: terminate, each gives one "ignoring unknown extension" warning (the empty one prints `'+'`).
- 1: `armv8-m.mainx`: error as wanted.
- 2/4: `armv8.1-m.main+mve.fp`, `armv7e-m+mve.fp`, `armv8-m.main+mve`, `armv8-m.main+fp+fp.dp`: all accepted, even without -mfpu (the default adds an FP bit somewhere else).
- 7: `int f(int a,int b){return a*b;}` with `-march=armv6-m` (also `armv8-m.base`, `-mcpu=cortex-m23`) fails at -O0 (verification: -O1/-O2 give `muls r0, r1`): "thop_emit: 'mul': no variant matched (T1: missing features: t32)" then "compiler_error: received invalid opcode". A MULS T16 entry does exist (thop_mul.c:36); `th_mul` (thop_mul.c:68-84) uses it only when rd equals a source and has no fallback when -O0 puts the result in a third register. Verification found more: `a & b`, `a << b` (-O0), `a / b`, `a * 3` (every level) fail the same way, and the armv8-m.base profile (thumb.c:65) lacks `.div` although v8-M Baseline has SDIV/UDIV. Reported: armv8m-base-v6m-codegen-refuses-basic-int-ops.md (direct armv8m-tcc runs; the judge cannot pass -march).
- the judge: m1-m3.c in out/ (`#pragma comment(option, "-march=...")`) ran only 14 of 41 lines (lines 124, 151, 156-183 not): "missed" in effect. They prove nothing.

**Open.**  The whole extension loop (156-183) cannot be reached through the judge, so it was only checked by hand with direct armv8m-tcc runs, which show no miscompile, only the v6-M/v8-M.base codegen gaps above (reported) and `+dsp` on t32-less profiles. Weak: the code hardly ran under the judge.

## `thop_emit_error_in`

- hash: f4d276b26e
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Logs diagnostic reasons why `thop_emit_in` found no matching variant and returns `{.size = 0, .opcode = 0}`.

**Needs.**
1. `table[0..n-1].shape` are valid indices into `shapes` (`< THOP_SHAPE_COUNT`).
2. `name` is non-NULL if any candidate variant fails the target feature subset check (`has_feat_mismatch`).
3. Always returns `{.size = 0, .opcode = 0}` so callers see a failed match.

**Checked by.**
1. `thumb.c:841-843` (`thop_emit_table` stops at `THOP_SHAPE_END`) and `thop_shapes_def.h` table definitions.
2. NOTHING inside `thop_emit_error_in` (line 291 passes `name` directly to `%s` in `fprintf`, unlike `thop_emit_in` which guards `name ? name : "?unknown?"`; relies on `TH_TABLE` string literals).
3. `thumb.c:365`.

**Tried.**  `out/vcvt_sp.c` (`same`, 28 of 37 lines ran) and `out/outline_cases.c` (`same`, 28 of 37 lines ran).

**Open.**  Nothing.
