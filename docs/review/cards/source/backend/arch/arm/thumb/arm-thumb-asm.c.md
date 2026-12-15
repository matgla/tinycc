# source/backend/arch/arm/thumb/arm-thumb-asm.c

## `constraint_priority`

- hash: 1ac0d3f073
- status: draft
- report: asm-memory-constraints-q-and-o.md, asm-vfp-register-constraint-t-unknown.md, asm-constraint-preference-star-hash-rejected.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Computes the register-allocation priority (max of letter priorities: 3 for `l`/`r`/`p`, 4 for immediates/memory/`g`/`X`) of constraint string `str`, erroring on any unknown constraint letter.

**Needs.**
1. Every supported ARM/generic constraint letter (`o`, `V`, `t`, `w`, etc.) is accepted.
2. GCC register-preference hints `*` (ignore next letter) and `#` (ignore rest of alternative) are accepted (as `asm_check_constraints:939-950` strips them) when `asm_compute_constraints:1034` calls `constraint_priority(str)`.
3. Register-only constraints (`r`, `l`, `p`) get lower priority number (3, allocated earlier) than immediate/memory/multi-class constraints (4).

**Checked by.**
1. NOTHING (`o` missing -> `asm-memory-constraints-q-and-o.md`; `t`/`w` missing -> `asm-vfp-register-constraint-t-unknown.md`).
2. NOTHING (`asm_compute_constraints:1034` passes raw `str` containing `*`/`#` without stripping, and `constraint_priority` rejects `*`/`#` at line `888` — candidate new bug `out/p_constraint_star.c`).
3. Lines `864-886`.

**Tried.**  `out/probe.c` (`=r`, `r`, `I`); `out/p_constraint_star.c` fails on `armv8m-tcc` (`unknown constraint '*'`) while compiling cleanly on host `gcc -O2` and `clang -O2`.

**Open.**  See `CANDIDATES.md` (`p_constraint_star.c`); also `asm-k-l-i-j-constant-range-unchecked.md` in `asm_compute_constraints`.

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

- hash: 4b5b62f242
- status: draft
- report: asm-math-opcode-operand-kind-unchecked.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Parses two operands for `movt Rd, #imm16` (or `#:upper16:sym`), emitting `R_ARM_THM_MOVT_ABS` for `OP_IM32SYM` and `th_movt`.

**Needs.**
1. `ops[0]` is a GPR (`thumb_operand_is_register`) and `ops[1]` is an immediate (`thumb_operand_is_immediate` or `OP_IM32SYM`).
2. `OP_IM32SYM` emits `R_ARM_THM_MOVT_ABS` and encodes `(uint32_t)ops[1].e.v & 0xffffu` as the signed 16-bit REL addend.

**Checked by.**
1. NOTHING (`movt s0, #1` emits `movt r0, #1`, `movt r0, r1` reads uninitialized `ops[1].e.v` — open report `asm-math-opcode-operand-kind-unchecked.md`).
2. Lines `3943-3947`.

**Tried.**  `out/probe.c` (`movt %0, #0x1234`).

**Open.**  `asm-math-opcode-operand-kind-unchecked.md`.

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

- hash: acd314d72e
- status: draft
- report: asm-teq-register-form-rejected.md, thumb-asm-three-operand-mov-not-rejected.md, asm-data-processing-operand-kind-unchecked.md, asm-add-pc-shortcut-misses-reg-type.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Parses 2 or 3 operands (duplicating `ops[0]` into `ops[1]` for 2-operand form) plus optional shift, routes `add Rd, pc, #imm` to `th_adr_imm`, and dispatches all other data-processing ops to `thumb_generate_opcode_for_data_processing`.

**Needs.**
1. `nb_ops >= 2`, and 2-operand-only mnemonics (`neg`, `negs`, `cpy`, `mov`, `movs`, `mvn`, `mvns`, `cmp`, `cmn`, `tst`, `teq`) reject `nb_ops > 2`.
2. `ops[0].type == OP_REG32`.
3. The `add Rd, pc, #imm` ADR shortcut (`4178`) checks `ops[1].type == OP_REG32` (not just `ops[1].reg == R_PC`, which aliases `s15`/`p15`/`c15` or uninitialized `#15`) and `shift.type == THUMB_SHIFT_NONE`.

**Checked by.**
1. Line `4156` checks only `neg`/`negs`/`cpy` (`mov` 3-op -> `thumb-asm-three-operand-mov-not-rejected.md`; `mvn`/`mvns` has same gap).
2. Line `4168`.
3. NOTHING (`add r0, s15, #4`, `add r0, p15, #4`, `add r0, #15, #4` emit `a001` = `add r0, pc, #4`, and `add r0, pc, #4, lsl #1` drops the shift — candidate new bug `out/p_add_s15_imm.c`).

**Tried.**  `out/probe.c` (`add`, `adds`, `andeq`, `orr`, `eor`); `out/p_add_s15_imm.c` tested against `armv8m-tcc` and `arm-none-eabi-as`.

**Open.**  See `CANDIDATES.md` (`p_add_s15_imm.c`), plus `thumb-asm-three-operand-mov-not-rejected.md` and `asm-data-processing-operand-kind-unchecked.md`.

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

