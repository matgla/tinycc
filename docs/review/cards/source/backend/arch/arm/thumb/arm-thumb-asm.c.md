# source/backend/arch/arm/thumb/arm-thumb-asm.c

## `constraint_priority`

- hash: 93863d672b
- status: draft
- report: asm-memory-constraints-q-and-o.md, asm-constraint-k-l-unknown.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Returns the highest priority number (3 register, 4 other) over the letters of a constraint; errors on an unknown letter.

**Needs.**
1. every letter asm_compute_constraints accepts has a case
2. letters outside the table are really invalid

**Checked by.**
1. NOTHING: K and L are accepted by asm_compute_constraints (line ~1035) but absent from the switch (703-728)
2. default: tcc_error

**Tried.**  out/k1.c ("K"(5)) and out/k2.c ("L"(5)): 'unknown constraint' at -O0, but GCC rejects both values ("impossible constraint"), so they prove nothing; out/k3.c ("K"(-1)) and out/k4.c ("L"(-5)), which GCC accepts, give the same error at every level: asm-constraint-k-l-unknown.md. out/p1-p3.c (r, I, m, =&r): same.

**Open.**  Letters w, o, V, <, > not checked (o/Q covered by open asm-memory-constraints-q-and-o.md).

## `skip_constraint_modifiers`

- hash: 13951229e4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Skips leading = & + % characters.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `asm_check_constraints`

- hash: e29f755c8d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Early statement-time check: '+'/'&' only on outputs, references valid and unique, other constraints known (via constraint_priority on a '*'/'#'-stripped copy).

**Needs.**
1. the constraint check accepts exactly what compute_constraints accepts
2. buf copy not truncated into a wrong accept

**Checked by.**
1. delegated to constraint_priority, which lacks K and L (see asm-constraint-k-l-unknown.md)
2. NOTHING: 63-char truncation of a very long constraint

**Tried.**  k3.c/k4.c exercise it (error at the statement); p1-p3.c: same.

**Open.**  Constraints longer than 63 chars not run.

## `mc_ieq`

- hash: 0b603670dd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Case-insensitive string equality.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `asm_clobber`

- hash: acd471a3f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Marks a clobbered register in clobber_regs; ignores memory/cc/flags; errors on a non-register name.

**Needs.**
1. reg in range of clobber_regs
2. name maps to a register

**Checked by.**
1. NOTHING: asm_parse_regvar also returns 0..31 for s0-s31/d0-d15, indexed into clobber_regs without a bound check here
2. line 1263

**Tried.**  p1.c (r4, cc, memory), p2.c (r5, ip, lr): same. Not run: clobber list with s/d registers.

**Open.**  NB_ASM_REGS is 16 (arm-thumb-defs.h:99), so a clobber "s16".."s31" writes past clobber_regs, and "s4"/"d4" marks r4; no program spent.

## `tcc_asm_set_fpu`

- hash: b6671438a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  ORs the named FPU's feature bits into the target set.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `asm_parse_vfp_regvar`

- hash: 3a9fa6ad71
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps an s/d register token to its number or -1.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `asm_parse_regvar`

- hash: ecd8def5e9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a register token to its number or -1.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `thumb_build_it_mask`

- hash: 168b009d18
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds the 4-bit IT mask from the 'it[tte]..' pattern and the condition's low bit.

**Needs.**
1. pattern length at most 5 with NUL terminator
2. bit positions correct

**Checked by.**
1. caller thumb_conditional_opcode copies into char[6] (pattern is a predefined mnemonic token)
2. line 1497-1513 (read through by hand: it -> 8, ite -> (!c)<<3|4)

**Tried.**  Hand check of masks.

**Open.**  none

## `thumb_token_is_known_mnemonic`

- hash: e82162237b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Range test for predefined mnemonic tokens.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `thumb_parse_condition_str`

- hash: 01719a0235
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Maps a condition name to its 4-bit code via cond_names, error if unknown.

**Needs.**
1. the whole name equals the entry

**Checked by.**
1. NOTHING: strncmp(...,2) is a prefix test, so 'eqx' is taken as eq

**Tried.**  Not run (assembler diagnostic only, no miscompile).

**Open.**  Whether the tokenizer can deliver such a name here.

## `asm_parse_optional_shift`

- hash: bc6cc09477
- status: draft
- report: asm-shift-by-zero-encodes-shift-by-32.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses an optional shift keyword and operand into a thumb_shift.

**Needs.**
1. a shift operand that is neither immediate nor register is not silently dropped

**Checked by.**
1. NOTHING: falls through with shift.mode 0

**Tried.**  p1.c (`lsl #2`): same; shift-by-zero is open report asm-shift-by-zero-encodes-shift-by-32.md.

**Open.**  Operand type other than imm/reg after the keyword.

## `thumb_conditional_opcode`

- hash: 03207ae8bc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Emits an IT instruction for an itXXX mnemonic whose condition is the next token and sets thumb_conditional_scope.

**Needs.**
1. it_str fits char[6]
2. condition token valid

**Checked by.**
1. mnemonic tokens are predefined, max 5 chars
2. thumb_parse_condition_str

**Tried.**  p1.c (ite eq), p2.c (it mi): same.

**Open.**  nothing

## `process_operands`

- hash: 69cedac835
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses comma separated operands up to max_operands.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `thumb_determine_flags_behaviour`

- hash: 7a18bd4278
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Chooses flag behaviour (SET, NOT_IMPORTANT in IT, BLOCK) from the token and IT scope.

**Needs.**
1. scope tracks the real IT block length

**Checked by.**
1. NOTHING: thumb_conditional_scope is set to strlen of the mnemonic, checked elsewhere

**Tried.**  p1.c, p2.c (conditional mov/rsb inside IT, adds/subs outside): same.

**Open.**  Scope reset at the end of IT block not read.

## `thumb_math_opcode`

- hash: faf690c7b1
- status: draft
- report: asm-math-opcode-operand-kind-unchecked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses four operands and encodes mla/mls/smlal/smull/umlal/umaal/umull via th_*.

**Needs.**  1. at least four operands parsed
2. all four operands are registers (reg is only set for registers)
3. register-field mapping RdLo/RdHi per th_* matches the asm order

**Checked by.**  1. line 3484 (expect error). 2. NOTHING. 3. thop_mul.c th_smull etc. take (rdlo, rdhi, rn, rm) = asm order.

