# source/backend/arch/arm/thumb/thop_system.c

## `clz_emit`

- hash: d976495f7e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds the T32 CLZ word: base | Rm<<16 | Rd<<8 | Rm (Rm duplicated as the architecture requires).

**Needs.**
1. rd and rm are 0..15 and not SP/PC (UNPREDICTABLE).

**Checked by.**
1,2: thop_emit_in rd/rm constraint check (thumb.c thop_reg_ok); callers pass allocated registers.

**Tried.**  p1.c (clz %0,%1 of 1 gives 31): same, 3 of 3 lines.

**Open.**  nothing

## `th_nop`

- hash: 01fb94b49d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the NOP encoding (T16, or the .w form when 32-bit is forced).

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  Asm/judge program p1.c ran it; encodings read with objdump.

**Open.**  nothing

## `th_sev`

- hash: eea62c7701
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the SEV encoding (T16, or the .w form when 32-bit is forced).

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  Asm/judge program p1.c ran it; encodings read with objdump.

**Open.**  nothing

## `th_wfe`

- hash: 72c5de3d37
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the WFE encoding (T16, or the .w form when 32-bit is forced).

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  Asm/judge program p1.c ran it; encodings read with objdump.

**Open.**  nothing

## `th_wfi`

- hash: bbe33ceea5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the WFI encoding (T16, or the .w form when 32-bit is forced).

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  out/p2.c (wfi, wfi.w in a branch never taken): same, 4 of 4 lines; objdump: bf30, f3af 8003. (p1.c did not run it.)

**Open.**  nothing

## `th_yield`

- hash: caa3bdead1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the YIELD encoding (T16, or the .w form when 32-bit is forced).

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  Asm/judge program p1.c ran it; encodings read with objdump.

**Open.**  nothing

## `th_svc`

- hash: 9534c02edb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns SVC #imm8 (0xdf00|imm).

**Needs.**
1. imm <= 255.

**Checked by.**
1: thop_emit_in thop_try_imm width 8 rejects larger values; the asm path then reports 'instruction cannot be encoded'.

**Tried.**  Compile only (the judge rejects any program containing `svc`: a.c `rejected forbidden: svc`): svc #5 gives df05; svc #300 -> 'instruction cannot be encoded'.

**Open.**  unreachable: the only caller is the inline-asm `svc` mnemonic (arm-thumb-asm.c:3901-3902, TOK_ASM_svc); the judge refuses every program containing `svc`/`swi` by design (scripts/review_pipeline.py:58 FORBIDDEN, :566-568), so no judged build runs it. Checked by objdump only (rework 2026-12-10).

## `th_bkpt`

- hash: 113c9285a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns BKPT #imm8 (0xbe00|imm).

**Needs.**
1. imm <= 255.

**Checked by.**
1: thop_try_imm width 8.

**Tried.**  bkpt #256 -> error diagnosed.

**Open.**  Deciding, nothing open.

## `th_udf`

- hash: 0f3a972713
- status: draft
- report: asm-math-opcode-operand-kind-unchecked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns UDF: T16 (imm8) when imm<=0xff and not forced wide, else UDF.W with imm12 and imm4.

**Needs.**
1. imm <= 0xffff for the T32 form.
2. A requested wide encoding is honoured.

**Checked by.**
1: NOTHING (imm>>12 is masked with 0xf, upper bits are dropped).
2: line 133.