- hash: 67c8efa4cf
- status: draft
- report: asm-math-opcode-operand-kind-unchecked.md, asm-shift-by-zero-encodes-shift-by-32.md, asm-data-processing-operand-kind-unchecked.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Dispatches generic 3-op/2-op data-processing instructions (`adc`, `and`, `bic`, `eor`, `mvn`, `orn`, `orr`, `rsb`, `sbc`) to `thumb_data_proc_imm` or `data.generate_reg_opcode`, enforcing 32-bit encoding on register forms where required by IT/flags/width rules.

**Needs.**
1. `ops[0].type` and `ops[1].type` are GPRs (`thumb_operand_is_register`, not VFP/coprocessor/immediate), and `ops[2]` is immediate or GPR.
2. On the immediate path (`2210-2213`), `shift.type == THUMB_SHIFT_NONE`, `ops[2].e.v` fits in 32 bits without truncation, and `.w` (`THUMB_HAS_WIDE_QUALIFIER_FROM_STATE()`) propagates `ENFORCE_ENCODING_32BIT`.
3. On the register path (`2215-2224`), `S`-variant inside IT block and non-`S` variant outside IT block use `ENFORCE_ENCODING_32BIT` (since 16-bit T1 sets flags only outside IT).

**Checked by.**
1. Caller `thumb_data_processing_opcode:4168` checks `ops[0]` only; NOTHING checks `ops[1]` (`adc r0, s1, #2` encodes `adc.w r0, r1, #2` — open report `asm-data-processing-operand-kind-unchecked.md`).
2. NOTHING (`shift` is ignored on immediate path, `(uint32_t)ops[2].e.v` truncates `#0x100000001` to `#1`, `encoding` stays `ENFORCE_ENCODING_NONE` on immediate path).
3. Lines `2219-2223`.

**Tried.**  `out/probe.c` (`orr`, `eor`, `it eq` + `andeq`); `armv8m-tcc -c` on `adc r0, s1, #2` and `add r0, r1, #0x100000001`.

**Open.**  Immediate-path `shift` rejection, 64-bit immediate range check, and `.w` propagation.

## `thumb_cps_opcode`

- hash: 7547283f93
- status: draft
- report: asm-cps-flag-substring-and-case-sensitive.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Parses `cpsid`/`cpsie` interrupt/fault mask operand (`i`/`f`/`if`) and emits `th_cps(!enable, interruptmask, faultmask)`.

**Needs.**
1. Numeric tokens (`TOK_HAS_VALUE(tok)`) do not reach `get_tok_str(tok, NULL)`.
2. A non-empty flag operand is present, and the entire token (case-insensitively) is one of `i`, `f`, `if`, `fi`; unknown flags (`cpsid foo`, `cpsid ifoo`) and missing flags (`cpsid`) are rejected, and uppercase (`cpsid I`, `cpsie F`) is accepted.

**Checked by.**
1. Lines `2237-2240`.
2. NOTHING (`2242-2249` uses case-sensitive `strchr`: `cpsid foo` emits `cpsid f`, `cpsid ifoo` emits `cpsid if`, bare `cpsid` emits `0xb670` UNPREDICTABLE, and `cpsid I` fails with `end of line expected` — candidate new bugs `out/p_cps_bad_flag.c`, `out/p_cps_uppercase.c`).

**Tried.**  `out/probe.c` (`cpsid i`, `cpsie i`); `out/p_cps_bad_flag.c` and `out/p_cps_uppercase.c` tested against `armv8m-tcc` and `arm-none-eabi-as`.

**Open.**  See `CANDIDATES.md` (`p_cps_bad_flag.c`, `p_cps_uppercase.c`).

## `thumb_synchronization_barrier_opcode`

- hash: f677265120
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Parses optional barrier option via `thumb_barrier_option` and emits `th_dmb` or `th_isb`.

**Needs.**  none beyond the types.

**Checked by.**  Lines `2316-2327`.

**Tried.**  `out/probe.c` (`dmb sy`, `isb 0`); `armv8m-tcc -c` on `dmb ish`, `dmb 15`, `dmb foo`.

**Open.**  nothing.

## `thumb_dsb_opcode`

- hash: 2782c9261e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Parses optional barrier option via `thumb_barrier_option` and emits `th_dsb`.

**Needs.**  none beyond the types.

**Checked by.**  Line `2332`.

**Tried.**  `out/probe.c` (`dsb ish`).

**Open.**  nothing.

## `thumb_adr_opcode`

- hash: 7e6af0227a
- status: draft
- report: thumb-adr-forward-label-wrong-pc-immediate.md, asm-adr-accepts-sp-and-ignores-numeric-expr.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Parses `adr Rd, expr`, folds same-section defined offsets via `asm_sym_here` or emits `R_ARM_THM_ALU_PREL_11_0`, and emits `th_adr_imm`.

**Needs.**
1. Destination `op` is a GPR (`thumb_operand_is_register`) and is neither `R_PC` nor `R_SP` (`r13` is UNPREDICTABLE).
2. Constant expression without symbol (`e.sym == NULL`, e.g. `adr r0, 16`) computes PC-relative offset from `e.v` (or rejects), rather than leaving `jump_addr = 0`.
3. Forward same-section label takes the relocation path rather than folding an uninitialized `st_value`.