**Tried.**  `mla r0,r1,r2,#5` assembles as `mla r0,r1,r2,r5`; `umull r0,r1,r2,#3` as `...r3` (objdump). Judged t2.c (valid umull/movt) 'same'. Bug file written. (Verification: `reg` is not uninitialised for an immediate, it shares a union with `e`, so it is the immediate's low byte: `#17` gives r1.)

**Open.**  Operand list > 4 operands silently stops at 4 (process_operands); register limits (sp/pc) left to table.

## `thumb_movt_opcode`

- hash: 7090eac5e5
- status: draft
- report: asm-math-opcode-operand-kind-unchecked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses two operands and encodes MOVT Rd, #imm16.

**Needs.**  1. two operands parsed
2. ops[0] is a register
3. ops[1] is an immediate (e.v valid), <= 0xffff

**Checked by.**  1. line 3516. 2. NOTHING. 3. imm range: th_movt table / thumb_emit_opcode error (tested `#0x12345` rejected); immediate-ness NOTHING.

**Tried.**  `movt r0, r1` rejected only because uninitialised e.v is out of range (not guaranteed). `movt r0,#0x12345` rejected correctly. t2.c 'same'.

**Open.**  Symbolic immediate (`:upper16:`) goes through parse_operand returning false -> 'two operands' error; not examined.

## `thumb_parse_special_register_mask`

- hash: 1ac94b738d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a special-register token's text suffix (_nzcvqg/_nzcvq/_g) to the MSR mask field, default 0x2.

**Needs.**  1. suffix test order from most to least specific
2. only meaningful for APSR; other registers ignore the mask

**Checked by.**  1. longest first at 3647/3651/3655. 2. th_msr/table; no test here.

**Tried.**  out/t3.c (verification: `msr APSR_nzcvq`, `msr APSR`, `mrs ... apsr`, stated output): 'same', 11 of 13 lines.

**Open.**  Plain `apsr` gets mask 0x2 (nzcvq) which equals GAS APSR_nzcvq; `_nzcvqg` check happens before `_nzcvq`; buffer truncation at 63 chars harmless.

## `thumb_mrs_opcode`

- hash: 1a6a697e45
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses `mrs Rd, specreg` and encodes it.

**Needs.**  1. first operand is a register
2. the special register is known (0xff otherwise)

**Checked by.**  1. NOTHING (op.reg uninitialised for non-register). 2. th_mrs table / thumb_emit_opcode if 0xff is invalid.

**Tried.**  Ran under t2.c (all 7 lines, no mrs in it though counted by shared lines); no invalid case tried.

**Open.**  op.reg of an immediate first operand not probed; same class as math_opcode bug; low value.

## `thumb_msr_opcode`

- hash: 9632a531d7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses `msr specreg, Rn` and encodes it with the mask for APSR variants.

**Needs.**  1. special register known
2. second operand is a register

**Checked by.**  1. th_msr table. 2. NOTHING.

**Tried.**  out/t3.c (verification): 'same', 9 of 9 lines.

**Open.**  Same unchecked operand kind as math_opcode; not probed.

## `thumb_control_opcode`

- hash: 7a1c750b95
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Encodes nop/sev/wfe/wfi/yield, 32-bit with `.w`.

**Needs.**  1. token is one of the five (caller guarantees)

**Checked by.**  1. arm-thumb-asm.c:4371-4376 case labels in the caller.

**Tried.**  out/t3.c (verification: nop, nop.w, yield, sev): 'same', 11 of 16 lines.

**Open.**  wfe/wfi not run.

## `thumb_data_processing_opcode`

- hash: 31d7658451
- status: draft
- report: asm-teq-register-form-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Parses 2 or 3 operands (duplicating the destination for 2), an optional shift, and emits the encoding chosen by thumb_generate_opcode_for_data_processing (or adr for `add Rd, pc, #imm`).

**Needs.**  1. at least two operands
2. ops[0] is a register (expect() is fatal)
3. ops[2] kind matches the encoder picked (imm vs reg) for every token
4. 2-operand form only valid for tokens with implicit destination (cmp/tst/mov... use ops[1],ops[2] after the copy)
5. `add Rd, pc, #imm` third operand immediate

**Checked by.**  1. line 3717. 2. 3732 (error via expect, fatal). 3. only partly: tst, cmp, cmn, add, sub test the kind; teq (2341) does NOT: NOTHING -> bug file. 4. the copy at 3724 makes `cmp r0, r1` read ops[1]/ops[2] correctly. 5. 3741.

**Tried.**  `teq r0, r1` rejected (judged t1.c: error). `teq r0,#5` ok. Other tokens (bfc, sxtb with imm) share the unchecked-kind class.

**Open.**  mvn/mov with three operands, `clz` 3-op form (ops[1],ops[2] used, ops[0] checked loosely) not probed; `bfc` check uses && instead of ||.

## `thumb_process_control`

- hash: d6a46bee22
- status: draft
- report: asm-math-opcode-operand-kind-unchecked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses a single immediate and encodes svc/bkpt/udf.

**Needs.**  1. exactly one operand, an immediate
2. imm fits (svc/bkpt 8 bits, udf 16 bits)
3. token is one of three (opcode initialised)

**Checked by.**  1. 3884. 2. svc/bkpt: table range check plus thumb_emit_opcode (tested `svc #256`, `bkpt #300` rejected); udf: NOTHING (`udf #70000` emits udf.w #0x1170). 3. caller 4271-4274.

**Tried.**  `udf #70000` assembled with truncation (objdump). Included in bug file.

**Open.**  Negative immediates (OP_IM8N) accepted by the type test, value passed as uint32.

## `thumb_process_generic_data_op`

- hash: 5a9b5c110a
- status: draft
- report: asm-math-opcode-operand-kind-unchecked.md, asm-shift-by-zero-encodes-shift-by-32.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Picks the immediate or register encoder for a 3-operand ALU instruction and chooses 16/32-bit encoding from IT scope, S-suffix and `.w`.

**Needs.**
1. ops[2] is an immediate or a register (nb_ops==3, ops[1] a register).
2. An immediate fits 32 bits (v is passed on as int).
3. S-variant in an IT block / non-S outside one must use the 32-bit form.
4. `.w` is honoured.

**Checked by.**
1. 1947/1950 test the kind; anything else returns {0,0} -> thumb_emit_opcode error. ops[1] kind: NOTHING (caller).
2. NOTHING: `add r0,r1,#0x100000001` assembles as `add.w r0,r1,#1` (objdump).
3. 1954-1955 (checked on `addseq` in IT: 32-bit eb11).
4. 1954 for the register form only; the immediate form passes ENFORCE_ENCODING_NONE (1946-1948), so `adds.w r0,r1,#1` came out 32-bit only because the encoder needs it - size not forced.

**Tried.**  Negative immediates (-1 -> modified constant 0xffffffff, correct), IT + S register form, `.w` on register form. out/asm_ops.c (`add %0,%1,#5`, `adds`, `sub.w`; opus verification): same, immediate path ran (5 of 11 lines).

**Open.**  Truncation at 2 is an invalid-input acceptance, not provable as a miscompile of a valid program; the immediate-form `.w` was not tested where a 16-bit form exists (`add.w r0,r0,#1`).

## `thumb_cps_opcode`

- hash: 8c439451ff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses the i/f flags of cpsid/cpsie from the current token string and emits CPS.

**Needs.**
1. The current token is a name made of i/f letters.
2. At least one flag is given.

**Checked by.**
1. NOTHING: `strchr(target,'i')` on any token; `cpsid I` errors only because the token is left over; `cpsid ifx` would also set both.
2. NOTHING: `cpsid` alone emits `cpsid` with no flags (b670).

**Tried.**  cpsid i, cpsie f, cpsid if, `cpsid` + newline, `cpsid ; nop`: all encode as listed.  out/asm_ops.c `cpsid i` / `cpsie i`: same (11 of 12 lines). `cpsid 1` (invalid gas input) segfaults armv8m-tcc (opus, run by hand): the same get_tok_str(tok, NULL) hazard as asm-barrier-numeric-option-segfault.md.

**Open.**  `cpsid 1` crashes (invalid input, so a crash instead of an error; noted in asm-barrier-numeric-option-segfault.md).

## `thumb_synchronization_barrier_opcode`

- hash: b2701982a8
- status: draft
- report: asm-barrier-numeric-option-segfault.md, asm-barrier-option-ish-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Consumes an optional `sy` and emits DMB or ISB with option 0xf.

**Needs.**
1. The token after the mnemonic is a name token (get_tok_str with NULL cv).
2. Any option other than full-system is parsed and encoded.
3. `op` is set (token is dmb or isb).

**Checked by.**
1. NOTHING -> NEW bug: `isb 15` segfaults (asm-barrier-numeric-option-segfault.md).
2. NOTHING -> NEW bug: `dmb ish` rejected (asm-barrier-option-ish-rejected.md).
3. The only caller passes dmb/isb (arm-thumb-asm.c:4297-4299).

**Tried.**  isb/dmb with no operand, `sy`, `SY` fine. out/asm_ops.c `dmb sy`, `isb`: same (14 of 14 lines).

**Open.**  nothing

## `thumb_dsb_opcode`

- hash: bd4d8653bc
- status: draft
- report: asm-barrier-numeric-option-segfault.md, asm-barrier-option-ish-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Consumes an optional `sy` and emits DSB with option 0xf.

**Needs.**
1. The operand token is a name token.
2. Non-sy options are parsed.

**Checked by.**
1. NOTHING: `dsb 15` segfaults (same defect as the isb one; verified by running armv8m-tcc on `dsb 15`).
2. NOTHING: `dsb ishst` rejected.

**Tried.**  `dsb sy`, bare `dsb`. out/asm_ops.c `dsb sy`: same (7 of 7 lines).

**Open.**  nothing

## `thumb_adr_opcode`

- hash: 9e743fc9ff
- status: draft
- report: asm-backward-adr-ldr-label-addend-dropped.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Assembles `adr Rd, expr`: a PC-relative offset when the symbol is defined here, otherwise a relocation.

**Needs.**
1. The offset to a local symbol includes the expression addend.
2. The offset is word-aligned-PC based.
3. Relocation path forces 32-bit.

**Checked by.**
1. NOTHING: open report (addend dropped, 2042).
2. 2041-2042 uses ind&-4 and -4.
3. 2048.

**Tried.**  Not re-derived, per the report. out/asm_ops.c `adr r1, 1b` (backward label, no addend): same (16 of 18 lines).

**Open.**  Forward-label addend on the relocation path (jump_addr = e.v) not checked against the relocation addend.

## `thumb_single_memory_transfer_literal_opcode`

- hash: 9d3747cba2
- status: draft
- report: asm-backward-adr-ldr-label-addend-dropped.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Assembles a literal-pool style `ldr* Rt, label` as a PC-relative load, choosing U bit by sign.

**Needs.**
1. Offset includes the addend (same as adr).
2. Negative offsets flip U and negate.
3. ldrd uses PC8 reloc, others PC12.

**Checked by.**
1. NOTHING: open report.
2. 2397-2401.
3. 2385-2392.

**Tried.**  Not re-derived, per the report. out/asm_ops.c `ldr r0, 1b`: same (17 of 36 lines).

**Open.**  Mixed-section (undefined symbol) `ldrd` with e.v addend not tried.

## `thumb_block_memory_transfer_opcode`

- hash: e152b62b79
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses `ldm/stm{ia,db,fd,ea} Rn{!}, {list}` and emits the matching encoder.

**Needs.**
1. Both operands parsed (ops[1] initialised).
2. ops[0] register, ops[1] register set.
3. Token maps to a case.

**Checked by.**
1. NOTHING: `ops` is not zeroed; if the `,` is missing ops[1].type is read uninitialised (2871-2882). It usually just errors with 'register set expected' unless stack garbage equals OP_REGSET32 - not provable.
2. 2877-2885.
3. Caller list 4350-4356.

**Tried.**  Not run through the judge. out/asm_ops.c `ldm %1, {r4, r5}`, `stmia %1!, {r4}`: same (21 of 29 lines).

**Open.**  Missing-comma input with garbage stack (`ldm r0!` ) reading uninitialised ops[1].

## `thumb_pushpop_opcode`

- hash: bdd53b35b5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses a register list and emits PUSH/POP, using the single-register LDR/STR forms for `.w`.

**Needs.**
1. The operand is a general register set (OP_REGSET32).
2. `.w` with one register uses T3 (incl. PC).
3. Non-wide goes through th_push/th_pop.

**Checked by.**
1. NOTHING: `push {s0}` assembles as `push {r0}`, `push r0` as empty list (objdump b401); invalid input accepted.
2. NOTHING for PC: `pop.w {pc}` assembles `ldmia.w sp!,{pc}` (e8bd 8000), a one-register LDM = UNPREDICTABLE; gas gives `ldr.w pc,[sp],#4`. Line 2926 excludes PC.
3. thop_block.c:57-79.

**Tried.**  Objdump of pop {pc}, push.w {lr}, push.w {r8}, pop.w {pc}. out/asm_ops.c `push {r4, r5}` / `pop {r4, r5}`: same (14 of 19 lines).

**Open.**  `pop.w {pc}` runs on hardware in practice; not provable as a miscompile with the judge.

## `thumb_vpushvpop_opcode`

- hash: 750833a9ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses a VFP register list and emits VPUSH/VPOP single or double.

**Needs.**
1. The operand is a VFP register set.
2. Single/double chosen from the set type.

**Checked by.**
1. NOTHING: `vpush {r4}` assembles as `vpush {s4}` (ed2d 2a01).
2. 2946.

**Tried.**  vpush {s16-s31}, vpop {s30,s31}, mixed s/d (rejected in parse_operand) are correct. out/asm_vfp.c `vpush/vpop {s16, s17}`: same (10 of 11 lines).

**Open.**  Invalid-input acceptance only.

## `thumb_vldmstm_opcode`

- hash: 2eb734dd07
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses vldm/vstm{ia,db} Rn{!}, {list} and emits it.

**Needs.**
1. Base is a register, list is a VFP set.
2. DB requires writeback.
3. Base register fits 4 bits.

**Checked by.**
1. 2971-2974.
2. 2977.
3. th_vldmstm masks rn & 0xf; the operand is a register so already <16.

**Tried.**  vstmdb r1!,{s16-s31}, vldm r0,{d0-d3}, vldmia r0!,{s0}: correct encodings. out/asm_vfp.c `vldmia`/`vstmia`: same (13 of 18 lines).

**Open.**  nothing

## `thumb_vfp_size_from_token_str`

- hash: 06647ac085
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when the mnemonic string contains `.f64`.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  - out/asm_vfp.c: same (2 of 2 lines).

**Open.**  nothing

## `thumb_vfp_expect_operand`

- hash: 3498b0ba7c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Errors if operand type is not the s/d register kind for the size.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  - out/asm_vfp.c: same (5 of 6 lines).

**Open.**  nothing

## `thumb_vfp_arith_opcode`

- hash: bc2939625a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses `vadd/vsub/vmul/vdiv/vneg` operands and emits the VFP encoding.

**Needs.**
1. Operand count matches.
2. Operand kinds match size.
3. Size from the mnemonic string.

**Checked by.**
1. 3012.
2. 3017-3022.
3. 3008 strstr .f64.

**Tried.**  vadd.f32, vneg.f32, vdiv.f32 s31, extra operand rejected; vsub.f64 rejected only for missing -mfpu. out/asm_vfp.c `vadd.f32`, `vneg.f32`: same (19 of 26 lines).

**Open.**  nothing

## `asm_gen_code`

- hash: 36fbbd167c
- status: draft
- report: asm-output-narrow-lvalue-stored-as-word.md
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: reports

**Says.**  Generates the prolog (callee-saved register save and ordered operand loads) and epilog (output store-back and register restore) for an inline asm statement, writing Thumb-2 machine code into the output stream.

**Needs.**
1. Every callee-saved register touched by an operand, including the high half of a register pair (`op->reg_pair`), must appear in `saved_regset` so it is saved and restored.
2. The prolog load sequence must not emit a load whose destination is still read by another pending load (parallel-move correctness).
3. Any temporary stack push made to break a permutation cycle must be reflected in `asm_save_sp_bias` for the duration it is active, so that SP-relative frame accesses emitted between the push and pop use the correct bias.
4. The load graph must record all register dependencies, including the high half of a source register pair, as blocking sources.
5. A memory operand whose address has been moved into an assigned `op->reg` must have that address-register dependency represented in the load graph.
6. No stale machine-cache equivalence (e.g. a false register-equality left by a prior IT block) may exist when the prolog loads are emitted.
7. Machine caches must be reset before the epilog stores outputs.
8. An output whose IR home is a callee-saved register in `saved_regset` must be written into the correct save slot so the restore preserves the new value.
9. The save-slot formula at line 669 must match the actual stack layout (no untracked pushes active).
10. An output store must use the lvalue's own width, not always a 32-bit word.
11. The epilog must not inherit a Thumb IT conditional scope left by the user's inline-asm body.
12. A `VT_LLOCAL` output with `!op->is_memory` must load the pointer from the correct frame slot and store through it.

**Checked by.**
1. NOTHING (lines 430–435 mark only `op->reg`; no corresponding mark for `op->reg + 1` when `op->reg_pair` is true).
2. L532–552, L595–608 (the parallel-move sequencing loop and cycle-break).
3. NOTHING (line 451 sets `asm_save_sp_bias` only for the initial callee-saved save; the cycle-break push at 601–602 does not update it).
4. NOTHING (line 517 records only `probe.u.reg.r0` as `src_reg`; the high half of a pair source is never recorded).
5. NOTHING (line 517 sets `src_reg = -1` for memory operands; the assigned address register is not tracked as a dependency).
6. NOTHING (no cache reset before the prolog load loop at 478–580).
7. L618–620 (`tcc_gen_machine_imm_cache_reset`, `tcc_gen_machine_mov_equiv_reset`, `tcc_gen_machine_strldr_cache_reset`).
8. L663–672 (the code attempts the save-slot store, but its correctness depends on condition 9).
9. NOTHING (line 669 computes the slot assuming no additional stack movement occurred).
10. NOTHING (no width check; the store path at 674 delegates to `tcc_gen_mach_store_from_reg` with whatever `btype` the IR operand carries).
11. NOTHING (no clearing of `thumb_conditional_scope` before the epilog).
12. `source/backend/arch/arm/thumb/arm-thumb-asm.c: asm_operand_irop` (the helper resolves the frame slot; the caller guarantees the SValue is correctly formed).

**Tried.**
1. `r2_3.c` ran the 64-bit pair load path (lines 574–577) in both loop-1 and loop-2 verdicts, but the C expression only used the low half, so the high half's absence from `saved_regset` was not observable. No report shows it broken.
2. No program reached lines 595–608; the cycle-break code was never exercised in any verdict.
3. No program produced a load graph where a pair high half was a source dependency.
4. No program reached lines 491–493 or 498–500 (memory operand with assigned `op->reg`).
5. No program tested a stale cache before prolog loads.
6. `r1_4.c` and `r2_4.c` hit this: both show a `o0` verdict with incorrect narrow-lvalue store results (e.g. `2 65408` instead of `32514 32640`). Report: `asm-output-narrow-lvalue-stored-as-word.md`.
7. No program tested an IT scope leaking into the epilog.

**Open.**  Conditions 1, 2, 3, 4, 5, 6, 9, 11 were not reached by any program in this pack; their correctness is untested. The reviewer's analysis identifies specific C shapes that would exercise each (forced register permutation for 2–3, 64-bit constant with observable high half for 1, clobbered memory base for 5, IT block in asm body for 11), but none were produced by the generated programs. The save-slot formula (condition 9) is correct only in the absence of cycle-break pushes; no combination of cycle-break and saved-register output home was tested. The narrow-lvalue bug (condition 10) is covered by `asm-output-narrow-lvalue-stored-as-word.md`.

## `thumb_single_memory_transfer_opcode`

- hash: 143282d546
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Parses a Thumb-2 single memory-transfer instruction (load, store, acquire/release, exclusive-access) from an inline-assembly token stream and emits the corresponding 16-bit or 32-bit opcode bytes into the text section.

**Needs.**
1. The destination operand must be a register.
2. At least two operands must be present (a comma must follow the first).
3. The base operand inside brackets must be a register.
4. For two-register mnemonics (`ldrd`, `strd`, `strex`, `strexb`, `strexh`, `stlex`, `stlexb`, `stlexh`), the second parsed operand (`op2reg`) must be a register.
5. A register used as an offset must not be PC.
6. For a literal load referencing a symbol defined in the current section, the expression's addend must reach the computed PC-relative offset.
7. For a bracketed offset containing a symbol, the symbol must not be silently discarded and encoded as an immediate equal to its addend alone.

**Checked by.**
1. L2525 (`thumb_operand_is_register(ops[0].type)`)
2. L2529 (`tok != ','` → expect)
3. L2591 (`thumb_operand_is_register(ops[1].type)`)
4. NOTHING
5. L2613 (`ops[2].reg == R_PC` → expect)
6. NOTHING
7. NOTHING

**Tried.**
- 4: r2_1.c hit (unclean: hosts disagree). No report in this pack explains it. r3_2.c exercised lines 2537–2538 without breaking (`same`, 71/229 lines).
- 6: r3_3.c hit (unclean: hosts disagree). No report in this pack explains it; the open report `asm-backward-adr-ldr-label-addend-dropped.md` names this path but is not from this pack. r4_4.c exercised line 2586–2587 (the literal helper call) without breaking (`same`, 67/229 lines).
- 7: r2_4.c hit (unclean: hosts disagree). No report in this pack explains it.

**Open.** INCOMPLETE: hits r2_1, r2_3, r2_4, r3_3, r2_6, and r4_1 are present but no report of this pack explains any of them. The paths for acquire/release mnemonics ignoring parsed offsets (r2_3), condition-suffixed load/store discarding the condition (r2_6), and post-index/writeback handling (r4_1) were exercised by programs that produced behavioral differences, but no report in this pack identifies or explains these defects.

## `asm_compute_constraints`

- hash: f4e04156d1
- status: draft
- report: asm-input-int64-register-value-loses-high-word.md
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: reports

**Says.** Assigns registers to inline-asm operands sorted by constraint priority, allocates register pairs for 64-bit operands, and computes an auxiliary output register for storing outputs through pointer locals.

**Needs.**
1. `nb_operands` does not exceed `MAX_ASM_OPERANDS`.
2. Each operand's constraint string contains only letters recognized by both `constraint_priority` and the allocation switch.
3. A reference constraint (`0`–`9` or `[id]`) points to a lower-indexed input operand, not an output.
4. No operand is referenced by more than one reference constraint.
5. `clobber_regs` and `reserved_regs` have at least `NB_ASM_REGS` elements.
6. A 64-bit output with a matching 64-bit constant input receives a register pair and the pair is preserved for the downstream store-back.
7. A memory operand whose base register is clobbered or allocated to an output gets its address materialized into a different register.
8. `out_reg` does not conflict with registers still needed for address materialization.
9. A register variable's requested register is not already allocated.

**Checked by.**
1. caller `source/frontend/tccasm.c: tcc_asm_emit_inline` (constructs operands within `MAX_ASM_OPERANDS`).
2. `L727` (`constraint_priority` errors on unknown letters) and `L1093–1096` (allocation switch errors on unknown letters); however `K` and `L` appear in the allocation switch but not in `constraint_priority`, so the two checks disagree.
3. `L858–859`.
4. `L862`.
5. NOTHING.
6. `L975–995` allocates the pair and `L1021–1030` sets `op->reg_pair`, but `L1026` clears `op->is_llong`; the downstream store-back in `asm_gen_code` does not use `reg_pair`.
7. `L1067` checks only `clobber_regs[base]`; it does NOT check `regs_allocated[base] & REG_OUT_MASK`.
8. NOTHING.
9. `L942–943`.

**Tried.**
5. `r2_4.c` (64 lines ran), `r2_5.c` (78–89 lines ran), `r1_2.c` (80 lines ran) all passed with valid operand counts; no bounds violation observed.
6. `r2_6.c` hit the pair-allocation path and produced wrong code at `-O0`; the report `asm-input-int64-register-value-loses-high-word.md` explains the miscompile (the output store-back is narrowed to one word because `is_llong` is cleared at line 1026).
7. No valid program reached this path. `r1_4.c` targeted it but was rejected for an invalid mnemonic form.
8. No valid program reached this path.

**Open.** The memory-base-clobbered-by-output condition (Need 7) was never tested by a valid program; the existing report `asm-mem-base-clobbered-by-non-early-b-output.md` describes the missing check at line 1067 but no program in this pack confirmed it. The `out_reg` conflict with input address registers (Need 8) was not tested. The `K`/`L` constraint inconsistency (Need 2) was not tested by a valid program. The `"Q"` memory constraint path (line 1061 excludes it from materialization) was not tested. Multiple-output write-back ordering was not tested. The downstream `asm_gen_code` store-back behavior is not visible in this pack's line counts; the report identifies the bug at line 1026 within this function but the full store-back logic lives in a separate function whose coverage is not measured here.

## `parse_operand`

- hash: 646e9b13eb
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: reports

**Says.** It parses one operand token from an ARM/Thumb inline-asm token stream and writes the classified result (register, register set, coprocessor register, VFP register, or immediate) into the caller's Operand struct, returning true on success or false for shift mnemonics and symbolic expressions.

**Needs.**
1. The token stream must contain valid ARM/Thumb operand syntax appropriate to the instruction being assembled.
2. For register-set parsing: every token inside `{…}` must resolve to a valid register number.
3. For register-set parsing: all members of a set must be the same register type (core, single-precision VFP, or double-precision VFP).
4. For register-set parsing: the resulting regset must not be empty.
5. For register-range parsing (`{rA-rB}`): the start register must not exceed the end register, or the range must be normalized.
6. For register-range parsing: a range must have a second endpoint after the `-`.
7. For immediate parsing: the expression must not contain a symbol reference for the result to be a valid immediate.
8. Shift mnemonics (rrx, asl, lsl, asr, lsr, ror) must not be consumed as ordinary operands.

**Checked by.**
1. `arm-thumb-asm.c: thumb_data_processing_opcode`, `arm-thumb-asm.c: thumb_single_memory_transfer_opcode`, `arm-thumb-asm.c: thumb_block_memory_transfer_opcode`, `arm-thumb-asm.c: thumb_pushpop_opcode`, `arm-thumb-asm.c: thumb_vpushvpop_opcode` (instruction handlers select the ARM target and invoke parse_operand only when assembling ARM mnemonics).
2. L1369 (`expect("register")` fires on invalid register token).
3. L1380 (`tcc_error("mixed register types in register set")`).
4. L1411 (`tcc_error("empty register list is not supported")`).
5. NOTHING.
6. NOTHING.
7. L1482–1490 (`return false` when `op->e.sym` is non-null).
8. L1341–1344 (`return false` for shift mnemonic tokens).

**Tried.** For needs 5 and 6: programs r1_1, r1_2, r2_1, r2_2 attempted descending (`{r7-r4}`) and incomplete (`{r4-}`) register ranges but were rejected by the host compiler (x86 target: "unknown register name 'r4'", "unknown token in expression") before the ARM parser was reached. Revised programs r1_1, r1_2, r2_1, r2_2 (verdict: same) ran 28 of 90 lines but did not enter the register-set parsing block (lines 1349–1361, 1365, 1368–1371, 1374–1382, 1385–1386, 1389–1395, 1399, 1402–1411, 1414, 1418–1421 were not executed). No program produced a hit or a report for this function.

**Open.** The descending-range and incomplete-range paths (needs 5, 6) were never entered by any program; the VFP register-set paths, coprocessor paths, symbolic-operand paths, and shift-mnemonic rejection path were also not entered. The reviewer's analysis identifies these as real target properties but no ARM-target program was successfully compiled and run.

## `asm_opcode`

- hash: 10383eb76f
- status: draft
- report: thumb-asm-three-operand-mov-not-rejected.md
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Dispatches a Thumb-2 instruction token to the appropriate encoding helper after stripping condition-code and width-qualifier suffixes, handling GAS aliases (bhs/blo), IT blocks, VFP instructions, and all data-processing, branch, memory-transfer, and system instructions.

**Needs.**
1. The token must correspond to a known instruction mnemonic or a recognized alias/suffix form.
2. Suffix parsing must not mis-split a valid mnemonic that ends in condition-like text when a width qualifier is present (e.g. `smlal.w` must not become base `sml` + condition `al`).
3. Branch target expressions must propagate all constant addends into the emitted offset or relocation addend.
4. Data-processing and math instruction operands must have the correct type (register where the instruction requires a register); a three-operand `mov` must be rejected.
5. Immediate shift and rotate amounts must be normalized per Thumb semantics (shift by 0 must not become shift by 32 or `rrx`).

**Checked by.**
1. L4414–4420 (default case prints unknown token and calls `expect("known instruction")`); the switch cases at L4211–4413 guarantee known tokens dispatch to the correct helper.
2. NOTHING (L1751 `thumb_token_is_known_mnemonic` protects only exact predefined mnemonic tokens, not suffixed forms like `smlal.w`).
3. NOTHING (`greloca` calls at L3958, L3963, L3968 pass addend 0, discarding `e.v`).
4. L3732 checks `ops[0].type != OP_REG32`; NOTHING for ops[1]/ops[2] register-kind validation in math and data-processing paths.
5. NOTHING (no visible normalization in the shown code; depends on `th_shift_imm_normalize` which is not in the pack).

**Tried.**
- Condition 2: No program tried a width-qualified mnemonic such as `smlal.w`. r2_1, r2_2, r2_4, r2_6 ran 48 of 109 lines of `asm_opcode` (same verdict) without exercising the suffix parser on suffixed valid mnemonics.
- Condition 3: No program tried `b label+N` or `cbz r, label+N` with a constant addend. The open reports `asm-cbz-forward-label-addend-dropped.md` and the branch-addend path in the reviewer's analysis remain untested.
- Condition 4: r1_2 (second batch) produced o0 (host `5 -3`, tcc `9 4`) — explained by `thumb-asm-three-operand-mov-not-rejected.md` in this pack. The math operand-kind issue (`mla r, r, #4`) was not tested.
- Condition 5: No program tried `lsr #0`, `asr #0`, or `ror #0`.

**Open.** The suffix mis-splitting of width-qualified mnemonics (condition 2), branch addend propagation (condition 3), math operand-kind validation (part of condition 4), and shift normalization (condition 5) were not exercised by any program; these are listed as NOTHING above. The correctness of `thumb_conditional_scope` tracking was tested (r2_1–r2_4, r2_6 ran IT-block paths, same verdict) and the reviewer's analysis concludes the decrement-before-dispatch structure is self-consistent for normal IT blocks. The `adr` forward-label defect was hit (r2_5, o0) and is explained by `thumb-adr-forward-label-wrong-pc-immediate.md` in this pack.

## `asm_sym_here`

- hash: 3612b39167
- status: draft
- report: asm-backward-adr-ldr-label-addend-dropped.md, thumb-adr-forward-label-wrong-pc-immediate.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when esym is defined in the current text section (and, with split-by-function pending, at or after the current function's start), so a branch/adr to it can be resolved without a relocation; else 0.

**Needs.**
1. esym is non-null and defined in cur_text_section (st_shndx matches).
2. With text_split_pending, a symbol before split_func_start gets a section of its own, so it answers 0; the Thumb bit of st_value must not matter.
3. The caller adds the expression addend itself (not this function).

**Checked by.**
1. line 109.
2. lines 111-112 (st_value & ~1 compared to split_func_start; -1 gives 0).
3. NOTHING here: the caller at 2036-2043 uses esym->st_value and drops e.v (open report asm-backward-adr-ldr-label-addend-dropped.md).

**Tried.**  Judge programs p1 and p3 reached lines 109,110,111,113 (the non-split path); the split branch (line 112) needs an object built with function sections and was not reachable from the judge.

**Open.**  Line 112 never ran: split mode with a branch to an earlier function is untested by me.

## `thumb_operand_is_immediate`

- hash: 52f8f4784e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for OP_IM32, OP_IM8 and OP_IM8N operand types.

**Needs.**  none beyond the types.

**Checked by.**  nothing needed.

**Tried.**  none (trivial).

**Open.**  nothing

## `thumb_operand_is_register`

- hash: dbb8f186ef
- status: draft
- report: asm-math-opcode-operand-kind-unchecked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for OP_REG and OP_REG32 operand types.

**Needs.**  none beyond the types.

**Checked by.**  nothing needed.

**Tried.**  none (trivial).

**Open.**  Callers that forget to call it are the open report, not this predicate.

## `thumb_operand_is_registerset`

- hash: 5a432270e7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for OP_REGSET32 only.

**Needs.**  none beyond the types.

**Checked by.**  nothing needed.

**Tried.**  q1-q3 added by the verifier (claude-opus-5-5): q3.c (`ldm %1, {r2, r3}`, stated output 30) runs it: same.

**Open.**  nothing

## `g`

- hash: 9dcde5aac1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends one byte to the current text section at ind (grows it if needed); in a dry run or nocode_wanted only counts/skips.

**Needs.**
1. nocode_wanted writes nothing and does not advance ind.
2. Dry run advances ind by one without writing.
3. The section has room: data_allocated >= ind+1.

**Checked by.**
1. lines 157-158 (note: line 160-163 dry run does advance ind, as designed).
2. lines 160-164.
3. lines 165-167 (section_realloc).

**Tried.**  none

**Open.**  Never saw line 158/162 run under the judge; a text_window/spill section with data_bias is handled inside section_realloc only.

## `gen_le16`

- hash: 2b29767fe2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits the low 16 bits of i as two bytes, little endian.

**Needs.**
1. g() writes each byte; i>>8 on a negative int is arithmetic, only the low byte is stored.

**Checked by.**
1. g (above).

**Tried.**  none

**Open.**  nothing

## `gen_le32`

- hash: 024fa1836c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits i as four little-endian bytes, or skips/counts them under nocode_wanted/dry run.

**Needs.**
1. nocode_wanted writes nothing, ind unchanged.
2. Dry run: ind += 4.
3. Room for ind+4 bytes.

**Checked by.**
1. line 181.
2. lines 184-188.
3. lines 189-191.

**Tried.**  none

**Open.**  Judge programs ran lines 189-195; 182/186-187 did not run.

## `gen_expr32`

- hash: 8a7406d5ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits a .word/.long value: a relocated placeholder for a symbol operand, else the constant.

**Needs.**
1. A symbol is emitted with R_ARM_ABS32 at the exact byte offset of the placeholder (greloca ind before gen_le32).
2. Nothing is recorded when the bytes are not written (nocode_wanted, dry run).
3. A symbol with a non-zero addend: REL target, addend must go in the placeholder or be rejected.

**Checked by.**
1. line 203 then 204 (ind unchanged between).
2. NOTHING in this function (greloca is called before gen_le32's nocode_wanted test); the asm statement is skipped before it under nocode_wanted (p1 never reached line 182), so the path was not reachable.
3. greloca / the linker ('non-zero addend on REL architecture' at link time, p1 first attempt), not here.

**Tried.**  p1: `if (c<0 && 0) asm(".word g")` and a `switch(0)` dead case: same at all levels, the asm never reaches gen_expr32 in dead code.

**Open.**  A dry-run pass over an asm .word with a symbol would add a reloc with the dry-run ind; not reached.

## `gen_expr64`

- hash: 6487349a27
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits a 64-bit constant as two little-endian words; a symbol operand is an error.

**Needs.**
1. pe->sym is null.
2. Low word first, high word is v>>32 (pe->v is 64 bit; v is signed or unsigned, shift is of the stored value).

**Checked by.**
1. line 215-216.
2. lines 217-218.

**Tried.**  q2.c (verifier): `.quad 0x123456789abcdef0` and `.quad -2` in a top-level asm `.data` block, read back from C: same at every level (line 216, the symbol error, not run).

**Open.**  `.quad sym` (the expect("constant") error) not tried.

## `thumb_emit_opcode`

- hash: a7a21b07cc
- status: draft
- report: asm-math-opcode-operand-kind-unchecked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits a 16- or 32-bit Thumb opcode (high half first for 32-bit); an invalid opcode is a user error.

**Needs.**
1. op.size is 2 or 4.
2. The 32-bit halfwords are in the order high then low.

**Checked by.**
1. lines 228-229.
2. lines 230-234.

**Tried.**  none

**Open.**  The encoders' own immediate range tests are not covered here (open report).

## `asm_operand_irop`

- hash: 90f520f7f8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the IR operand for an asm operand, with a spilled variable's stack offset restated as the original offset so it is not relocated twice.

**Needs.**
1. The vreg's live interval is found when the operand is a vreg stack slot.
2. A STRUCT btype keeps its imm32 (not rewritten).
3. The original_offset is the same slot after fill_registers (a non-spilled var is not touched).
4. A null interval (unknown vreg) leaves the operand as is.

**Checked by.**
1. line 359 (try_get_live_interval, NULL on bad vreg).
2. line 357.
3. NOTHING beyond the comment at 340-351.
4. line 360.

**Tried.**  p1/p3: lines 359-361 did not run (non-spilled operands only).

**Open.**  A spilled local as asm operand at -O1+ was not tried; a sub-component (struct member, array element) STACKOFF whose original_offset differs from c.i + delta is unchecked.

## `asm_operand_is_64bit_const`

- hash: f7f53bce09
- status: draft
- report: asm-input-int64-register-value-loses-high-word.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the operand is a plain 64-bit constant (no lval, no symbol) with a register constraint.

**Needs.**
1. The SValue is a pure constant: no VT_LVAL, no VT_SYM.
2. Memory constraints (mQoV<>) keep it in memory.
3. Type is long long.
4. An operand with a multi-alternative constraint containing a memory letter is excluded.

**Checked by.**
1. line 378.
2. line 380 (strpbrk on any letter of the constraint).
3. line 382.
4. line 380 excludes it whenever any alternative is memory, which loses the pair load for 'rm' constraints (safe direction only if the allocator then picks memory).

**Tried.**  p3: constant tied to a 64-bit output works (both words reach the pair).

**Open.**  A matching-digit constraint ("0") on the constant: strpbrk sees digits not memory letters; tested in p3 and worked. 'rm' not tried.

## `operand_is_64bit`

- hash: 95706eb481
- status: draft
- report: asm-input-int64-register-value-loses-high-word.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the operand's own value type is long long.

**Needs.**
1. op->vt is non-null.
2. Unsigned long long (VT_BTYPE masks the flags).

**Checked by.**
1. line 389.
2. VT_BTYPE mask.

**Tried.**  none

**Open.**  nothing

## `operand_needs_reg_pair`

- hash: 3a3ee8c49f
- status: draft
- report: asm-input-int64-register-value-loses-high-word.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for an output that matches (input_index) a 64-bit constant input: the pair is mandatory.

**Needs.**
1. The output is 64-bit and the referenced input is a 64-bit constant.
2. input_index is a valid operand index.
3. The epilogue stores both words of the pair to the output's home.

**Checked by.**
1. line 403.
2. line 402 (ref >= 0; set by the matching-constraint code).
3. NOTHING: p5 (`unsigned long long r = x; asm("nop" : "=r"(r) : "0"(0x123456789abcdefULL)); return r;`) assembles `mov r4, r0` only, r5 keeps x's high word at -O0: the pair reservation is right, the epilogue store (asm_gen_code line 674 -> mach_writeback_dest) moves one word. That is the 'mirror image' in the open report.

**Tried.**  p3 (home is the return pair) and p4 are right; p5 (home is a callee-saved pair) is wrong at -O0: host 123456789abcdef, tcc 89abcdef (o0). p2.c is the same shape (o0, same output). Both are the "Second way" section of asm-input-int64-register-value-loses-high-word.md.

**Open.**  The same wrong store with a non-constant matched input is the same report.

## `operand_prefers_reg_pair`

- hash: 815a0ecf16
- status: draft
- report: asm-input-int64-register-value-loses-high-word.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for an operand that is itself a 64-bit constant (a pair is preferred, a single register is acceptable).

**Needs.**
1. The body only names the low register, and no store reads the high half of this operand.
2. An input constant has no epilogue store.

**Checked by.**
1. NOTHING that stops the body using %H0-like access (the modifiers are rejected: inline-asm-arm-q-r-h-operand-modifiers-rejected.md).
2. line 412 only tests the constant.

**Tried.**  q1.c (verifier): untied `"r"(0x123456789abcdefLL)` inputs next to a `"+r"` int and with two such constants: same; q3.c also reaches it.

**Open.**  The single-register fallback (no free pair) was not reached.

## `thumb_dsp_opcode`

- hash: 7292101575
- status: draft
- report: asm-dsp-pc-sp-operand-aliases-other-instruction.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Parses 2-4 GNU-style operands of a DSP-extension mnemonic and returns its Thumb-2 encoding (error if wrong operand count or kind).

**Needs.**
1. Operand count equals the form's arity (3, 4, 2 for EXTEND16, and 3 for EXTADD16/SAT16).
2. Each operand has the right kind (register; immediate for SAT16 slot 1).
3. Register numbers are legal for the instruction (not PC/SP; no encoding alias).
4. SAT16 immediate in range (SSAT16 1..16, USAT16 0..15).
5. Rotation is ROR #0/8/16/24 immediate only.
6. Operand order mapped right (QADD swap, long RdLo/RdHi).
7. Nothing is left over on the line after the operands.
8. RdLo != RdHi for long multiplies.

**Checked by.**
1. 4077
2. 4082-4091
3. NOTHING
4. thop_dsp.c th_dsp_sat16 113 (SSAT16); USAT16 via th_dsp_emit field check (rejects 16, -1 in trial)
5. 4115-4117 plus th_dsp_emit (rejects 12, 20, 32 in trial)
6. 4100, 4106 (encodings looked right in objdump)
7. 4077 + asm line-end check ("end of line expected" on a 5th operand)
8. NOTHING

**Tried.**
- 3: `uxtab16 r0, pc, r2` -> assembled as uxtb16; `smlabb r0,r1,r2,pc` -> smulbb; `qadd pc,r1,r2`, `qadd r0,sp,r2` accepted (GNU rejects all). New: asm-dsp-pc-sp-operand-aliases-other-instruction.md (no judge hit; judge can't build ARM asm hosts, verdict `same`).
- 8: `smlalbb r0, r0, r2, r3` accepted (GNU as accepts too); not a bug.
- 4, 5, 7: ror #12/#20/#32, ror r2, lsl, rrx, usat16 #16/#31/#-1, ssat16 #0/#17, 5 operands: all rejected.

**Open.**  Encoding bits of every th_dsp_emit shape not compared against GNU as beyond a few forms; only one program was judged and it exercised 19 of 50 lines.

## `get_base_instruction_name`

- hash: 291fa75789
- status: draft
- report: asm-width-suffix-on-al-ending-mnemonic-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Copies the leading alphanumeric part of an asm token, minus a trailing 2-letter condition code before the first `.` (if the remainder is a plausible base), into base_buf and returns its length.

**Needs.**
1. A mnemonic that merely ends in letters equal to a condition name (smlal, umlal, lsls, adcs, bics) is not stripped.
2. A real condition suffix is stripped (addeq, bne, bleq.w, bxne).
3. Short bases are only b, bl, bx.
4. The copy stays inside base_buf (size - 1) and is NUL-terminated.
5. The copy stops at the first non-alnum (the `.`), consistent with condition_pos.

**Checked by.**
1. NOTHING (only the caller's whole-token test, arm-thumb-asm.c: thumb_parse_token_suffix 1751, which skips tokens with `.w`)
2. 1668-1698
3. 1674-1689
4. 1706 (len < base_buf_size - 1), 1710
5. 1706 (isalnum, len < max_len)

**Tried.**
1. `umlal.w`, `smlal.w` in inline asm: rejected "known instruction expected" (new bug, out/a4.c, out/a5.c). out/a3.c has `smlal.n`, which GNU as rejects too (no 16-bit smlal): not evidence.
1. `lsls.w`, `adcs.w` (out/a1.c, a2.c): cond is mis-taken (ls/cs) but the S flag still comes out right, same.

**Open.**  Only 4 programs run; lines 1685-1686 (a 2-char non-bx/bl base) never ran. Did not try `vnmls.f32`-style VFP tokens, token_str with a leading non-alnum, or a base_buf_size of 0 (caller passes 32).

## `thumb_parse_special_register`

- hash: e04d8212e5
- status: draft
- report: asm-unknown-special-register.md, asm-special-register-substring-match.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the SYSm value of the special-register name token (case-insensitive) for mrs/msr, 0xff if no name matches.

**Needs.**
1. The token has a string spelling (name token), so get_tok_str returns a name.
2. The whole name equals one register name, not merely contains one.
3. A longer name is matched before a shorter one that it contains (msp_ns/msp, basepri_max/basepri, ipsr/iepsr).
4. Each name maps to the architected SYSm value.
5. Unknown names are not encoded (0xff rejected by callers).
6. Names longer than the 63-byte buffer are not truncated into a match.

**Checked by.**
1. NOTHING (caller 3667/3678 passes `tok` unchecked; numeric operand is the open barrier-style crash class, not tried)
2. NOTHING (strstr at 3534-3630 only tests containment)
3. 3534-3633 ordering (checked by reading and by disassembly of all 25 valid names)
4. 3536-3632 (disassembled every name: all correct)
5. NOTHING (returns 0xff at 3634; callers th_mrs/th_msr do not check)
6. NOTHING (3530 truncates at 63; not attacked)

**Tried.**
2. mrs with mspx, foo_control_bar, xpsr_junk: all accepted as MSP/CONTROL/xPSR (o0, new report).
4. objdump of mrs for every valid name plus MSP/Control in upper case: encodings correct.
5. Covered by the open report.

**Open.**  Numeric/non-name token operand (`mrs r0, 5`) and the 63-byte truncation not tried; the msr mask function
(thumb_parse_special_register_mask) is not part of this function. Only 3 of the 40 judge programs used.

## `thumb_parse_token_suffix`

- hash: fb2ddba171
- status: draft
- report: asm-uppercase-mnemonic-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Splits an asm mnemonic token into its base token and condition code (COND_AL if none), sets the width qualifier (.w/.n) in current_asm_suffix; a predefined mnemonic token is returned unchanged with COND_AL.

**Needs.**
1. A predefined mnemonic is never split (smlal, umlal, adcs, lsls, movs, smmls, teq, svc end in a condition name).
2. A non-predefined token (mnemonic + cond, + .w/.n) is split at the right place: only a real cond suffix is removed, never part of a base (bls, bleq, blt, bxne).
3. The returned condition is the one that was stripped (hs=cs, lo=cc), and none is invented when nothing was stripped.
4. The width qualifier is reset on every call and set only from the text after the condition.
5. The base name fits base_buf and is not truncated into another mnemonic.
6. The text is matched case-insensitively (GAS does; `.W`/`.N` are tested in both cases).
7. A null token string leaves base = token, COND_AL.

**Checked by.**
1. 1751 (token range test; every real mnemonic is a DEF_ASM_BASE token, smmls/adcs/lsls/movs/umlal checked in thumb-tok.h)
2. 1668-1698 (get_base_instruction_name: base length 1 only for 'b', 2 only for bx/bl)
3. 1777 (table code, aliases hs/lo share codes)
4. 1745 (reset), 1784-1794
5. NOTHING (get_base_instruction_name 1706 truncates at 31 chars; the rest then re-enters the cond loop at 1772 from mid-token; not reachable by a valid mnemonic)
6. NOTHING -> asm-uppercase-mnemonic-rejected.md (new)
7. 1759

**Tried.**
- a1/a2/a4 (out/): addhs, subls, movhi, movlo.w, addal.w, moveq, movsne, lslsgt, adcsmi, bls, blo.n, bhs.w in IT blocks and branches: correct. The first `// expect:` lines of a1.c (f2: 3) and a4.c (k2: 1, k4: 8) were wrong and judged o0; the verifier corrected them to the hand-checked values (f2 HI -> 2; k2 NE false -> 1+1; k4 1+8+C with C=0 after cmp 1,2 -> 9), now same. (GNU as rejects a1.c f4 `addal.w` inside `it al`; tcc accepts it, not this function's concern.)
- b2: adds.W, umull, smlal: correct. Uppercase ADD / IT HI / ADDHI: rejected (b3, a3: judge `error`; b1: judge `unclean`, host asan rc 132, tcc still rejects it). arm-none-eabi-gcc assembles all three.
- Reading: for every predefined M and cond c, "Mc" strips exactly c (last two chars unique); movs/adcs/sbcs/bics/lsls fail the 2-char-base test, so not mis-split even with .w.

**Open.**  Vector mnemonics (vadd, vmov, vcvt, ...) are not predefined tokens and go through the strip path; only read, not run (no vnmls/vfnm* support exists to test). Over-long (>31 char) tokens not run. The IT-block and asm-effects bug classes are not this function's concern. Weak: 7 programs, few hit lines 1761-1762, 1791-1793 untouched except .W via b2.

## `thumb_vmov_opcode`

- hash: a6c4edc806
- status: draft
- report: thumb-asm-vmov-immediate-and-two-single-forms-rejected.md, thumb-asm-vmov-suffix-not-checked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Parses the operands of an asm `vmov[.suffix]` and returns the Thumb-2 VFP encoding: S<->S, D<->D, Rt<->Sn, or Rt,Rt2<->Dm.

**Needs.**
1. The suffix skip at entry consumes only a `.suffix`. `.f32` with S registers and `.f64` with D registers must agree, and nothing else may follow.
2. 2 or 3 operands were parsed and the whole line was consumed. Nothing may be left after the last operand.
3. A GP register operand is a real general register (OP_REG or OP_REG32), not an immediate or a VFP register.
4. In the three-operand forms Rt and Rt2 are not SP or PC, and for a move to ARM registers Rt != Rt2 (UNPREDICTABLE otherwise).
5. In `vmov Rt, Sn`, Rt is not PC. SP is also UNPREDICTABLE.
6. Every valid vmov form is accepted: `vmov.f32 sN, #imm`, `vmov Rt, Rt2, Sm, Sm+1`, `vmov.32 Dd[x], Rt`.
7. D registers are d0..d15 only, so `asm_parse_vfp_regvar` bounds the index.
8. An operand mix that is not valid is refused: `vmov s0, d0` and `vmov d0, r0`.

**Checked by.**
1. NOTHING. Lines 3042-3046 skip two tokens with no check of what they are (thumb-asm-vmov-suffix-not-checked.md).
2. NOTHING. Line 3051 checks only the count. `process_operands` stops at the first non-operand, and the trailing-comma skip at 1906 hides a stray `,`.
3. 125-132 and 3060-3090: the type test is explicit.
4. NOTHING. No test for SP/PC or for rt == rt2.
5. NOTHING.
6. NOTHING. Lines 3093-3094 refuse the immediate form, 3048-3051/3069 the two-single forms (thumb-asm-vmov-immediate-and-two-single-forms-rejected.md). The lane form is refused too, which is right for fpv5-sp-d16 (GNU as: "selected FPU does not support instruction").
7. 1287 and 1292 bound the index.
8. 3069 and 3093 (the final fall-through) refuse them.

**Tried.**
- Sonnet's judge runs failed (shared coverage build race); the verifier (claude-opus-5-5, 2026-12-11) re-judged:
  - v1 (`vmov.f32 s1, s0`, Rt<->Sn): same, 13 of 23 lines.
  - v2 / x1 (`vmov.f32 sN, #1.0`): error `invalid number syntax`; GNU as assembles it: thumb-asm-vmov-immediate-and-two-single-forms-rejected.md.
  - v3 / x2 / x4 (`vmov Rt, Rt2, Sm, Sm1` and `vmov Sm, Sm1, Rt, Rt2`): error `unsupported three-operand combination`; GNU as assembles them: same report. (v3 also writes its input operand %2, so x2/x4 are the clean programs.)
  - v4 (`vmov.f64 d2, d1`): error "missing features: vfp_dp"; correct for fpv5-sp-d16 (GNU as with `.fpu fpv5-sp-d16` refuses it too).
  - x3 (`vmov.32 d0[1], Rt`): error "two or three operands expected"; GNU as refuses the lane form for fpv5-sp-d16 too, so not a bug (the message is only less precise).
- Need 1, by compiling: `vmov.f64 s0, s1`, `vmov.f16 s0, s1`, `vmov.f64 r0, s1`, `vmov.xyz s0, s1` all assemble without a diagnostic (GNU as refuses each): thumb-asm-vmov-suffix-not-checked.md.
- Need 4/5, by compiling: `vmov r0, r0, d1` and `vmov pc, s0` assemble; GNU as also accepts both, so no report.

**Open.**
- Weak on the encodings: only v1 ran the function to the end.
- No test for need 4 or need 5, so SP/PC and rt == rt2 are accepted.
- Not looked at: `thop_emit_table` and the TH_VMOV_* tables in thop_vfp.c, so the encodings were not verified.

## `thumb_branch`

- hash: 456e402360
- status: draft
- report: asm-cbz-forward-label-addend-dropped.md, asm-conditional-bl-bx-blx-condition-dropped.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Assembles an inline-asm b/bl/bx/blx/cbz/cbnz: resolves a same-section target to an offset or emits a relocation, and picks the encoding.

**Needs.**
1. A condition other than AL is honoured, or refused where it cannot be encoded (bl, bx, blx outside an IT block).
2. A resolved target's offset includes the expression addend and drops the Thumb bit.
3. An unresolved target gets a relocation whose addend carries the expression's constant.
4. The encoding chosen covers the distance (T1 +-256, T2 +-2K, T3 +-1M, T4 +-16M), else an error.
5. A branch whose operand has no symbol (`b 8`) is encoded for that absolute target or refused.
6. cbz/cbnz: low register only, forward only, 0..126, target reaches the instruction.
7. bx/blx take a register.
8. In an IT block the 16-bit/32-bit unconditional forms are used, never T1/T3.

**Checked by.**
1. NOTHING (bl 3999, bx 3988, blx 3996 ignore `condition`)
2. 3949 (strip bit and add e.v + st_value)
3. 3958/3963/3968 pass addend 0: NOTHING for cbz (known report); b/bl: the instruction field carries e.v (3971), worked in bf1, bf2, bg3
4. 4012, 4021, 4026, 4030, 4036
5. NOTHING (jump_addr stays 0 when e.sym is NULL)
6. 3951 (backward), thumb_emit_opcode 228 (register), linker JUMP6 range error seen; addend: known report
7. 3984, 3992
8. 4013, 4022, 4030, 3960

**Tried.**
- 1: bleq/bxeq/blxne with a false condition: both assemble unconditional (bl_cond_dropped.c, bx_cond_dropped.c): new bug asm-conditional-bl-bx-blx-condition-dropped.md. blxne (no program; 3990-3996 never ran in the judge) checked by disassembly: `blx r3`. GNU as refuses all three outside IT; `it eq; bleq` is right.
- 2/3: `b L+2` forward and backward, `bl L+2`, `bl gg3+2` to another function, `b .+N`/`.-N` (bf1-3, bg1-3, bh1): same. (Verifier: bf1 and bh1 first carried wrong `// expect:` lines, 9 and 3, and judged o0; tcc's 2 and 1 are right by hand, the lines were corrected and both judge same.)
- 4: backward bne/b.w at nop counts straddling the T1 and T2 limits (bj1, bj2), far backward in/out of IT (bi2-4): same.
- 5: `b 8` and `cbz r0, 8` assemble a branch to ind+4 with no diagnostic (bf4, by probe); no host to say the right answer, not reported as a bug.
- 6: cbz forward 140 bytes (bi1, judge `error`): linker error, correct (GNU as: branch out of range); cbz r8: error (correct); backward cbz: error.

**Open.**  `b 8` (absolute operand) silently branches to pc+4: unclear what GNU as does, not filed. IT-block interplay beyond `it eq; beq` not explored; th_* encoders not reviewed. cbz addend dropped is the open report.

## `thumb_generate_opcode_for_data_processing`

- hash: a63a291599
- status: draft
- report: asm-symbolic-immediate-dropped-operand.md, asm-negated-immediate-alias-rejected.md, asm-add-pc-register-rejected.md, asm-movw-lower16-operator-rejected.md, asm-data-processing-operand-kind-unchecked.md, asm-neg-negs-cpy-mnemonics-unknown.md, asm-teq-register-form-rejected.md, asm-shift-by-register-encoded-as-immediate.md, asm-shift-by-zero-encodes-shift-by-32.md, thumb-asm-three-operand-mov-not-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-14
- kind: fact

**Says.**  Returns the Thumb encoding of one data-processing instruction from its mnemonic, shift and three normalised operands (size 0 if none).

**Needs.**
1. A mnemonic without S leaves NZCV unchanged outside an IT block.
2. An S mnemonic sets NZCV, also inside an IT block (no 16-bit implicit-S form there).
3. An instruction inside an IT block is not given a form whose flag behaviour differs from the written one.
4. Every operand used as a register is a register, and one used as an immediate is a known immediate.
5. The operand count and any shift are legal for the mnemonic.
6. An immediate GNU as can encode (also through the paired instruction) is encoded with the same value.
7. SP and PC operands select a form that means the same, or are refused.
8. A case never runs into the next case's encoder.
9. `mov pc, rm` writes PC with the 16-bit form.

**Checked by.**
1. thumb.c: thop_emit (706, implicit_s refused under FLAGS_BEHAVIOUR_BLOCK); arm-thumb-asm.c 2181-2184, 2368-2371, 1954
2. thumb.c: thop_emit (701); arm-thumb-asm.c 2185, 2193, 2288, 2372, 2384, 1955
3. arm-thumb-asm.c 4228-4229 (scope count), 1915-1925
4. NOTHING (only generic ops, 1947-1950; report asm-data-processing-operand-kind-unchecked, asm-symbolic-immediate-dropped-operand)
5. NOTHING (reports: three-operand mov, shift by register / zero, operand-kind)
6. NOTHING (report asm-negated-immediate-alias-rejected)
7. thop_shapes_def.h register constraints, 2168, 2355 (`add pc, rm` is taken by the caller first: report asm-add-pc-register-rejected). NOTHING for SP/PC in sdiv, clz, mul: accepted (report asm-data-processing-operand-kind-unchecked)
8. NOTHING for add/cmn/sub with another operand kind (report asm-data-processing-operand-kind-unchecked)
9. arm-thumb-asm.c 2300-2301

**Tried.**  All `same` through the judge:
- out/flags.c: CMP, then non-S add/sub/and/orr/eor/mvn/mul/bic/rsb and register-shifted mov, then `it ne`.
- out/itforms.c, out/aliasmov.c: add/subs/mov/movs inside IT blocks, `mov rX, rm, lsl #2` in IT, cmn/tst/rrx.
- out/extrot.c: extends with rotation, rev16, rbit, clz, shifted register operands.
- out/spops.c: add/sub with SP as source and destination (the first run's difference was my wrong expectation).
- out/misc.c (verdict `same`): addw/subw, bfc, mul/muls, div, adcs/sbc, `moval pc, r12` in IT.
- out/rest.c: cmn register, `subseq.w`, teq/tst, uadd8/usub8/sel, sxth/rev/revsh.
- out/cmpneg.c, out/subpc.c: `cmp #-1`, `sub rX, pc, #imm`.
- out/v_cov.c (verification): `addw`/`subw rd, sp, #imm`, `addseq`/`subseq rd, rn, #imm` in IT (32-bit, flags set).
- About 70 single instructions compared with arm-none-eabi-as by objdump; the differences are the reports above. tcc's
  `ands.w r0, r1, r0` and `rsbs.w r0, r1, #0` are only longer than GNU as's 16-bit forms.

Wrong or refused, with the report that explains each: out/fwdset.c, out/v_fwdldr.c (asm-symbolic-immediate-dropped-operand);
out/nonreg.c (asm-data-processing-operand-kind-unchecked); out/addneg.c, movneg.c, andinv.c
(asm-negated-immediate-alias-rejected); out/addpc.c (asm-add-pc-register-rejected; out/v_addpc_word.c, the same branch as
`.short`, prints the expected 7); out/lower.c, v_halves.c (asm-movw-lower16-operator-rejected); out/v_neg.c
(asm-neg-negs-cpy-mnemonics-unknown); out/fwdequ.c (`.equ`: asm-common-gas-directives-unknown.md).

**Open.**  No program ran 2214 and 2308 (the two `expect` errors, for clz and bfc) and 2412 (the final return: unreachable,
every token `asm_opcode` sends here has a case). `.n` was compared for `mov.n`, `adds.n`, `add.n` only.