**Tried.**  out/p2.c (udf #3, udf.w #0x1234, never executed): same, 4 of 4 lines; objdump de03, f7f1 a234. udf #70000 gives udf.w #4464 (0x1170) silently (compile only; a.c was rejected by the judge for svc): known report asm-math-opcode-operand-kind-unchecked.md.

**Open.**  Deciding. Only caller with a variable is the asm parser; trap_mop passes 0xfe.

## `th_cps`

- hash: f1c80b6349
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns CPSID/CPSIE T16 (0xb660, im at bit 4, I bit 1, F bit 0); first parameter named 'enable' is actually 'disable' (rd goes to the im bit).

**Needs.**
1. enable param is 1 for CPSID, 0 for CPSIE.
2. i and f are 0 or 1.

**Checked by.**
1: caller arm-thumb-call.c passes code[4]=='d'.
2: thop_try_imm width-1 check; callers pass boolean values.

**Tried.**  cpsid i/cpsie f/cpsid if via asm give b672/b661/b673, as the architecture says.

**Open.**  Deciding (encoding). Name 'enable' is misleading but the result is right. i=f=0 yields a CPS with no effect; callers exclude it (code[5]).

## `th_clrex`

- hash: 76432353b1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the CLREX encoding (fixed T32 word).

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  Asm/judge program p1.c ran it; encodings read with objdump.

**Open.**  nothing

## `th_csdb`

- hash: d06c63af05
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the CSDB encoding (fixed T32 word).

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  Asm/judge program p1.c ran it; encodings read with objdump.

**Open.**  nothing

## `th_dmb`

- hash: bbaaa6f51d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial wrapper emitting `TH_DMB` with barrier option immediate `option`.

**Needs.**  None beyond the types (closed `arm-thumb-asm.c:thumb_barrier_option` fixes for numeric and named options hold).

**Checked by.**  `thumb.c:746` (`thop_emit_in` checks `IMM_RAW` width 4 via `THOP_SHAPE_BARRIER` in `thop_shapes_def.h:1115-1122`).

**Tried.**  `out/barrier_ok.c` (`same`, 2 of 2 lines ran; verifies `dmb sy`, `dmb ish`, `dmb 15`).

**Open.**  Nothing.

## `th_dsb`

- hash: 81d87625dc
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial wrapper emitting `TH_DSB` with barrier option immediate `option`.

**Needs.**  None beyond the types (closed `arm-thumb-asm.c:thumb_barrier_option` fixes for numeric and named options hold).

**Checked by.**  `thumb.c:746` (`thop_emit_in` checks `IMM_RAW` width 4 via `THOP_SHAPE_BARRIER` in `thop_shapes_def.h:1115-1122`).

**Tried.**  `out/barrier_ok.c` (`same`, 2 of 2 lines ran; verifies `dsb sy`, `dsb ishst`, `dsb 14`).

**Open.**  Nothing.

## `th_isb`

- hash: f4987de74e
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial wrapper emitting `TH_ISB` with barrier option immediate `option`.

**Needs.**  None beyond the types (closed `arm-thumb-asm.c:thumb_barrier_option` fixes for numeric and named options hold).

**Checked by.**  `thumb.c:746` (`thop_emit_in` checks `IMM_RAW` width 4 via `THOP_SHAPE_BARRIER` in `thop_shapes_def.h:1115-1122`).

**Tried.**  `out/barrier_ok.c` (`same`, 2 of 2 lines ran; verifies `isb sy`, `isb 15`).

**Open.**  Nothing.

## `th_ssbb`

- hash: eb72ef2f29
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the 4-byte opcode 0xf3bf8f40 (SSBB = DSB with option 0).

**Needs.**  none beyond the types

**Checked by.**  none: constant table entry, checked against the ARMv8-M encoding by reading.

**Tried.**  out/v2.c (verifier): inline-asm `ssbb` in a function; `same`, th_ssbb ran.

**Open.**  nothing

## `th_it`

- hash: e04da3389d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the 16-bit IT opcode 0xbf00 | cond<<4 | mask (thop_shapes_def.h THOP_SHAPE_IT: cond at bit 4, 4-bit raw mask at bit 0).

**Needs.**
1. cond is a 4-bit condition, not AL/0xF (IT AL with a 'then' slot is fine, 0xF is not valid).
2. mask is a valid IT mask (non-zero, trailing-one form); callers pass 0x8 (one instruction).
3. The IT block is followed by exactly the number of instructions the mask says and none of them is a branch/IT-forbidden 32-bit form.

**Checked by.**
1. arm-thumb-call.c: select emitter (4453/4477), which passes cond or cond^1 from an IR condition. The function itself does not check; the shape's raw width only truncates/ORs.
2. Callers' literal 0x8 (arm-thumb-call.c 4453, 4477; arm-thumb-alu.c IT NE/EQ sites). arm-thumb-alu.c 3633/3651 pass an ITE mask and arm-thumb-asm.c 1887 a mask from thumb_build_it_mask; th_it itself checks nothing.
3. NOTHING in this function; caller emits one instruction after it.

**Tried.**  Read the shape table only. No program: the cond reaching it comes from compare-conditions, never AL, and the mask is a constant; I found no program in which a wrong value arrives. Verifier: out/v1.c (`a == b ? c : c + 7`, `a != b ? ...` selects) and out/v2.c (inline asm `it eq` + `moveq`), both `same` with th_it run.

**Open.**  Whether 4-bit truncation of an out-of-range cond/mask is silent (oversized values would corrupt neighbouring bits); not reachable from the two callers seen.

## `th_clz`

- hash: 7d406f3e29
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the 32-bit CLZ T1 opcode 0xfab0f080 | rm<<16 | rd<<8 | rm via clz_emit.

**Needs.**
1. rd and rm are 0..14 (not SP/PC): clz_emit does not mask, so a larger value would spill into neighbouring fields.

**Checked by.**
1. arm-thumb-alu.c: caller of TCCIR_OP_CLZ (allocated core registers); arm-thumb-asm.c 2163 checks that operands are registers only. NOTHING checks the range of the register number in clz_emit itself.

**Tried.**  Compared the encoding by reading against the ARM ARM (Rm repeated in bits 19:16 and 3:0, Rd in 11:8): correct. Verifier: out/v1.c (`__builtin_clz` over 1, 2, 0x80000000, 0x10000, 0x7fffffff, 3) and out/v2.c (inline-asm `clz %0, %1`), both `same` with th_clz run. Assembler path with sp/pc not pursued.

**Open.**  Inline-asm `clz r0, pc` (ops[].reg == 15) is not rejected here; not tried, no program budget spent.