**Checked by.**
1. Line `2348` checks `thumb_operand_is_register`; `th_adr_imm` rejects `R_PC`, but NOTHING rejects `R_SP` (`adr sp, 1b` silently emits `subw sp, pc, #4` — candidate new bug `out/p_adr_sp.c`).
2. NOTHING (`if (e.sym)` at `2354` has no `else`: `adr r0, 16` silently emits `add r0, pc, #0` vs GAS `addw r0, pc, #12` at offset 0 — candidate new bug in `CANDIDATES.md`).
3. Line `2357` (`asm_sym_here`), though open report `thumb-adr-forward-label-wrong-pc-immediate.md` exists for `adr %0, .Fwd`.

**Tried.**  `out/probe.c` (backward `adr %7, 1b`); `out/p_adr_sp.c` and `adr r0, 16` tested against `armv8m-tcc` and `arm-none-eabi-as`.

**Open.**  See `CANDIDATES.md` (`p_adr_sp.c`, `adr r0, 16`), plus `thumb-adr-forward-label-wrong-pc-immediate.md`.

## `thumb_single_memory_transfer_literal_opcode`

- hash: 2b6d164bd9
- status: draft
- report: asm-strd-literal-and-ldrd-op1-unchecked.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Assembles a PC-relative literal load (`ldr`/`ldrb`/`ldrh`/`ldrsb`/`ldrsh`/`ldrd`), folding local defined symbols via `asm_sym_here` or emitting `R_ARM_THM_PC8` (`ldrd`) / `R_ARM_THM_PC12`.

**Needs.**
1. Only instructions with a PC-relative literal form are accepted (`strd` has NO PC-relative form and is UNPREDICTABLE with `Rn=PC`).
2. Both `op0` and (for `ldrd`) `op1` are GPRs (`thumb_operand_is_register`).
3. Constant expression without symbol (`e.sym == NULL`, e.g. `ldr r0, 16`) is rejected or uses `e.v`, not silently `[pc, #0]`.
4. Negative offsets clear the `U` bit (`puw &= ~2`) and negate `jump_addr`.

**Checked by.**
1. NOTHING (`2808-2809` accepts `TOK_ASM_strd` with `Rn = R_PC`, emitting `e9cf 0100` / `e94f 0103` and even attaching `R_ARM_THM_PC12` to an 8-bit immediate `strd` — candidate new bug `out/p_strd_literal.c`).
2. Caller `2916` checks `ops[0]`, but NOTHING checks `op1` (`op2reg` parsed at `2928`: `ldrd r0, #5, 1f` / `ldrd r0, s1, 1f` emit `ldrd r0, r5/r1, [pc]` — candidate new bug in `CANDIDATES.md`).
3. NOTHING (`if (e.sym)` at `2766` has no `else`: `ldr r0, 16` silently emits `ldr.w r0, [pc]`).
4. Lines `2788-2792`.

**Tried.**  `out/probe.c` (`ldr`, `ldrb`, `ldrh`, `ldrsb`, `ldrsh`, `ldrd` with backward labels); `out/p_strd_literal.c` and `ldrd r0, #5, 1f` tested against `armv8m-tcc` and `arm-none-eabi-as`.

**Open.**  See `CANDIDATES.md` (`p_strd_literal.c`, `ldrd` `op1` check, `e.sym == NULL`).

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

- hash: 12a7646a7a
- status: draft
- report: asm-vcmpe-assembled-as-vcmp.md, asm-conditional-vcvt-rejected.md, asm-ubfx-uxtab-mnemonics-unknown.md, asm-vcmp-zero-form-rejected.md, asm-vcvt-half-fixed-forms-rejected.md, asm-vldr-vstr-vabs-vsqrt-rejected.md, asm-conditional-bl-bx-blx-condition-dropped.md, asm-width-suffix-on-al-ending-mnemonic-rejected.md, asm-uppercase-mnemonic-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-14
- kind: fact

**Says.**  Assembles one Thumb mnemonic: splits off condition and width, counts down the IT block, and dispatches to the parser/encoder that emits the instruction.

**Needs.**
1. Empty lines and EOF emit nothing.
2. A real mnemonic is never split into base + condition.
3. A suffixed mnemonic splits into the right base, condition and width.
4. An IT instruction reaches the IT handler; every other instruction sees `thumb_conditional_scope > 0` exactly when it is inside an IT block.
5. A condition that cannot be honoured (non-branch outside IT, or different from the IT slot) is refused.
6. Every mnemonic of the target reaches an encoder.
7. The `vmov`/`vadd`/.../`vcvt` prefix tests select the instruction the whole mnemonic names, and handle all its forms.
8. A mnemonic reaching a `switch` case is one the called function handles.
9. An unknown mnemonic is refused.

**Checked by.**
1. 4191-4197.
2. 1757 (range `TOK_ASM_nop..TOK_BUILTIN_END`), only for the unsuffixed spelling.
3. 1772-1801; fails for `.w` on bases ending like a condition (`umaal.w`, `smmls.w`: width-suffix report) and for upper case (report).
4. 4228 (token order in thumb-tok.h), 4234-4235, 1883 (length = slots + 1).
5. NOTHING (bl/bx/blx report; other instructions too, but GNU as refuses those programs).
6. NOTHING (`ubfx`, `uxtab`/`uxtah`/`sxtab`/`sxtah`; vldr/vabs report).
7. NOTHING (`vcmpe`, `vcmp #0`, conditional `vcvt`, `vcvtb`/fixed-point).
8. The case lists, 4270-4472.
9. 4473-4479.

