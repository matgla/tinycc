# source/backend/arch/arm/thumb/thop_adr.c

## `th_adr_imm`

- hash: 31a5adb3a4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Encodes `ADR Rd, #imm` (imm = distance from Align(PC,4); T1 16-bit 0..1020 step 4, T3 ADDW-form 0..4095, T4 SUBW-form -1..-4095) via the generic table engine; returns size 0 / error text if no variant fits.

**Needs.**
1. imm is the offset from Align(PC,4) (PC = instr address + 4) to the target; the callers compute it that way (asm: `st_value - (ind & -4) - 4`; setjmp: `resume - ((adr+4) & ~3)`).
2. Positive imm selects T1 (multiple of 4, <1024, rd low) or T3 (<4096, rd != PC), negative imm selects T4 (>= -4095); imm 0 never picked as T4.
3. ENFORCE_ENCODING_16BIT/32BIT restricts the variant; a 16-bit request with a value T1 cannot hold is an error, not a silently truncated word.
4. T3/T4 immediate scattering (i:imm3:imm8) and the Rd field are placed correctly; the rd constraint (no PC, T1 low only) holds.
5. The later R_ARM_THM_ALU_PREL_11_0 relocation (forward labels / extern syms) can rewrite the ADD/SUB form and addend consistent with what this encodes.
6. Instruction size chosen does not change the offset the caller already computed (PC is +4 for both widths).
7. The setjmp window: nothing but the following 4 instructions sits between ADR and the resume label.

**Checked by.**
1. arm-thumb-asm.c:2041 (aligned_ind - 4), arm-thumb-call.c:5374-5376, 5444-5446 (adr_pc & ~3); NOT checked inside th_adr_imm itself.
2. thumb.h thop_try_imm (is_signed branch rejects simm >= 0; scale_log2 mask; width check), thumb.c:746 first-match walk narrow->wide.
3. thumb.c thop_emit_in enc checks (lines ~656-665); value failure falls to thop_emit_error_in.
4. thumb_shapes_def entries thop_shapes_def.h:9-35; th_packimm_3_8_1 (not read, only exercised by the tests below).
5. arm-link.c:300-345 reads addend from the encoding (sign from hi&0x80) and rewrites s/i/imm3/imm8; read, plausible.
6. NOTHING stated in code; holds by construction (PC = addr+4 for 16/32 bit).
7. arm-thumb-call.c:5389 `ind != resume_label_addr` -> tcc_ice (a guard, only converts to an ICE).

**Tried.**
- adr/adr.w to forward and backward local labels at 4 different alignments (out/p1-p4.c): same.
- backward and forward distances 1018, 1020, 1022, 4000 plus .w (out/q1-q4.c): same, T1/T3/T4 all exercised.
- label+4 / label-4 (out/r1.c): same.
- `adr %0, 1f; .space 1100` forward, T3 forced by range (out/r4.c): same.
- __builtin_setjmp / longjmp with several live values (out/s1.c, s3.c): same.
- nested-function nonlocal goto (out/s2.c): output right (my first expectation was wrong, tcc's 1005 is correct). The judge's `o0` for s2.c and r2.c compares with the stated `// expect:` line, not a host: verifier checked both; r2.c's 6 is right (tcc and arm-none-eabi-gcc encode the same 16-bit `a002` ADR at an aligned address: 0x10 - 0xa).
- extern/global data symbol with adr.w (out/r3.c): link error "ADR relocation out of range" because .data is ~256MB from .text; invalid program, not a bug.

**Open.**
- Only a 4-line wrapper; real work is in thop_emit_in/thop_try_imm/th_packimm_3_8_1 which I read but did not fuzz (INT_MIN imm: `-simm` is signed-overflow UB in thop_try_imm, unreachable from the callers seen).
- `adr r0, <constant>` with no symbol silently encodes jump_addr = 0 (arm-thumb-asm.c:2034-2052 only sets it when e.sym); not tried, may be a missing diagnostic.
- `add rd, pc, #imm` alias (r2.c) was not judged against a real expectation; the "6" vs "8" difference is my wrong expectation, not shown to be a bug.
- Relocation path for forward labels resolved at link (R_ARM_THM_ALU_PREL_11_0, negative addend flipping ADD<->SUB) was read, not run.
- Weak: only the asm and setjmp callers ran; no program with high registers (adr r8) or adr inside IT blocks.