**Tried.**
- 5: not run through the judge: a program relying on it is invalid for GNU as.
- 2, 8: every DEF_ASM_BASE name has a case, prefix test or DSP entry (script); about 190 one-line forms, including IT blocks, compared byte for byte with GNU as: apart from `umaal.w`/`smmls.w` the only difference was `stmfd sp!` as 32-bit `stmdb` where as gives 16-bit `push` (equivalent).
- 4: `it`, `itt`, `ite`, `ittee` followed by an unconditional `adds` in that comparison: same bytes as GNU as.

**Open.**  Operand checks inside the callees were not reviewed (several open reports). IT state is global and not reset at the end of an asm statement or file; an unfinished IT block was not tried (invalid input). `vmla`/`vfma` and other FPv5 arithmetic are refused (noted as follow-up in the vldr report); `bxns`/`blxns`/`sg` have no token (not tried).

## `asm_sym_here`

- hash: 3612b39167
- status: draft
- report: thumb-adr-forward-label-wrong-pc-immediate.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 iff `esym` is defined in `cur_text_section` and (when `text_split_pending` is active on `text_section`) lies at or past `split_func_start`, so its PC-relative offset can be folded at assembly time.

**Needs.**
1. `esym` is non-NULL and belongs to `cur_text_section` (`st_shndx == cur_text_section->sh_num`).
2. When `text_split_pending` splits `.text` by function, symbols from earlier functions (`(st_value & ~1) < split_func_start` or `split_func_start < 0`) return 0 so they still get relocations.

**Checked by.**
1. Line `111`: `!esym || esym->st_shndx != cur_text_section->sh_num`.
2. Lines `113-114`: `tcc_state->split_func_start >= 0 && (esym->st_value & ~(addr_t)1) >= (addr_t)tcc_state->split_func_start`.

**Tried.**  `out/probe.c` (backward same-function `adr` and literal `ldr`/`ldrd` fold locally; external `g_val` gets relocation).

**Open.**  nothing.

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

- hash: 35b0f854bb
- status: draft
- report: asm-sym-minus-dot-emitted-as-abs32-pcrel-ignored.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Emits a 32-bit little-endian value for `pe`, adding an `R_ARM_ABS32` relocation with 0 ELF addend (carrying `pe->v` in the section word per ARM REL rules) when `pe->sym` is set.

**Needs.**
1. On ARM REL, relocation entry has addend 0 and `pe->v` is written into the 32-bit section word.
2. When `pe->pcrel` is set (`sym - .` across sections), emits a PC-relative relocation (or refuses) rather than `R_ARM_ABS32`.

**Checked by.**
1. Lines `211-212`: `greloca(cur_text_section, pe->sym, ind, R_ARM_ABS32, 0); gen_le32(pe->v);`.
2. NOTHING (`pe->pcrel` is ignored — open report `asm-sym-minus-dot-emitted-as-abs32-pcrel-ignored.md`).

**Tried.**  `out/probe.c` (`ldr %0, =0x12345678` and `ldr %1, =g_val` emit `R_ARM_ABS32` inline literal words).

**Open.**  `asm-sym-minus-dot-emitted-as-abs32-pcrel-ignored.md`.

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

## `subst_asm_operand`

- hash: ea68028017
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Appends the textual form of one inline-asm operand (#imm / sym+off / [sp,#off] / [rN] / rN) to the asm string.

**Needs.**  
1. sv->r selects exactly one operand shape; a register operand has a physical reg < VT_CONST.
2. For VT_SYM constants `sv->sym` is valid and gfunc_regpair_address_sym gives the right adapter.
3. VT_LOCAL offsets are final (frame relayout pinned them) and fit [base,#imm12].
4. Negative symbol addends must not print as 'sym+-5'.

**Checked by.**  
1. Source L260/L314 branches on VT_VALMASK; L308/L316 `reg >= VT_CONST` -> tcc_internal_error.
2. NOTHING for sym validity beyond caller (asm.c operand setup).
3. L300 `off < 0 || off > 4095` -> tcc_error.
4. L284 `val >= 0` adds '+' only for non-negative offsets.

**Tried.**  Compiled /tmp/pack_reviews2/thumbasm/probe.c with armv8m-tcc -c: 'r', '=r', '=m' local and pointer-deref ([%1]) operands assembled without error. Global-symbol, 'n'/'c' modifier and VT_PARAM paths not exercised; no line-coverage run (eval pending).

**Open.**  Size/'b','w','k' modifiers compute `size` but the switch's only arm is default, so the modifier is a no-op for registers (no sub-register names on ARM, probably intended). The 'P'/'c' constant forms and a modifier 'n' with symbols untested.

## `asm_machine_call_name`

- hash: eb2c0d46a4
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Recognises asm bodies made only of wfi/wfe/sev/nop/yield/barriers/cpsid/cpsie/mrs/msr(primask..control) with at most one 'r' operand, and builds the name '__tcc_mc_<insn>...' of a library routine to call instead of inlining; returns 0 if not matched.

**Needs.**  
1. Operand/constraint shape: at most one operand, '=r' for an output / 'r' for an input, no register variables, 32-bit-or-narrower int types.
2. No clobbers (clobber_regs all 0).
3. Each instruction has <=4 words, <=63 chars; words split at blank/comma.
4. mrs uses output operand, msr uses the input one, referenced as %N and nothing trailing.
5. Built name fits `size`.

**Checked by.**  
1. Source L1332/L1334/L1341 early `return 0`.
2. L1334-1336 loop over NB_ASM_REGS.
3. L1352-L1356 line overflow returns 0; L1366 nw==4 returns 0.
4. L1392 find_constraint / `*end` / reads-writes checks, and final L1408 `writes==nb_outputs && reads==nb_inputs`.
5. L1403-L1405 `len >= size` returns 0 (snprintf with size-len when len<size).

**Tried.**  Probe function machine_call in /tmp/pack_reviews2/thumbasm/probe.c uses mrs/msr primask, cpsid/cpsie i, wfi, nop, dmb; compiled fine. Which route (call vs inline) was taken was not inspected; negative shapes (two operands, clobbers) not run.

**Open.**  `cpsi%c` builds the name from word[0][4] (index 4 of 'cpsid' is 'd'? it is the 5th char) and word[1][1]; reading word[0][4] relies on mc_ieq already having matched 5 chars, OK. word[1] length-2 'if' test is the only word[1][1] read. Not fuzzed. With a name longer than `size`, `len < size ? size-len : 0` then len>=size check returns 0 - fine.

## `parse_asm_suffix`

- hash: e1697fde14
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Splits a mnemonic string into condition-code and .w/.n width suffix, filling `suffix` and returning the suffix length (0 if none).

**Needs.**  
1. `token_str` and `suffix` non-NULL.
2. Base mnemonic consists only of letters (isalpha), digits would end the base early.
3. cond_names table is ordered so the first prefix match is right.

**Checked by.**  
1. NOTHING (function is marked unused, no caller in the tree).
2. Source L1779 `while isalpha`, no digit handling.
3. NOTHING: the loop at L1790 takes the first strncmp prefix match, e.g. 'umlal' -> 'uml'+'al' (cf. report).

**Tried.**  Dead code (`__attribute__((unused))`): cannot be exercised by any asm input, so nothing was run.

**Open.**  This is the pattern behind asm-width-suffix-on-al-ending-mnemonic-rejected.md but the live splitter is get_base_instruction_name, not this function; I did not confirm this one is dead everywhere (grep only).

## `thumb_data_proc_imm`

- hash: 5b2eb27732
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Encodes a data-processing immediate with `primary`, and if that is invalid tries `pair` with ~imm (complement) or -imm.

**Needs.**  
1. `primary` non-NULL; `pair` may be NULL.
2. is_valid_opcode distinguishes real encodings from the {0,0} failure.
3. The pair mapping is the correct identity for the op (e.g. MOV/MVN ~imm, ADD/SUB -imm, AND/BIC ~imm, CMP/CMN -imm).

**Checked by.**  
1. Source L2169 `is_valid_opcode(op) || !pair`.
2. NOTHING in this helper: each caller passes the right (pair, complement) combination.
3. imm is uint32 so -imm wraps correctly modulo 2^32.

**Tried.**  Reached when probe.c's asm bodies run through the add/sub/mov/and immediate paths; I ran no dedicated 'add r0, r0, #-4' probe so the pair path itself is unverified.

**Open.**  Whether flags/encoding semantics survive swapping op (e.g. ADDS #-1 -> SUBS #1 changes carry) is not handled here; not tested.

## `th_mov_imm_pair`

- hash: 3bc7de7984
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Adapter giving th_mov_imm the thumb_generate_generic_imm_opcode signature (ignores rn).

**Needs.**  
1. `rd` fits uint16 register number.
2. caller passes the (possibly complemented) imm for MVN.

**Checked by.**  
1. Cast at L2181 only; callers in the data-proc table.

**Tried.**  Not run directly.

**Open.**  MVN/MOV flag behaviour is decided by th_mov_imm; not read.

## `th_addw_pair`

- hash: f685777766
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Adapter calling th_addw(rd, rn, imm), dropping flags/encoding (ADDW never sets flags).

**Needs.**  
1. Caller only uses it when flags are not required to be set (non-S op, imm <= 4095).

**Checked by.**  
1. NOTHING here: ignores `flags`, so an ADDS caller reaching this fallback loses its flag update unless the caller excludes it.

**Tried.**  Not run directly.

**Open.**  Whether a flag-setting variant (adds) can be routed to this adapter (silently dropping S) was not checked in the call sites.

## `th_subw_pair`

- hash: 0ef824cbef
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Adapter calling th_subw(rd, rn, imm), dropping flags/encoding.

**Needs.**  
1. Same as th_addw_pair: only for non-flag-setting ops, imm <= 4095.

**Checked by.**  
1. NOTHING here (ignores `flags`).

**Tried.**  Not run directly.

**Open.**  Same open as th_addw_pair.

## `thumb_barrier_option`

- hash: 5c7544b070
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Parses the option of dmb/dsb/isb (a 0..15 constant or a name like sy/ish) and returns the 4-bit option, defaulting to 0xf.

**Needs.**  
1. If the next token is a numeric constant the operand is an immediate in 0..15 with no symbol.
2. A name token is looked up case-insensitively; an unknown identifier is left unconsumed (later 'end of line expected').
3. Token has a string only when tok >= TOK_IDENT (get_tok_str on constants would crash).

**Checked by.**  
1. Source L2291 range/sym check and tcc_error.
2. L2295 `tok >= TOK_IDENT` guard before get_tok_str, L2287 TOK_HAS_VALUE handles numbers.
3. NOTHING: an unknown identifier leaves tok unconsumed and returns sy (0xf).

**Tried.**  Probe uses 'dmb ish', 'isb', 'dsb sy'; separately ran 'dmb ish' via -c and objdump: f3bf 8f5b dmb ish (correct). Out-of-range / unknown names not run.

**Open.**  A typo such as 'dmb ishh' yields option 0xf then fails on trailing token (ok), but `dmb foo` against plain trailing IDENT is a leftover; behaviour for symbols with value (`dmb sym`) goes through TOK_HAS_VALUE? not run.

## `thumb_cache_preload_opcode`

- hash: 3b773a7585
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Parses pld/pli ([Rn], [Rn,#imm], [Rn,Rm{,shift}], or a literal label) and tbb/tbh ([Rn,Rm]), returning the opcode.

**Needs.**  
1. Bracket forms have 1 or 2 operands; ops[1] zero-initialised so the 1-operand form means imm 0.
2. For tbb/tbh ops[0].reg and ops[1].reg are registers.
3. Literal form: e.sym resolved or relocated (R_ARM_THM_PC12); a literal with no sym gives jump_addr 0.
4. A shift is only allowed with a register ops[1].

**Checked by.**  
1. Source L2821 form selection; the ops[] = {} initialisation L2817.
2. NOTHING: tbb with one operand (`tbb [r0]`) would use ops[1].reg = 0 (r0) silently; no nb check.
3. L2836-L2838 shift parsed only if ops[1] is a register.
4. NOTHING for literal-without-symbol (jump_addr stays 0).

**Tried.**  Probe pld_forms in /tmp/pack_reviews2/thumbasm/probe.c ('pld [r0]', '#4', [r0,r1,lsl #2]) assembled. Standalone: 'pld [r0]' f890 f000, 'pld [r0,#-4]' f810 fc04, 'pld [r0,r1,lsl #2]' f810 f021, 'tbb [r0,r1]' e8d0 f001 all disassembled as expected by objdump. Not run: literal pld, pli, tbh, malformed forms.

**Open.**  `tbb [r0]` / `pld [r0],r1` shapes untested for the missing-operand bug class (same family as the ssat finding). A negative/large pld imm is not range-checked here (th_pld_imm may).

## `thumb_vcmp_opcode`

- hash: 34af2e9cfc
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Parses `vcmp.f32/f64 Dd, Dm` operands and returns th_vcmp_f for the size taken from the mnemonic text.

**Needs.**  
1. Exactly two VFP register operands of the size given in `orig_token_str`.
2. A '.suffix' left in the token stream is skipped as two tokens.
3. The zero-compare form `vcmp.f32 s0, #0` is not required to work.

**Checked by.**  
1. Source L3498 nb_ops != 2 -> expect().
2. thumb_vfp_expect_operand at L3503-L3504 checks register class/size.
3. NOTHING for the dot-skip at L3488-L3491 (next() twice with no kind check).

**Tried.**  Probe vfp() in /tmp/pack_reviews2/thumbasm/probe.c has 'vcmp.f32 s0, s1'; also compiled standalone: eeb4 0a60 vcmp.f32 s0, s1 (correct). Zero-immediate form not run.

**Open.**  The `vcmp.f32 s0, #0` form is the known gap (asm-vcmp-zero-form-rejected.md exists; I did not re-verify it).

## `thumb_vmrs_opcode`

- hash: 262e06ebf3
- status: draft
- report: asm-ite-vmrs-vmsr-numeric-operand-segfault.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Parses `vmrs Rt, fpscr` and returns th_vmrs(Rt).

**Needs.**  
1. First operand is a core register (not APSR_nzcv, which is rejected).
2. Second operand token is an identifier spelled 'fpscr'.
3. The token after the comma has a string form (not a numeric constant).

**Checked by.**  
1. Source L3528 register check, L3535 strcmp to fpscr.
2. NOTHING for numeric second operand: get_tok_str(tok, NULL) at L3534 on a TOK_CINT crashes.

**Tried.**  vmrs r0, fpscr (in probe vfp()) assembles. Verified crash: `vmrs r0, 5` -> compiler rc 139 (SIGSEGV).

**Open.**  Also `vmrs APSR_nzcv, fpscr` is refused (vmrs-apsr-nzcv-rejected.md); not re-run. Trailing-garbage after fpscr is left to the caller.

## `thumb_vmsr_opcode`

- hash: f6a53e4e8e
- status: draft
- report: asm-ite-vmrs-vmsr-numeric-operand-segfault.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Parses `vmsr fpscr, Rt` and returns th_vmsr(Rt).

**Needs.**  
1. First token is the identifier fpscr.
2. Rt is a core register other than sp/pc (<=14, !=13).
3. First token has a string form.

**Checked by.**  
1. Source L3549 strcmp(get_tok_str(tok,NULL), 'fpscr').
2. L3557 operand check (reg > 14 || == 13).

**Tried.**  Valid form assembled (probe vfp()). Verified crash: `vmsr 5, r0` -> rc 139.

**Open.**  The crash is the same bug as vmrs (get_tok_str on a numeric tok).

## `thumb_coproc_operand_imm`

- hash: 4ce3bd954a
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Parses one immediate operand and returns it if it is a symbol-free constant <= max.

**Needs.**  
1. The operand is an immediate with no symbol.
2. Value is within 0..max (negative values must be rejected).

**Checked by.**  
1. Source L3581 immediate/sym check.
2. L3582 `op.e.v > max` (compared unsigned) so negatives also fail.

**Tried.**  Ran `mcr p15, #-1, r0, c1, c1` and `... , #-1` as opc2: both rejected ('must be in range 0..7').

**Open.**  none

## `thumb_coproc_operand_reg`

- hash: 83b7a8c5c4
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Parses one operand and returns its register number if its operand type equals `want_type`.

**Needs.**  
1. `want_type` is the exact OP_COPROC/OP_CREG/OP_REG32 type.
2. Register number is within the field (p0..p15, c0..c15, r0..r15).

**Checked by.**  
1. Source L3589 type equality.
2. NOTHING for the register range (tokens come from the asm register table).

**Tried.**  Probe coproc() uses p15/p1, c-registers and r-registers; `mcr p15, 1, r0, c1` correctly gave "expected ','" through the caller.

**Open.**  SP/PC as Rt for MCR/MRC are accepted here (architecturally constrained/UNPREDICTABLE); not tested.

## `thumb_coproc_comma`

- hash: 1303b5a1af
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Consumes a ',' or reports 'mnemonic: expected ,'.

**Needs.**  
1. Current token is ','.

**Checked by.**  
1. Source L3596 test and tcc_error.

**Tried.**  Hit through `mcr p15, 1, r0, c1` (error message verified).

**Open.**  none

## `thumb_coproc_opcode`

- hash: 4064bb6b9d
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Parses cdp/mcr/mrc/mcrr/mrrc and their '2' forms and returns the encoded opcode (opc2 optional, default 0).

**Needs.**  
1. Operand order: coproc, opc1, [Rt, Rt2 | CRd/Rt, CRn], CRm [, opc2].
2. opc1 <= 15 for CDP/MCRR/MRRC, <= 7 for MCR/MRC; opc2 <= 7.
3. CDP dest is a coprocessor register, MCR/MRC a core register.
4. Token is one of the ten coproc mnemonics (otherwise falls through to mrc).

**Checked by.**  
1. Source L3631 opc1_max; L3641/L3668 operand_imm range checks.
2. L3635-L3640/L3654 reg type checks.
3. NOTHING for the final fallback: any other token reaching it is encoded as mrc (L3671).
4. Caller dispatch (asm_opcode) selects the token.

**Tried.**  Probe coproc() assembles 'mcr p15,0,%0,c7,c10,4', 'mrc', 'cdp p1,2,...', 'mcrr p1,3,...'. I did not disassemble the result against GNU as, so the encoded bit patterns are unchecked here.

**Open.**  Trailing tokens after the last operand are left to the caller; SP/PC as Rt not rejected; encodings of the '2' variants unverified.

## `thumb_vcvt_opcode`

- hash: ca2e1a0203
- status: draft
- report: asm-conditional-vcvt-rejected.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Builds a vcvt/vcvtr/vcvta/n/p/m opcode from the dotted mnemonic types (dest.src) and two VFP register operands, patching rounding-mode bits.

**Needs.**  
1. `orig_token_str` is the full mnemonic 'vcvt[rm].<dst>.<src>' with two dots.
2. Exactly two operands of the sizes th_vcvt_convert expects.
3. Rounding-mode letter only with an integer destination (s32/u32); mlen 4 or 5 only.
4. Mnemonic has no condition suffix (otherwise rejected).

**Checked by.**  
1. Source L3693 two-operand count, L3699 result.size == 0 -> tcc_error unsupported.
2. L3715-L3724: mode letter / to_int check else 'unsupported VFP instruction'.
3. NOTHING for operand register classes (ops[0].reg/ops[1].reg used with no type check).
4. NOTHING: a condition suffix (vcvtne) reaches the L3723 error even when valid inside an IT block.

**Tried.**  Standalone -c + objdump: vcvt.s32.f32 s0,s1 -> eebd 0ae0, vcvtr.s32.f32 -> eebd 0a60, vcvta.u32.f32 -> febc 0a60, vcvt.f32.s32 -> eeb8 0ae0 (all as objdump disassembles). `vcvt.f32.u32 s0` (one operand) gives 'two operands expected'. Conditional vcvt was not rerun; the report matches the L3723 error text.

**Open.**  The rewrite of result.opcode in the 'a/n/p/m' branch masks 0xffff0000 etc. and was only checked for vcvta.u32.f32, not n/p/m or s32 with f64; with a src of f64 not run. Half-precision/fixed forms are in other reports.

## `thumb_ssat_opcode`

- hash: a96ac460f5
- status: draft
- report: asm-ssat-usat-operand-range-unchecked.md, asm-ssat-pkhbt-missing-operand-count-check.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Parses `ssat/usat Rd, #sat, Rn{, shift}` and returns th_ssat/th_usat.

**Needs.**  
1. Three operands were parsed (Rd reg, immediate, Rn reg).
2. sat in 1..32 (ssat) / 0..31 (usat), shift LSL 0..31 or ASR 1..31, Rn not SP/PC.
3. ops[1] is an immediate (e.v valid).

**Checked by.**  
1. NOTHING: process_operands return value discarded at L3747, `Operand ops[3]` is uninitialised.
2. NOTHING (ranges): values go straight to th_ssat (matches asm-ssat-usat-operand-range-unchecked.md).
3. NOTHING: no check that ops[1] is immediate.

**Tried.**  Probe bits() has 'ssat %0,#8,%1' and 'usat %0,#7,%0' (assemble). Verified missing-operand bug: `ssat r0, #8` -> f302 0007 'ssat r0, #8, r2'; `ssat r0` -> 'ssat r0, #16, r2'; `usat r0, #8` -> usat r0,#8,r2 (stack garbage in Rn). See /tmp/pack_reviews2/thumbasm.findings.md #1.

**Open.**  Range report already open; the missing-operand-count bug is new and only filed in my findings file (not in docs/bugs/).

## `thumb_tt`

- hash: 9a6f07e2e7
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Parses `tt/tta/ttt/ttat Rd, Rn` and returns th_tt with the A/T bits derived from the mnemonic.

**Needs.**  
1. Two operands are present (both registers).
2. Token is one of tt/tta/ttt/ttat (else a plain tt).

**Checked by.**  
1. Source L3772 `nb_ops < 2 -> expect()` (noreturn; return after it is dead).
2. NOTHING for operand kind: ops[].reg is used without a register type check.

**Tried.**  Probe secure() assembles all four; `tt r0` -> 'two operands expected', `tta r0, r1, r2` -> 'end of line expected'; `tta r0, r1` -> e841 f080 (objdump 'tta r0, r1').

**Open.**  `tt r0, #3` (immediate operand) uses ops[1].reg unchecked; not run.

## `thumb_bitmanipulation_opcode`

- hash: 32f7687092
- status: draft
- report: asm-bfi-sbfx-lsb-width-unchecked.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Parses `bfi/sbfx Rd, Rn, #lsb, #width` and returns th_bfi/th_sbfx.

**Needs.**  
1. Four operands: two registers then two immediates.
2. 0 <= lsb <= 31 and 1 <= width <= 32-lsb.
3. No symbolic immediates.

**Checked by.**  
1. Source L3802 nb_ops < 4 and L3808/L3813 register/immediate type checks.
2. NOTHING for ranges.
3. NOTHING for e.sym.

**Tried.**  Probe bits() uses bfi/sbfx with valid values. Verified bug: `bfi r0,r1,#30,#8` -> f361 7085 (objdump: bfi r0,r1,#30,#4294967272, UNPREDICTABLE), `bfi r0,r1,#4,#0` -> f361 1003, `sbfx r0,r1,#0,#33` -> `sbfx ... #0,#1` (wrapped). See /tmp/pack_reviews2/thumbasm.findings.md #2. No existing docs/bugs entry found.

**Open.**  Other tokens (ubfx, bfc) reach `return {0,0}` here; related to asm-ubfx-uxtab-mnemonics-unknown.md. Report field left as none since the range bug isn't filed in docs/bugs yet.

## `thumb_pkhbt_opcode`

- hash: ae2bd55e83
- status: draft
- report: asm-ssat-pkhbt-missing-operand-count-check.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Parses `pkhbt/pkhtb Rd, Rn, Rm{, shift}`; pkhtb with no shift becomes pkhbt with swapped sources; checks LSL/ASR shift kind.

**Needs.**  
1. Three operands parsed.
2. pkhbt allows only LSL, pkhtb only ASR; shift amount in range.
3. Operands are registers.

**Checked by.**  
1. Source L3836/L3844 shift kind checks.
2. NOTHING: process_operands result ignored at L3830 (`Operand ops[3]` uninitialised).
3. NOTHING for shift value range (0..31 / 1..32).

**Tried.**  Probe bits() has pkhbt with lsl #8 and pkhtb without shift; standalone `pkhtb r0,r1,r2` -> eac2 0001 pkhbt r0,r2,r1 as designed. Verified bug: `pkhbt r0, r1` -> eac1 0052 (UNDEFINED), `pkhbt r0` -> ead0 0052, same family as thumb_ssat_opcode (findings #1).

**Open.**  Not filed in docs/bugs/; only in my findings file.

## `thumb_data_shift_opcode`

- hash: 35d4b4c6dd
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Parses asr/lsl/lsr/ror/rrx (and the flag-setting 's' forms), expands 1/2-operand forms, picks flags and encoding, and returns a th_mov_reg with the shift.

**Needs.**  
1. 1..3 operands; first two are registers; third is an immediate or a register.
2. Immediate shift amount in the range valid for the type (checked by th_mov_reg).
3. Outside an IT block a non-S shift must use the 32-bit encoding; inside one S needs 32-bit.
4. RRX ignores a third operand.

**Checked by.**  
1. Source L4178-L4181 operand expansion; L4191 register check (expect).
2. NOTHING for nb_ops==0 (ops[0] read uninitialised? process_operands returns 0 and ops[] is uninit: not tested).
3. L4233/L4247 IT-block/S-variant encoding rules.
4. th_mov_reg: shift value range.

**Tried.**  Probe shifts() uses lsl #3, lsrs, ror reg, rrx; standalone `lsls r0,r1,#31` -> 07c8 (16-bit), `rrx r0,r1` -> mov.w r0,r1,rrx; `lsl r0,r1,#32` -> 'cannot be encoded'. `asr r0,r1,#0` assembles as mov.w r0,r1 (GNU as emits the identical `ea4f 0001 mov.w r0, r1`).

**Open.**  asr #0 matches GNU as (verified). The 0-operand case was not run. IT-block flag handling untested.
