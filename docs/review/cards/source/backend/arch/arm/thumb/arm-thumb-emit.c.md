# source/backend/arch/arm/thumb/arm-thumb-emit.c

## `load_from_base`

- hash: 4f6326098a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Loads a 1/2/4/8-byte value from [base +/- fc] into r (and r1 for 64-bit), using LDRD on frame bases, an LDR pair otherwise, and a scratch register for offsets the immediate forms refuse.

**Needs.**
1. 64-bit with no explicit high register: the scratch high register is not r, base, or anything live.
2. 64-bit: the base is not overwritten by the low load before the high load reads it (base == r or r1 gets a copy).
3. LDRD only if the address is 4-byte aligned (frame bases only, offset multiple of 4, <=1020) and Rt != Rt2.
4. Negative offsets (sign): the high word is at -(fc-4), and LDRD uses the subtract form.
5. Offsets the immediate form refuses fall back to register-offset loads with a scratch not equal to r/base/r1.
6. When a scratch is saved with a PUSH and base is SP, every SP-relative offset used afterwards is biased by 4.
7. Signedness and width: byte/halfword loads pick the sign- or zero-extending form from is_unsigned, in both the immediate and the register path.
8. The load-cache shortcuts (strldr_cache, frame_word_pair_rewind) elide or fuse a load only when the register really already holds the value / the pair is adjacent.
9. is_64bit is derived from btype or r1: a 32-bit load with a stale r1 >= 0 is never treated as a pair.

**Checked by.**
1. 2556 (scratch excludes r and base; high register of the pair is not excluded from r1 NONE case other than via r) -- doubtful: only exclude r and base.
2. 2563-2568.
3. 2579-2581 (frame_word_base, fc&3, fc<=1020, r != ir_high); the unaligned-pointer case is guarded by frame_word_base at 1155.
4. 2583, 2605 (fc_high = fc-4 with sign=1); NOTHING for sign with fc < 4 (offset not 4-aligned, not reachable from frames).
5. 2594-2601, 2606-2613 (exclude r, base, ir_high), 2645.
6. Mostly outside this function: get_scratch_reg_with_save (arm-thumb-gen.c:2194-2215) saves a scratch with STR to the reserved scratch area when FP is omitted, so SP does not move; its PUSH fallback (slot out of STR range in a frame > 4 KB) is NOTHING here: the saves at 2556 and 2566 are not accounted for in later loads from base==SP. th_offset_to_reg_ex (669-674) biases only its own push.
7. 2625-2635 and 2647-2659.
8. arm-thumb-gen.c strldr_cache_try_match_ldr (not re-read); 1185-1195.
9. 2540 -- NOTHING: r1 >= 0 with a non-64-bit btype goes to the pair path; callers pass r1 NONE for 32-bit (arm-thumb-mem.c:105 dest.is_64bit).

**Tried.**
- a1.c, c1.c, c2.c, c3.c: packed structs, 64-bit/double via pointer, base==dest low/high, loops: same.
- a2.c, a3.c, a7.c: 64-bit/double locals, struct params, stack params at offsets > 1020: same.
- a5.c, a4.c(missed): many live 64-bit values via pointers, register pressure: same.
- a6.c: globals, short/signed/unsigned loads at large symbol offsets: same.
- b1.c, b2.c: >4 KB frames, narrow loads through the register-offset path, alloca (FP base): same.
- b3.c, b4.c: 9 KB struct by value/pointer: same / missed.

**Open.**  Lines 2556-2557 (scratch high register, r1 NONE) did run, in a2.c, a3.c, a7.c and c3.c (verifier's judge run), and the restore of a saved high scratch (2588-2589) ran in a3.c and c3.c, all `same`; the PUSH fallback of the save (frame > 4 KB with the scratch slot out of range) with base == SP was not reached, so condition 6 stays attacked, not guarded, for that case. The negative-offset LDRD (puw 4) and the restore of a saved base copy (2587) were not reached. No new bug found; "weak" for conditions 1, 6.

## `ot`

- hash: 1c580b6f81
- status: draft
- report: strexb-decoded-as-strd-bogus-cache-entry.md, su-sp-delta-matches-ldr-str-imm12.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Emits one Thumb instruction (2 or 4 bytes) and returns its size, after updating the MOV-equivalence, STR/LDR and known-immediate caches, the -Os outliner capture, the IT-block and literal-pool bookkeeping and the stack-usage tracker. In a dry run it only advances `ind`.

**Needs.**
1. After an unconditional write, every cache entry that mentions the written register (Rd, Rt, Rt2, and the base of a write-back form) is dead, and the entries for the new value are only recorded when they are true.
2. A store drops every strldr entry its bytes can reach (8 for STRD), and a store with write-back or a form the decoder does not understand drops them all.
3. Inside an IT block nothing is recorded as an equivalence; writes are treated as "may or may not happen". The pending count must stay exact for the whole block.
4. Instructions that write memory/registers the decoder cannot see (BL, LDM, MULL, STREX, ...) reset all caches. A wrong "writes nothing" or "writes one register" classification is a stale cache.
5. A literal pool is never flushed inside an IT block, and dry and real pass flush at the same places so `ind` agrees.
6. The outliner suppress path keeps `ind`/`code_size` identical to the emitting path.
7. -fstack-usage depth follows SP moves of every encoding the backend emits.
8. R9 is not written when it holds the GOT pointer.

**Checked by.**
1. 325-347 (LDR/MOV), 419-431 (generic dest); write-back Rn of LDRD/STRD W=1: NOTHING (369-373, 380-393 ignore P/W; the generator only emits puw 4/5/6 with offset 0 or negative, so it is not reachable from C that I found).
2. 331 record_access (puw != 6 resets), 380 invalidate_mem(8); STREX decoded as STRD: known report.
3. 265-301 and 305-310; the dest<0 branch (296-298) calls mov_equiv_reset_all(), which zeroes mov_equiv_it_pending, and 301 then decrements it to -1: the rest of the IT block would then be recorded as unconditional. NOTHING guards this; I could not make the branch run (no stores or T1 LDR/STR imm5 are emitted inside an IT block by the select code, only SP-relative LDR, MOV, MOVW and literal loads, all of which thumb_decode_dest_reg decodes).
4. 419-431 for the unknown case; thumb_decode_dest_reg returns -1 by default (conservative). LDRD branch 361-374 ignores write-back and treats LDREX/TBB as LDRD (harmless: Rt2 field is 0xF/0).
5. 464-486, 501, 521 (op_in_it_block); suppress path 447-452 returns before line 465-486: no pool check and th_ot_last_in_it/th_last_insn are not updated there: NOTHING (relies on the outliner rejecting windows with pool bytes).
6. 447-452 (ind and code_size advance together).
7. th_su_sp_delta 94-140; STR.W/LDR.W [SP,#imm12] mistaken for write-back: known report.
8. 242-249 under CONFIG_TCC_CHECKS only; thumb_decode_dest_reg does not see LDM/POP.W/MULL/MRS etc., so an R9 write by those is not caught: NOTHING (checker only).

**Tried.**
- out/s1.c, s2.c: selects with spilled values and a call between, -O1/-O2: same, IT paths did not run.
- out/t1.c: ITE with register arms, ternaries on pointer loads: same; IT path ran (270-293), 296-298 did not.
- out/u1.c, v1.c: `sink = c ? x : y; return y;` with address-taken slots at -O0 so the ITE holds two SP-relative LDRs: same (v1 first gave an irexec verdict on `a == b`, an address comparison, not on ot; rewritten as `a == 0 && b == 0`, then same).
- out/w1.c-w3.c: inline asm `strd [r],#8` / `[r,#8]!` followed by loads through the base: same / o0 only because my own expected line was wrong (arr[0] is written by the first call); asm does not go through ot() at all (lines 375/380 never ran).

**Open.**  Weak: ot is hit by every instruction, but the IT-block reset path (296-298, and the pending-count underflow it causes), the STRD/LDRD branches (361-393), the CONFIG_TCC_CHECKS R9 check (244-248), the outliner suppress path (449-451), and the pool flush paths (480, 503, 523) never ran in my 8 programs. The -Os outliner and pool-flush interplay were not tried. th_su_* was only read, not run (no -fstack-usage program).

## `load_full_const`

- hash: 45c5d81c40
- status: draft
- report: select-equal-slot-arms-drops-second-it-load.md, literal-pool-ldrld-width-dedup.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: fact

**Says.**  Emits code leaving a 32/64-bit constant or &sym+addend in r (r1), via the literal pool, reusing a register
that the imm_cache says already holds that symbol address.

**Needs.**
1. No instruction is left out while an IT block is pending.
2. A register fact is recorded only for an unconditional write.
3. A cached register still holds the value (every clobber and merge invalidates it).
4. A pool word is shared only by loads with the same symbol, value and width.
5. patch_position is the position of the emitted load, not of a pool flushed before it.
6. The pool is placed within range of the load, and never inside an IT block.
7. Dry and real passes emit the same size.
8. The addend is applied exactly once for each relocation kind.
9. Live flags survive the added instructions.
10. Scratch and anchor registers never overlap r.

**Checked by.**
1. NOTHING (lines 2039-2040).
2. NOTHING (lines 2048-2050, 2119-2124).
3. arm-thumb-emit.c: ot() decode; ir/codegen.c:5197-5200; arm-thumb-asm.c:618.
4. Symbol and value: 2130; width: NOTHING (literal-pool-ldrld-width-dedup.md).
5. 2112-2113.
6. arm-thumb-emit.c: ot() (flush test and IT window).
7. 2030, 2059. A failed registration (2068) changes `sym` in the real pass only: NOTHING, not reachable by a test I know.
8. arm-link.c:656, 678 overwrite the GOT word, so 2257 / 2277 add once; 2160.
9. flags_safe() at 2047, 2216-2300.
10. 2223, 2229, 2284.

**Tried.**
1, 2: out/a.c, c.c, d.c, g.c are o0: the known bug docs/bugs/select-equal-slot-arms-drops-second-it-load.md
(symaddr-cache-used-inside-it-block.md is its duplicate). c.c is also wrong at -O1, -O2, -Os; a, d, g are right there. out/b.c, e.c (stores through pointers, volatile spilled select
result): same.
4, 7: nothing run.

**Open.**  The judge builds non-PIC, so the PIC, text/data separation, rodata anchor and SB-relative paths
(2078-2095, 2154-2306 except ABS32) and the LDRD form (2110) did not run. 1/2 fail at -O1 and above too (out/c.c, the SELECT result kept in r0 under register pressure).

## `ggoto`

- hash: 0252d2735f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Pops the vstack top and emits TCCIR_OP_IJUMP with it as source.

**Needs.**  1. vtop is the target address value.
2. The IR op is lowered by tcc_gen_machine_indirect_jump_mop.

**Checked by.**  1. frontend callers (goto *expr) push the value; no check here.
2. codegen.c: case TCCIR_OP_IJUMP.

**Tried.**  computed-goto loops with many live values (out/a3.c, out/a4.c = out/a1.c without the VLA alignment term): same at every level, 5/5 lines. out/a1.c itself is o0 only through `v()`, the aligned VLA (vla-aligned-attribute-ignored.md).

**Open.**  nothing

## `tcc_gen_machine_indirect_jump_mop`

- hash: 4f88343bb7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loads the target into a register and emits BX, restoring any scratch saves before the branch.

**Needs.**  1. Target register is not clobbered by the scratch restore.
2. Register pushed as scratch is popped before BX (stack balanced).
3. IP is not live as the target's source operand for another purpose.

**Checked by.**  1. line 832-835: copies to IP, then releases.
2. line 834: mach_release_all before bx.
3. line 825: IP is excluded from ensure_in_reg so IP is free (the copy itself uses IP only when scratches were taken).

**Tried.**  out/a3.c: 10/10 lines ran, same as hosts; out/a4.c: 6/10 (832-835 not), same.

**Open.**  Whether mach_ensure_in_reg with a deref operand and a pushed scratch could pick IP as target: not constructed.

## `tcc_gen_machine_switch_table_dry_run_size`

- hash: d569ebf5b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 14 + 4*entries, the bytes of the SWITCH_TABLE dispatch.

**Needs.**  1. Matches the bytes the _mop emits: LSL.W 4 + ADD 2 + LDR.W 4 + ADD 2 + BX 2 = 14.
2. The ADD reg,reg,PC stays 16-bit (rt=IP, rd==rn).

**Checked by.**  1. line 848 vs lines 885-889 (ENFORCE_ENCODING_32BIT on LSL and LDR; ADD NONE).
2. NOTHING enforces 16-bit ADD; with rt=IP rd==rn it picks T2 (16-bit).

**Tried.**  out/a3.c, out/a4.c: switches of 8-9 cases, same at all levels.

**Open.**  Alignment padding between preamble and table not examined.

## `tcc_gen_machine_reserve_pool_bytes`

- hash: 03eb24ff8a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Flushes the literal pool before an upcoming region if the pool would go out of range.

**Needs.**  none beyond the types (its soundness is that of th_literal_pool_reserve_upcoming_bytes, outside this group)

**Checked by.**  n/a

**Tried.**  out/a3.c ran it.

**Open.**  Callee not read.

## `tcc_gen_machine_switch_table_mop`

- hash: 9b6c9bbe49
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Emits the 14-byte dispatch preamble through IP and reserves 4 zero bytes per entry, recording table_code_addr.

**Needs.**  1. Index is in a hardware register and not corrupted by the sequence.
2. Preamble and table are contiguous so the PC-relative offsets (#6 load, +PC) hit the table (no pool flush inside).
3. Emitted size equals dry_run_size.
4. Table entries are patched later by codegen.c.

**Checked by.**  1. line 878 error check; IP used as scratch, line 883.
2. reserve_pool_bytes called by the caller in codegen.c.
3. NOTHING asserts it; line 848 constant matches by inspection.
4. codegen.c backpatch (not read).

**Tried.**  switch programs out/a3.c, out/a4.c: same, 21/22 lines. Line 879 (the internal error) not reached, as expected.

**Open.**  Index being IP itself: mach_ensure_in_reg called with exclude mask 0, so index_reg may be R_IP and `LSL ip, ip` is still fine. Large tables not tried.

## `tcc_gen_machine_switch_load_dry_run_size`

- hash: 011574cefb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 8, bytes of the SWITCH_LOAD dispatch.

**Needs.**  1. Literal-pool LDR (4) + LDR.W (4) is what the _mop emits.
2. Pool-flush bytes that load_full_const might add are not counted.

**Checked by.**  1. lines 965 and 969.
2. NOTHING.

**Tried.**  out/a1.c/a4.c sl() returns per case and does not become SWITCH_LOAD; out/a5.c sl() (each case assigns r, then break) does: 2/2 lines, same.

**Open.**  A pool flush inside load_full_const when the pool is near range: not constructed.

## `tcc_gen_machine_switch_load_mop`

- hash: ad647ac407
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Loads values[index] from the rodata table into dest via LDR.W dest,[ip,index,LSL#2].

**Needs.**  1. Index is in a hardware register that is not IP.
2. dest register differs from index and IP, or write-back is done.
3. Table base is loaded into IP without its literal load going out of range.

**Checked by.**  1. line 950-952.
2. lines 960-961, 972.
3. load_full_const (outside the group); NOTHING here.

**Tried.**  out/a5.c sl(): 14/16 lines (946, 952 error paths not), same at every level. out/a1.c sl() does not reach it.

**Open.**  Spilled dest under high pressure not constructed.

## `gsym_addr`

- hash: b963349418
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Patches every branch of the chain t to jump to a.

**Needs.**  1. t is a valid chain (end is 0 or -1).
2. Each th_patch_call handles the branch kind and range.

**Checked by.**  1. loop `t > 0`, line 981.
2. th_patch_call (ICE on unhandled kind / out-of-range).

**Tried.**  not run by any program (a3, a4, a5: "did not run"). In IR mode its only caller gsym() is reached from tcc_machine_load_jmp_result (arm-thumb-emit.c:2528) and the non-IR branch of cond.c:91; no short program found.

**Open.**  unreachable (rework 2026-12-10, claude-opus-5-5): its only caller is gsym (suppress.c:33). gsym is called from tcc_machine_load_jmp_result (arm-thumb-emit.c:2528), which has no caller in source/, and from cond.c:91 (expr_landor) only when tcc_state->ir is NULL, i.e. a file-scope constant expression: there t starts at 0 (cond.c:48; -1 only with ir, cond.c:52-53) and only a non-constant operand would add a jump (cond.c:71), which a file-scope initializer refuses (`int g = &weak && 1;`: "initializer element is not constant", tried), so gsym's `t > 0` test never passes; x86_64-tcc has gsym_addr as a stub (x86_64-stubs.c:28). Range overflow of 16-bit branches is th_patch_call's job.

## `gen_vla_alloc`

- hash: bba2923e28
- status: draft
- report: vla-aligned-attribute-ignored.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: reports

**Says.**  Legacy (non-IR) VLA allocation: SP = (SP - size) & ~(align-1), at least 8.

**Needs.**  1. align is the declared alignment of the variable.
2. Scratch register for the mask does not clash with r.
3. Only used when tcc_state->ir is NULL.

**Checked by.**  1. NOTHING: the caller alloc.c:1159-1164 passes the type alignment only; the aligned attribute is dropped (same fault as the IR path, see vla-aligned-attribute-ignored.md).
2. line 1014 excludes r.
3. alloc.c:1155 branch `if (tcc_state->ir)`.

**Tried.**  out/a2.c: -O0 wrong, but via the IR path (tcc_gen_machine_vla_mop), the code here did not run.

**Open.**  unreachable (rework 2026-12-10, claude-opus-5-5): every caller sits in the `else` of an `if (tcc_state->ir)`: alloc.c:1138/1164/1178 (VLA object) and 1213/1237/1249 (struct with a VLA member), block.c:40 (vla_restore). tcc_state->ir is set for every function body before it is parsed (function.c:1055-1056, gen_function_body; nested.c:792 restores it) and is NULL only between functions (function.c:954/1883/2025, predef_protos.c:357 while building prototypes), where no VLA object or scope can be declared (file-scope VLAs are refused); x86_64-tcc has it as a stub (x86_64-stubs.c:24-26). Need 1 stays NOTHING here; the IR path's fault is vla-aligned-attribute-ignored.md.

## `gen_vla_sp_save`

- hash: 0e11d280bd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Stores SP into the frame slot at addr (legacy, non-IR path).

**Needs.**  1. The scratch register is not saved on the stack (else SP read is off by 4).
2. base register is correct when SP moves.

**Checked by.**  1. NOTHING (get_scratch_reg_with_save(0) may push).
2. force_frame_pointer is set by alloc.c:1121 only when ir.

**Tried.**  IR path used instead; not run.

**Open.**  unreachable (rework 2026-12-10, claude-opus-5-5): every caller sits in the `else` of an `if (tcc_state->ir)`: alloc.c:1138/1164/1178 (VLA object) and 1213/1237/1249 (struct with a VLA member), block.c:40 (vla_restore). tcc_state->ir is set for every function body before it is parsed (function.c:1055-1056, gen_function_body; nested.c:792 restores it) and is NULL only between functions (function.c:954/1883/2025, predef_protos.c:357 while building prototypes), where no VLA object or scope can be declared (file-scope VLAs are refused); x86_64-tcc has it as a stub (x86_64-stubs.c:24-26).

## `gen_vla_sp_restore`

- hash: 7f1bfc3098
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Loads SP from the frame slot at addr (legacy, non-IR path).

**Needs.**  1. Scratch not pushed (its restore would read from the moved SP).
2. FP-based addressing.

**Checked by.**  1. NOTHING.
2. need_frame_pointer.

**Tried.**  not run (IR path takes VLA_SP_RESTORE).

**Open.**  unreachable (rework 2026-12-10, claude-opus-5-5): every caller sits in the `else` of an `if (tcc_state->ir)`: alloc.c:1138/1164/1178 (VLA object) and 1213/1237/1249 (struct with a VLA member), block.c:40 (vla_restore). tcc_state->ir is set for every function body before it is parsed (function.c:1055-1056, gen_function_body; nested.c:792 restores it) and is NULL only between functions (function.c:954/1883/2025, predef_protos.c:357 while building prototypes), where no VLA object or scope can be declared (file-scope VLAs are refused); x86_64-tcc has it as a stub (x86_64-stubs.c:24-26).

## `load_ushort_from_base`

- hash: 57dbf0e6f6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits the immediate-offset halfword/byte load (sign selects negative offset) and returns whether it encoded.

**Needs.**  none beyond the types; load_from_base falls back to register offset when 0 is returned.

**Checked by.**  n/a

**Tried.**  out/a5.c fld()/loc(): struct field and volatile local byte/short loads with immediate offsets (q[-1] negative), 3/3 lines, same. out/a1.c gb() uses register offsets and does not reach it.

**Open.**  Large offsets fallback not tried.

## `load_byte_from_base`

- hash: a7165bbd4b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits the immediate-offset halfword/byte load (sign selects negative offset) and returns whether it encoded.

**Needs.**  none beyond the types; load_from_base falls back to register offset when 0 is returned.

**Checked by.**  n/a

**Tried.**  out/a5.c fld()/loc(): struct field and volatile local byte/short loads with immediate offsets (q[-1] negative), 3/3 lines, same. out/a1.c gb() uses register offsets and does not reach it.

**Open.**  Large offsets fallback not tried.

## `load_ubyte_from_base`

- hash: e57b20d4f4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits the immediate-offset halfword/byte load (sign selects negative offset) and returns whether it encoded.

**Needs.**  none beyond the types; load_from_base falls back to register offset when 0 is returned.

**Checked by.**  n/a

**Tried.**  out/a5.c fld()/loc(): struct field and volatile local byte/short loads with immediate offsets (q[-1] negative), 3/3 lines, same. out/a1.c gb() uses register offsets and does not reach it.

**Open.**  Large offsets fallback not tried.

## `tcc_gen_machine_frame_word_pair_set_enabled`

- hash: 11047dca3b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets the flag disabling word-pair fusion and clears the pending pair.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  out/a3.c, a4.c, a5.c: 4/4 lines, same.

**Open.**  nothing

## `tcc_machine_can_encode_stack_offset_for_reg`

- hash: 06ee8bf5b6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 1 when th_ldr_imm can encode the frame-adjusted offset for dest_reg off FP/SP.

**Needs.**  1. none beyond the types (a 'no' only costs a scratch register; load_word_from_base re-encodes itself).

**Checked by.**  1429-1444 consult the real encoder; the answer is only a hint.

**Tried.**  Not run by any program, and no program can run it: the tree has no caller (grep: only its declaration in tcc.h and the call from tcc_machine_can_encode_stack_offset_with_param_adj, itself uncalled). Dead code (verifier, 2026-12-09).

**Open.**  unreachable: dead code, no caller in source/ (grep 2026-12-10: only its declaration tcc.h:5131 and the call at arm-thumb-emit.c:1454 from tcc_machine_can_encode_stack_offset_with_param_adj, itself uncalled). Whether callers would use it for stores (STR may encode differently than LDR): moot while it has no caller.

## `tcc_machine_can_encode_stack_offset_with_param_adj`

- hash: 24784adf42
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Applies param_frame_offset to a parameter offset and asks the for_reg predicate.

**Needs.**  1. none beyond the types.

**Checked by.**  1451-1454.

**Tried.**  Not run: no caller in the tree (dead code, verifier 2026-12-09).

**Open.**  unreachable: dead code, no caller in source/ (grep 2026-12-10: only its declaration tcc.h:5132).

## `tcc_machine_load_spill_slot`

- hash: 751b41a53d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loads dest_reg from a frame slot (immediate form or scratch-register offset), skipping the load if the immediately preceding emit stored/loaded the same reg and slot.

**Needs.**  1. frame offset adjusted as local (1463).
2. the skip is valid only if no instruction was emitted since and not in an IT/branch-target (last_emit_ind == ind, 1471).
3. scratch register excludes dest and base (1482).
4. SP bias when scratch was pushed (th_offset_to_reg_ex 669).

**Checked by.**  1: 1463. 2: 1469-1474 (ind compare; a label between emits at the same ind is reset by the cache reset, outside this group). 3: 1482. 4: th_offset_to_reg_ex.

**Tried.**  Ordinary spills at -O0/-O1/-O2 in p1/p2: no difference. Peephole: ran partly (15/23 lines). o1.c (verifier: farpress, 14 values live across calls over a 6 KB frame) ran the far-offset scratch path 1482-1485 (19/23 lines): same.

**Open.**  Label reset of spill_cache not verified; the reload skip (1471-1474) never ran.

## `tcc_machine_store_spill_slot`

- hash: 02bf8193d7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores src_reg to a frame slot, with a scratch register for far offsets avoiding the pair register, and records the emit for the reload peephole.

**Needs.**  1. frame offset adjusted (1503).
2. scratch excludes src, base and the paired register (1514-1523).
3. cache entry matches what was really emitted (1530-1535).

**Checked by.**  1: 1503. 2: 1515-1523. 3: 1532-1535 (but store_word_to_base may elide the store or form STRD; cache entry still says STR at ind).

**Tried.**  o1.c (verifier: pressure/farpress, 14 values across calls, 6 KB frame): 23 of 24 lines incl. the far-offset scratch path 1514-1526, same; o2.c, o3.c ran the near path.

**Open.**  Interaction of a rewound STRD pair (frame_word_pair_rewind) with the cache entry recorded at 1532-1535 (ind after pair): not looked at.

## `tcc_machine_store_param_slot`

- hash: 5afa98dd86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores to a stack-parameter slot using the param-adjusted offset.

**Needs.**  1. none beyond the types.

**Checked by.**  1544.

**Tried.**  o3.c (verifier: sp8/sp9, stack parameters e,f,h,k rewritten under register pressure): 3/3 lines, same at every level.

**Open.**  Passes an already-adjusted (positive) offset to store_spill_slot, whose fp_adjust_local_offset leaves positives alone (frame_offset > 0); a param at offset 0 with offset_to_args==0 would be treated as local, but offset_to_args >= 4 in practice.

## `unalias_ldbl`

- hash: 4a07eea82e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps long double to double when LDOUBLE_SIZE is 8.

**Needs.**  1. none beyond the types.

**Checked by.**  1549-1553.

**Tried.**  -

**Open.**  nothing

## `hfa_scan`

- hash: a3b84e39f1
- status: draft
- report: hfa-padded-aligned-member-passed-as-hfa.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts the float/double elements of an aggregate (1-4, one base type) and returns 0 when it is not an HFA.

**Needs.**  1. all elements one base type (1580).
2. count 1-4 (1571, 1596).
3. no padding: size == count*base size.
4. no bit-fields/unions/complex/flexible arrays (1566-1568, 1575, 1585, 1590).

**Checked by.**  1: 1580. 2: 1571, 1596. 3: NOTHING. 4: lines named.

**Tried.**  3: p2.c, struct {float a; float b aligned(8);} -> hit (o0), see new report. Empty struct member (struct E) is correct.

**Open.**  Packed structs (packed float members, size unchanged) not tried; vector members not looked at; array count overflow n*c needs >2^29 elements.

## `is_hgen_float_aggr`

- hash: 3310ad833a
- status: draft
- report: hfa-padded-aligned-member-passed-as-hfa.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True for a struct with hfa_scan > 0.

**Needs.**  1. none beyond the types (inherits hfa_scan's padding gap).

**Checked by.**  1607.

**Tried.**  Under the old pragma build line 1654 was taken false (o2.c, verifier). Rework 2026-12-10 with `// float-abi: hard`: r1.c (returns of struct {float,float}, {double,double}, {float x3}, {int,int}, _Complex float) 3/3 lines, same; r2.c (struct {float a aligned(8);}, size 8 with 4 bytes padding, returned and passed by value) 3/3 lines, same: tcc returns it in d0 as an HFA (GCC/clang: not an HFA, memory), consistent inside one TU so the output agrees; the ABI difference is the padding gap of hfa-padded-aligned-member-passed-as-hfa.md.

**Open.**  see hfa_scan

## `gfunc_hfa`

- hash: 7ef43c4eb4
- status: draft
- report: hfa-padded-aligned-member-passed-as-hfa.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the HFA element count and base size of a struct or _Complex float/double.

**Needs.**  1. element count correct for the ABI.
2. no padding (struct case).
3. base size 4 or 8.

**Checked by.**  1: 1616-1622. 2: NOTHING (hfa_scan). 3: 1623.

**Tried.**  p2.c: padded struct -> wrong args in hard-float. r1.c (rework 2026-12-10, `// float-abi: hard`): _Complex float return and argument ran the complex path, 9/9 lines, same.

**Open.**  nothing beyond hfa_scan's padding gap.

## `gfunc_sret_vfp_words`

- hash: bf0f615c00
- status: draft
- report: hfa-padded-aligned-member-passed-as-hfa.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the number of s-registers (2-8) a wide HFA/complex is returned in under hard-float, else 0.

**Needs.**  1. only hard-float, non-variadic (1637).
2. only values wider than 8 bytes (1640).

**Checked by.**  1,2: 1637, 1640.

**Tried.**  p2.c did not reach 1639-1640: under the judge's pragma the backend global float_abi stays softfp (set by arm_init before the pragma), so 1637 returns 0; the padded struct has size 16 but n*base=8, so it is returned via sret (consistent with AAPCS non-HFA) while args treat it as HFA: that mismatch is the reported bug.

**Open.**  nothing: r1.c (rework 2026-12-10, `// float-abi: hard`) returned struct {double,double} and struct {float x3} in s-registers, 4/5 lines (1638, the soft/variadic return, is the only line not taken there), same.

## `gfunc_sret`

- hash: 9b84abae1b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says how many registers a struct returns in (d0 for small hard-float HFA/float, r0 for <=4 bytes) or 0 for hidden pointer.

**Needs.**  1. size 0 aggregates are not register-returned (1662).
2. HFA test matches the AAPCS one.
3. variadic uses core regs.

**Checked by.**  1: 1662. 2: NOTHING beyond hfa_scan. 3: 1654.

**Tried.**  not exercised beyond p1/p2.

**Open.**  Sizes 5..8 non-HFA go sret: matches AAPCS.

## `regpair_ret_eligible`

- hash: 2cee7df57d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decides once whether an internal static function returns its 8-byte aggregate in r0/r1.

**Needs.**  1. whole TU parsed (1700).
2. address never escapes, no asm name, no attribute surprises (1700-1703).
3. 8-byte struct with align>=4, not otherwise register-returned (1710-1711).
4. args stay in registers (1714).

**Checked by.**  1-4: lines named; 1 and escape rules are enforced by gfunc_regpair_* callers outside this group.

**Tried.**  not run (1701-1714 missed in p1). o1.c (verifier: static mk/mk3 returning struct {int a,b;}, called directly and through a function pointer): 12 of 14 lines, same.

**Open.**  Escape analysis through asm/alias left to elfsym.c callees; not attacked.

## `gfunc_regpair_ret`

- hash: d1ee289bc5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Caches and returns the regpair decision on the function symbol.

**Needs.**  1. decision made once and stable (1721-1722).

**Checked by.**  1721.

**Tried.**  o1.c (verifier): 6/6 lines, same.

**Open.**  Decision taken at first call: a later redeclaration is gfunc_regpair_check_redecl's task.

## `gfunc_sret_fn`

- hash: f02dab1355
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Like gfunc_sret, but a regpair function returns one 64-bit register value.

**Needs.**  1. caller and callee both use this function (consistency).

**Checked by.**  1730-1738.

**Tried.**  p1/p2 ran the fallback branch only; o1.c (verifier) ran the regpair branch (8/8 lines), same.

**Open.**  nothing

## `regpair_put`

- hash: c8da3472dd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits the halfwords of a thumb opcode (high first when 4 bytes).

**Needs.**  1. none beyond the types.

**Checked by.**  1743-1745.

**Tried.**  o1.c (verifier: the adapter for mk, whose address is taken): 5/5 lines, same.

**Open.**  nothing

## `th_su_expand_imm`

- hash: 3ddbde97ee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns ThumbExpandImm(imm12) (the Thumb-2 modified immediate).

**Needs.**  1. imm12 < 4096.
2. Rotation (imm12>>7) is at least 8 on the rotated path, so no shift by 32.

**Checked by.**  1. Callers build imm12 from 12 bits. 2. Line 69 sends imm12>>10 == 0 to the pattern cases; the rest has imm12>>7 >= 8.

**Tried.**  Compared by hand with the ARM ARM pseudocode; all four patterns and the rotate agree. su_cov_callsig.c (verifier): call-window `sub.w sp,sp,#1024` / `#1016` reach the rotated path, judge same.

**Open.**  nothing

## `th_su_sp_delta`

- hash: 146ac72d9d
- status: draft
- report: su-sp-delta-matches-ldr-str-imm12.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decodes one emitted Thumb opcode and returns how many bytes it moves SP down, setting *reset for SP := register and *dyn for SP -= register.

**Needs.**  1. Every SP-moving instruction the backend emits is recognised.
2. No instruction that does not move SP matches a pattern.
3. Immediate fields decode with the right scale and sign.

**Checked by.**  1. Lines 94-139 cover PUSH/POP, SUB/ADD SP, write-back STR/LDR, STRD/LDRD, VPUSH/VPOP, register forms; not proven complete.
2. Line 112 does NOT test bit 7 of h1: STR/LDR.W [SP,#imm12] with imm12&0x900==0x900 matches.
3. Lines 95-139 checked against the encodings; correct.

**Tried.**  Condition 2: su_ldr_imm12_depth.c, judge verdict o0: -Wstack-usage warns at 3480 bytes for a frame of about 3248.

**Open.**  Whether other 32-bit encodings with Rd=SP (e.g. ADD SP, Rn!=SP, #imm as a frame-pointer restore) are ever emitted; not looked at. (The 'dynamic,bounded' in the reproducer is stack_usage.c:404 transient > 0, i.e. the same false delta.)

## `th_su_track`

- hash: e5f73080c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Applies th_su_sp_delta to one emitted opcode: updates dynamic, SP depth (clamped at 0, reset to 0 on SP := register) and the maximum depth.

**Needs.**  1. The delta is right (see th_su_sp_delta).
2. A reset really puts SP back at the frame.

**Checked by.**  1. NOTHING here: a wrong delta passes straight through (bug in th_su_sp_delta). 2. By the backend's emission pattern (ADD SP,Rm only in epilogue and call window teardown), not tested.

**Tried.**  su_ldr_imm12_depth.c shows condition 1 failing upstream.

**Open.**  A large sub through a register (frame or call window not encodable) is flagged dynamic with depth unchanged; not run.

## `tcc_gen_machine_stack_begin`

- hash: b3809bb64c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears the tracker; active only for a naked function.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  su_cov_indirect.c, su_cov_callsig.c (verifier, diag -Wstack-usage): ran, judge same.

**Open.**  nothing

## `th_stack_prolog_done`

- hash: cf72f795a5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets the entry size and starts tracking after the prologue when stack usage is wanted.

**Needs.**  1. entry counts all bytes below the caller's SP.

**Checked by.**  1. Caller arm-thumb-frame.c passes vararg + registers + frame size.

**Tried.**  Compared -fstack-usage with the subw plus pushes in su2.c: 3240, matches.

**Open.**  nothing

## `tcc_gen_machine_stack_call_sig`

- hash: b96e4dc043
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores the function type of the call about to be emitted.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  su_cov_callsig.c (verifier, -fcallgraph-info, the only switch that sets ir->su_call_sig): ran, judge same.

**Open.**  nothing

## `tcc_gen_machine_stack_indirect`

- hash: 66e84aeff2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts an indirect call or tail branch, by function type, in a table of TCC_SU_MAX_INDIRECT_SIGS entries plus one extra slot for unknown type.

**Needs.**  1. k stays below TCC_SU_MAX_INDIRECT_SIGS+1.
2. call_sig belongs to this branch.

**Checked by.**  1. Lines 195 and 202-209: the extra slot is index MAX and sig 0 is always found there, so no overflow. 2. Line 181 clears it; a direct call leaves it set, not run.

**Tried.**  su_cov_indirect.c (blx and tail `bx ip`), su_cov_callsig.c: ran, judge same; the table-full path (202-208) not reached.

**Open.**  A direct call that leaves call_sig set before a later unrelated indirect branch: not run.

## `tcc_gen_machine_stack_end`

- hash: 5e9982763d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Copies the tracker into the frame record and clears it.

**Needs.**  1. f->by_sig has the same size as th_su.by_sig.

**Checked by.**  1. memcpy uses sizeof f->by_sig; declared sizes not compared.

**Tried.**  su_cov_indirect.c, su_cov_callsig.c: ran, judge same.

**Open.**  Array sizes of TCCStackFrame not read.

## `th_generic_mov_imm`

- hash: 292c8500d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the one-instruction MOV (imm >= 0) or MVN (imm < 0) that loads imm into r, or size 0.

**Needs.**  1. Result sets r to imm.
2. Flags honour flags_safe().

**Checked by.**  1. Line 625: MVN of ~imm gives imm. 2. Both calls pass flags_safe().

**Tried.**  None: a positive imm whose complement is a modified constant (0x7FFFFFFF) is not tried as MVN, which only costs a pool load.

**Open.**  nothing

## `tcc_gen_machine_const_needs_pool`

- hash: 41652326a5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when th_generic_mov_imm(0, value) finds no encoding.

**Needs.**  1. Agrees with what the constant load really does for every register.

**Checked by.**  1. By the comment (MOV.W covers high registers); not tested.

**Tried.**  A false answer only changes performance.

**Open.**  nothing

## `tcc_gen_machine_alu_takes_imm`

- hash: 45ffbb93b0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when ADD/SUB/CMP/AND/OR/XOR can take value as an immediate, directly or through the complementary form.

**Needs.**  1. The emitter, with the real flags and registers, finds the same encoding.
2. Complementary forms keep flags: CMN for CMP, 0 and INT_MIN excluded.

**Checked by.**  1. Probe uses flags_safe() and rd=1, rn=2; alt is refused when flags are SET (arm-thumb-gen.c line 358). 2. arm-thumb-gen.c lines 345-353.

**Tried.**  Read only; callers' flag use not run.

**Open.**  A caller that needs flags set for AND/OR/XOR with a BIC/ORN-only constant, and an SP or PC base, not run.

## `th_offset_to_reg_ex`

- hash: 3ce6111c92
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loads |off| into a scratch register, negated if sign, and corrects an SP-relative offset by 4 when the scratch was pushed.

**Needs.**  1. SP-relative offsets add 4 after the PUSH.
2. Non-SP bases are not shifted.

**Checked by.**  1. Lines 669-674. 2. Same condition, base == R_SP.

**Tried.**  Read only; the push-save case needs every register busy, not run.

**Open.**  off == INT_MIN.

## `gadd_sp_ex`

- hash: e20450d2b4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  SP += val, then tells the CFI.

**Needs.**  1. CFI delta equals the emitted change.

**Checked by.**  1. Line 766 passes val after gadd_sp_emit(val).

**Tried.**  nothing needed

**Open.**  nothing

## `gadd_sp_emit`

- hash: 0ff5b2252c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits SP += val with an immediate if encodable, else through scratch_reg (default IP).

**Needs.**  1. scratch_reg is free.
2. Flags are not clobbered.
3. -val does not overflow.

**Checked by.**  1. Caller (prologue, epilogue, call window). 2. flags_safe(), ADD/SUB SP forms do not set flags. 3. NOTHING (val == INT_MIN).

**Tried.**  Read only; a call window over 4095 bytes with IP live not run.

**Open.**  IP live while a large window is opened.

## `gadd_sp`

- hash: a617d61b2c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  SP += val with the default scratch IP.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `frame_word_pair_rewind`

- hash: 6674e6a403
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Merges the word LDR/STR just emitted with this adjacent-slot access into one LDRD/STRD by rewinding `ind` over the previous instruction; returns 1 if it did.

**Needs.**  1. The previous access is the last thing emitted (nothing, no label/branch/literal, between).
2. Same kind, same frame base (SP, or R7 as real frame pointer), offsets differ by exactly 4.
3. Neither access is conditional (no IT pending / last in IT).
4. LDRD: the two registers differ and neither is the base; registers are r0-r12.
5. Offset is a multiple of 4, <= 1020, so the encoding exists and the address is word aligned.
6. Cache state stays sound after the rewind.

**Checked by.**  1. line 1119 (`end != ind`); labels/merge points clear `frame_word_last` via tcc_gen_machine_strldr_cache_reset (arm-thumb-gen.c:2884), arm-thumb-frame.c:207,214.
2. 1119 (kind, base), 1124 (offsets), caller's frame_word_base.
3. 1121 (pending IT) and frame_word_note 1167 (th_ot_last_in_it). The current access being inside an IT whose IT is already emitted cannot match `end == ind` since the IT opcode sits between.
4. 1126, 1131.
5. 1135, th_ldrd_imm/th_strd_imm size check 1140.
6. ot() of the LDRD/STRD invalidates Rt/Rt2 or the 8 bytes and records both halves (arm-thumb-emit.c:360-394), which also kills the entry the rewound single access left.

**Tried.**  No NOTHING. Judged programs a1, a3, a4 (spills, 64-bit math, struct copies, ITE selects, array initializers): outputs agree at all levels, 24-26 of 31 lines ran.

**Open.**  Paths from other emitters that jump to `ind` without calling the reset (only the three documented merge points were assumed); dry-run vs real-pass layout equality was not separately examined.

## `frame_word_base`

- hash: 69fb524faf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: SP, or R7 while it is the frame pointer.

**Needs.**  none beyond the types.

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `frame_word_note`

- hash: e9cc544857
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the access just emitted as the pending pairing candidate, or clears it.

**Needs.**  1. It is exactly one instruction (`ind - start == ins.size`, size nonzero).
2. It is unconditional (not the last of an IT block).
3. Base is a frame base.
4. Offset stored with the right sign.

**Checked by.**  1. line 1167. 2. 1167 th_ot_last_in_it (set in ot(), arm-thumb-emit.c:486). 3. 1167. 4. 1174.

**Tried.**  Not needed: no NOTHING. Exercised by a1-a4 (10 of 10 lines).

**Open.**  An IT instruction emitted by ot() before the access leaves `end != ind` on the following word, so no gap found.

## `load_word_from_base`

- hash: d977c2e0b9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits `ldr ir,[base,#±fc]` (or elides it on a cache hit, or folds it into an LDRD with the previous load); returns the encoded size, 0 if it does not encode.

**Needs.**  1. Encodability reported before any elision (ins.size).
2. Cache elision only for unsigned offsets, outside IT.
3. Pair path only for frame bases; delegated to frame_word_pair_rewind.
4. The access is noted only after real emission.

**Checked by.**  1. 1179,1185,1194 (ins.size != 0). 2. 1185 `!sign`, strldr_cache_try_match_ldr 3040 (pool_flush_it_pending). 3. 1194. 4. 1196-1198.

**Tried.**  No NOTHING. a1-a4 ran 10 of 11 lines; line 1187 (cache hit) was not reached.

**Open.**  Cache-hit return at 1187 when a pending frame_word_last exists: it is left set but still describes the last emitted instruction, which stays valid.

## `store_word_to_base`

- hash: a112bb1cd3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Store counterpart of load_word_from_base: STR, or elided redundant STR, or folded into STRD with the previous store.

**Needs.**  1. Encodability checked first.
2. Redundant-store elision only for non-negative offsets.
3. Pair only for frame bases.

**Checked by.**  1. 1204,1208. 2. 1206 `!sign` plus strldr_cache_str_is_redundant. 3. 1208.

**Tried.**  No NOTHING. Programs a3, a4 ran 9-10 of 10 lines.

**Open.**  Line 1207 (elision) not reached by my programs.

## `sym_is_4_byte_aligned_for_64bit`

- hash: 49efc214df
- status: draft
- report: load-mop-symbol-ldrd-ignores-access-alignment.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: a 64-bit access at sym+addend is provably 4-byte aligned (non-packed, non-struct symbol or aligned>=4, addend multiple of 4).

**Needs.**  1. Symbol's real address is 4-aligned (the type's natural alignment holds).
2. addend multiple of 4.
3. Not packed.
4. The access itself is aligned (an object read through a cast to a wider type).

**Checked by.**  1. 1225-1237. 2. 1223. 3. 1225. 4. NOTHING here: the sym's declared type is not the access type; load-mop-symbol-ldrd-ignores-access-alignment.md covers the caller side.

**Tried.**  4: covered by open report; not reproduced.

**Open.**  A struct-typed symbol is rejected, a char array symbol (btype VT_PTR for arrays?) with aligned==0 is accepted if its type is not VT_STRUCT, including `char buf[8]` read as 64-bit: not run, falls under the open report.

## `try_strd_pair`

- hash: eb60667322
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits STRD lo,hi,[base,#±abs_off] when constraints allow; 1 if emitted.

**Needs.**  1. base a valid register; address word aligned (caller's duty for non-frame bases).
2. Offset multiple of 4, <= 1020.
3. Registers valid, not SP/PC.

**Checked by.**  1. 1248 only range; alignment is the callers' (arm-thumb-mem.c:409, 458, 503 check align4/sym alignment; call.c passes ARM_SP). 2. 1250. 3. 1252-1255.

**Tried.**  Callers exercised (8 of 12 lines, a1-a4); rejects not reached.

**Open.**  Comment says Rt != Rt2 but that is not checked; STRD with equal registers is architecturally valid, so harmless.

## `try_ldrd_pair`

- hash: dbe32202ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits LDRD lo,hi,[base,#±abs_off], or skips it if the cache shows both halves already in those registers; 1 if handled.

**Needs.**  1. Alignment of the address (callers' duty).
2. lo != hi; registers not SP/PC.
3. Offset multiple of 4, <= 1020.
4. A skipped LDRD must really leave both registers holding the slots.

**Checked by.**  1. callers (arm-thumb-mem.c:106,166,201 use align4/sym test; call.c:231 src_aligned). 2. 1268-1273. 3. 1266. 4. strldr_cache_ldrd_is_redundant (arm-thumb-gen.c:3070) excludes base==rt and puw!=6.

**Tried.**  Callers ran in a2-a3 (9-10 of 14 lines).

**Open.**  Base register not range-checked (base > 15) unlike try_strd_pair; callers pass real registers.

## `tcc_gen_machine_store_spill`

- hash: 4031b394e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Emits a single STR of src_reg to the frame slot spill_offset via ot_check_str_imm.

**Needs.**  1. Offset encodable (ot_check ICEs otherwise).
2. Frame adjustment includes the scratch push bias.

**Checked by.**  1. ot_check (ICE, not a miscompile). 2. fp_adjust_local_offset.

**Tried.**  Cannot run: no caller in the tree (only the definition, arm-thumb-emit.c:1283, and its prototype in tcc.h:5191; spills go through tcc_machine_store_spill_slot). Dead code.

**Open.**  unreachable: no caller in source/ (grep 2026-12-10: only the definition arm-thumb-emit.c:1283 and the prototype tcc.h:5191; spills go through tcc_machine_store_spill_slot), dead code. Large spill offsets that do not encode in STR imm would ICE rather than use a register offset; not attempted.

## `tcc_gen_machine_try_strd_spill`

- hash: 2898dc3f75
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits STRD for two 32-bit values at adjacent spill slots off1,off1+4; 0 if constraints fail.

**Needs.**  1. off1+4 == off2.
2. Offset translated by fp_adjust_local_offset (incl. push bias).
3. Encodable, word aligned, registers valid.

**Checked by.**  1. 1298/1312. 2. 1301/1315. 3. try_*_pair. Positive offsets (parameters) pass unchanged, same as other users.

**Tried.**  a3/a4 ran the strd one (7 of 8 lines); ldrd one did not run.

**Open.**  Rt==Rt2 not rejected for the strd variant (valid).

## `tcc_gen_machine_try_ldrd_spill`

- hash: c5e81b67f0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Emits LDRD for two 32-bit values at adjacent spill slots off1,off1+4; 0 if constraints fail.

**Needs.**  1. off1+4 == off2.
2. Offset translated by fp_adjust_local_offset (incl. push bias).
3. Encodable, word aligned, registers valid.

**Checked by.**  1. 1298/1312. 2. 1301/1315. 3. try_*_pair. Positive offsets (parameters) pass unchanged, same as other users.

**Tried.**  a1-a6 did not reach it. Rework r1 (rework 2026-12-10: unsigned long long locals under pressure across noinline calls, six u64 parameters): same at every level, 7 of 8 lines ran (not 1313, the off1+4 != off2 return); try_ldrd_pair 9 of 14 lines.

**Open.**  The off1+4 != off2 rejection (1313) and try_ldrd_pair's register/offset refusals (1267-1273) not run. Rt==Rt2 not rejected for the strd variant (valid).

## `tcc_gen_machine_try_ldrd_base`

- hash: f1538b8acc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Splits off into sign/abs and calls try_ldrd_pair for a generic base register.

**Needs.**  1. Word alignment of base+off (caller's duty). 2. Same limits as try_*_pair.

**Checked by.**  1. callers only (arm-thumb-call.c:231 checks src_aligned; 1232 stores to SP). 2. try_*_pair.

**Tried.**  a3 ran both (4 of 4 lines).

**Open.**  Alignment is entirely the callers' responsibility.

## `tcc_gen_machine_try_strd_base`

- hash: e71064d6cc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Splits off into sign/abs and calls try_strd_pair for a generic base register.

**Needs.**  1. Word alignment of base+off (caller's duty). 2. Same limits as try_*_pair.

**Checked by.**  1. callers only (arm-thumb-call.c:231 checks src_aligned; 1232 stores to SP). 2. try_*_pair.

**Tried.**  a3 ran both (4 of 4 lines).

**Open.**  Alignment is entirely the callers' responsibility.

## `tcc_gen_machine_try_strd_imm_spill`

- hash: 865464d674
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Materializes two immediates into scratch registers and STRDs them to adjacent spill slots; 0 if not possible.

**Needs.**  1. off1+4==off2; word aligned, <= 1020.
2. SP-relative offset corrected for pushes the scratch acquisition did.
3. Scratch registers are not the base and not SP.
4. Scratches are released after the store.
5. Memory cache sees the 8-byte write.

**Checked by.**  1. 1342,1348. 2. 1376-1390. 3. 1369 (SP); FP is never given out as scratch while it is the frame pointer. 4. 1394. 5. ot() decode_strd_ldrd_imm invalidates 8 bytes (arm-thumb-emit.c:384).

**Tried.**  No NOTHING. a2/a4 ran 22-24 of 34 lines; push-shift lines 1379-1389 not reached.

**Open.**  The push-shift branch (needs no frame pointer and no reserved scratch area) was not reached; `s < 128` cap not looked at.

## `tcc_gen_machine_try_strd_imm_base`

- hash: 15fc545dc5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Materializes two immediates and STRDs them at [base_reg,#±off]; 0 if not possible.

**Needs.**  1. Offset word aligned, <= 1020; base valid.
2. Scratch registers differ from base.
3. Base's address word aligned (callers).
4. SP base compensated for pushes done while materializing.

**Checked by.**  1. 1403-1406. 2. excl at 1408/1411/1417. 3. callers only. 4. NOTHING: unlike the spill variant no sp_shift when base_reg == R_SP and a scratch was pushed.

**Tried.**  Verifier's a5.c (`p[0]=K1; p[1]=K2;` and struct member pairs through a pointer argument) ran 17 of 22 lines (STRD [r0] / [r1,#8]): same. An SP base was not reached; callers in codegen.c:6260/6567 pass the STORE_INDEXED base register.

**Open.**  If a caller passes ARM_SP with all registers busy and a push-type scratch, the STRD lands 4*pushes bytes low. Not shown; judged by reading only.

## `gfunc_regpair_emit_adapter`

- hash: 47786d9b53
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits, in SEC, the AAPCS entry `ADAPTER` of an r0/r1 function FN: push {r4,lr}; mov r4,r0; shift arguments down one register; bl FN; str r0,r1 to [r4]; pop {r4,pc}.

**Needs.**
1. FN really returns in r0/r1 and every argument is wholly in registers under both layouts (nmoves >= 0).
2. Moves are ordered so no source is read after being overwritten (dst[i] <= src[i], ascending).
3. At most REGPAIR_MAX_MOVES moves.
4. Adapter starts 4-aligned, symbol value has the Thumb bit, size covers the code.
5. Section/ind/nocode state restored.
6. The bl reaches FN (relocation R_ARM_THM_JUMP24 on a bl).

**Checked by.**
1. arm-thumb-emit.c: regpair_ret_eligible (requires tu_parsed, static, `sret_shift_moves >= 0`); elfsym.c: gfunc_regpair_emit_adapters errors if FN has no body. The loop at 1768 itself would silently do nothing for -1.
2. params.c: tcc_ir_params_sret_shift_moves (DST<=SRC, ascending, line 1768 loop).
3. params.c: `n >= max` gives -1.
4. 1760-1762 (align + zero pad), 1777 (start + 1, ind - start).
5. 1756-1757, 1778-1780.
6. NOTHING beyond the relocation type: R_ARM_THM_JUMP24 on a BL is accepted by the linker as a call, assumed.

**Tried.**  p3.c: static r0/r1 functions reached through function pointers with int, long long, small-int and double (hard-float) arguments: same (25 of 26 lines; 1762 padding not reached, ind already aligned).

**Open.**  Alignment padding 1762 not exercised; the R_ARM_THM_JUMP24-on-BL reloc and veneer/long-distance behaviour not looked at; adapter not examined with an IT block pending in the enclosing text (ind is only halfword aligned of caller code, but it pads to 4).

## `th_store32_imm_or_reg_ex`

- hash: 4e1cb2431c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores src_reg to [base +/- abs_off], using a scratch register for the offset when the immediate form does not encode, and eliding the store when the strldr cache says memory already holds the value.

**Needs.**
1. Immediate form fails (size 0) only when offset is unencodable.
2. Scratch reg avoids src, base and extra_exclude.
3. SP-relative offsets are re-biased when the scratch push moves SP (th_offset_to_reg_ex).
4. Elision only when memory already equals src (not in IT, no writeback).

**Checked by.**
1. ot() returns 0 when th_str_imm gave size 0.
2. 1794 exclude mask.
3. arm-thumb-emit.c: th_offset_to_reg_ex 669-674.
4. arm-thumb-gen.c: strldr_cache_str_is_redundant / strldr_cache_try_match_ldr (not read).

**Tried.**  p1.c: structs with 70000-byte arrays so word/half/byte stores at far offsets from SP and pointer params: same. p4.c same.

**Open.**  Elision predicate lives in strldr_cache_try_match_ldr, not read; 1790 (the elided return) not reached by my programs.

## `th_store16_imm_or_reg`

- hash: 5d457b64ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores the low part of src_reg with strh to [base +/- abs_off], using a scratch register for the offset when the immediate does not encode.

**Needs.**
1. Scratch register is not src or base.
2. SP-relative offset re-biased if the scratch push moves SP.
3. Register-offset form is valid for the same base.

**Checked by.**
1. 1804/1814 exclude mask (no extra_exclude parameter: callers' own live registers beyond src/base are not protected except via get_scratch_reg_with_save, which saves live scratch).
2. th_offset_to_reg_ex 669-674.
3. ot_check on the _reg form.

**Tried.**  p1.c: far byte/half stores via SP and via pointer: same (store8 and store16 fully ran in p1). In p4.c store8 ran only the immediate path.

**Open.**  Fallback paths with a pushed scratch (all low regs busy) not forced.

## `th_store8_imm_or_reg`

- hash: 0150bbacd2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores the low part of src_reg with strb to [base +/- abs_off], using a scratch register for the offset when the immediate does not encode.

**Needs.**
1. Scratch register is not src or base.
2. SP-relative offset re-biased if the scratch push moves SP.
3. Register-offset form is valid for the same base.

**Checked by.**
1. 1804/1814 exclude mask (no extra_exclude parameter: callers' own live registers beyond src/base are not protected except via get_scratch_reg_with_save, which saves live scratch).
2. th_offset_to_reg_ex 669-674.
3. ot_check on the _reg form.

**Tried.**  p1.c: far byte/half stores via SP and via pointer: same (store8 and store16 fully ran in p1). In p4.c store8 ran only the immediate path.

**Open.**  Fallback paths with a pushed scratch (all low regs busy) not forced.

## `th_literal_pool_allocate`

- hash: 66912e473d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a blank literal-pool entry (to the dry-run pool during a dry run, else the real pool), growing it by doubling and growing the hash to match.

**Needs.**
1. Pool capacity > count after the call.
2. Dry-run pool has non-zero size before doubling.
3. Hash capacity covers every index.
4. Dry run bumps the real count only for size accounting.

**Checked by.**
1. 1831-1837, 1847-1853.
2. arm-thumb-gen.c: 1784-1787 allocates dry_run_literal_pool at dry-run start with LITERAL_POOL_FIRST_SIZE.
3. tcc_chained_hash_reserve at 1836/1852.
4. 1843, by design.

**Tried.**  p1/p3 ran the non-growing paths; growth lines 1833-1836/1849-1852 not reached (would need a function with > LITERAL_POOL_FIRST_SIZE literals).

**Open.**  Growth paths unexercised. In dry-run the growth `realloc` of dry_run_literal_pool moves entries while `pool` pointers of callers could be stale; find_or_allocate reads pool before allocating only.

## `th_literal_pool_find_or_allocate`

- hash: 661b8dbd1b
- status: draft
- report: literal-pool-ldrld-width-dedup.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Allocates a pool entry for (sym, imm), marking it as sharing the literal of an earlier entry with the same sym and imm, found via the lookup cache or the hash.

**Needs.**
1. A shared entry has the same sym and imm, and is at least as wide as the new load.
2. Hash/cache indexes refer to the pool of the current (dry vs real) pass.
3. Newly inserted index equals the entry's real index.

**Checked by.**
1. 1888-1893 compares sym and imm only; width is NOT compared -> open report literal-pool-ldrld-width-dedup.md.
2. 1873-1886 (both branches use the same hash and cache; cache is not reset by this function, caller assumed).
3. new_index read before allocate, 1904.

**Tried.**  Not reproduced (known report).

**Open.**  The dry-run and real pass share one hash and cache; relies on reset between passes (arm-thumb-gen.c, not read).

## `th_pic_reloc_for_sym`

- hash: 29a2245fdd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Chooses the relocation (RODATA_OFF, GOTOFF or GOT32) for a symbol in a PIC / text-data-separation build.

**Needs.**
1. RODATA_OFF only for symbols in the main .rodata reachable from the anchor.
2. GOT32 for undefined or COMMON constants that may land in .rodata.
3. GOTOFF only for data reachable from r9.
4. Same answer in dry run and real pass for a symbol.

**Checked by.**
1. 1924, 1927.
2. 1933-1945.
3. 1946-1948 (static, defined, not in code, not same section).
4. NOTHING: sym_off comes from the caller; a symbol still in COMMON at the dry run and placed later would change relocation size; not checked.

**Tried.**  Not run: judge uses -fno-pic, th_pic_reloc_for_sym never executed in my programs.

**Open.**  Need 4 (dry-run vs real pass agreement for a symbol that leaves COMMON) not examined. unreachable: PIC with the YasOS loader. Callers: tcc_gen_machine_rodata_anchor_ir_sites (arm-thumb-emit.c:1965, returns early unless share_rodata && text_and_data_separation), the SB-relative fast path of the constant load (arm-thumb-emit.c:2078, `pic && text_and_data_separation && sb_relative_got`) and the literal-pool path (arm-thumb-emit.c:2189, inside `pic && text_and_data_separation`). text_and_data_separation is set only by the YasOS target default (driver/libtcc.c:2711) or -mpic-data-is-text-relative (libtcc.c:5155) and needs the R9 data base the YasOS loader sets up; the judge builds -fno-pic (libtcc.c:5053 clears it) and runs bare metal with no R9 base. (rework 2026-12-10, claude-opus-5-5)

## `tcc_gen_machine_rodata_anchor_ir_sites`

- hash: 34841aaffa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts IR operands whose symbol would use RODATA_OFF so the allocator can reserve an anchor register.

**Needs.**
1. Count is only a heuristic (floor): over/under-count only moves bytes.

**Checked by.**
1. Comment at 1952-1957; result only feeds regalloc.

**Tried.**  Not run (no share_rodata under the judge).

**Open.**  Correctness does not depend on it by its own statement; not verified.

## `th_emit_sym_addend`

- hash: ecc1ba9871
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Adds a symbol addend imm to the address already in r, directly or via a literal-pool constant and a scratch register.

**Needs.**
1. imm == 0 skip is exact.
2. Scratch register differs from r.
3. Flags may be clobbered safely (flags_safe).
4. Literal entry matches the ldr position and size.

**Checked by.**
1. 1988-1989.
2. 1995.
3. flags_safe() at 1990, 2010.
4. 2005-2009.

**Tried.**  Not run: only reached on the SB-relative GOT path, off under -mno-sb-relative-got.

**Open.**  imm wider than 32 bits (int64) not considered. unreachable: PIC with the YasOS loader. Both callers, arm-thumb-emit.c:2091 (SB-relative GOT path, `pic && text_and_data_separation && sb_relative_got`, 2078) and arm-thumb-emit.c:2257 (GOT32 branch under `pic` + `text_and_data_separation`, 2203-2205), need text/data separation, i.e. the R9 data base of the YasOS loader (driver/libtcc.c:2711, 5155); the judge builds -fno-pic (libtcc.c:5053) and runs bare metal. (rework 2026-12-10, claude-opus-5-5)

## `load_short_from_base`

- hash: 314c9a69d4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits LDRSH r,[base +/- fc]; returns whether it encoded (caller picks it only for signed halfwords; `sign` is the offset sign).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing needed

**Open.**  nothing

## `load_constant_from_holding_reg`

- hash: 32a62dc9f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loads a 32-bit constant into reg by copying it from another register already holding it, when a MOV imm would take 4 bytes; returns 1 if emitted.

**Needs.**
1. imm_cache[rr] reflects the live content of rr.
2. Not within a pending IT block.
3. Only when the copy is shorter than the immediate form.
4. Source is a core register below SP.

**Checked by.**
1. arm-thumb-emit.c ot() decode invalidation (lines 275-440), imm_cache_reset_all at IR boundaries.
2. 2417 mov_equiv_it_pending.
3. 2420.
4. 2418, 2422.

**Tried.**  p2.c/p4.c: repeated 0x12345678 constants near compares: same (copy branch 2427 hit in p4).

**Open.**  The cache correctness rests on ot()'s decode, which was not audited here; branch targets reset assumed.

## `tcc_machine_load_constant`

- hash: 37b7e35d02
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Materializes a 32/64-bit constant or symbol address into a register (pair), skipping the load when imm_cache says the register already holds it.

**Needs.**
1. imm_cache entry valid (same value, no sym) means the register still holds it.
2. 64-bit: both halves written.
3. Cache updated only for non-sym 32-bit loads.
4. Value compared as int64 vs cached int64.

**Checked by.**
1. 2455-2458, cache maintained by ot() invalidation.
2. 2466-2479.
3. 2488-2493.
4. 2457: sign-extended mismatch only causes a harmless miss.

**Tried.**  p3/p4 with repeated constants, 64-bit constants and symbol addresses: same.

**Open.**  64-bit early-return skipped (is_64bit never cached, fine); a raw o() write that bypasses ot() decode (IT in cmp_result) not proved to invalidate dest.

## `tcc_machine_load_cmp_result`

- hash: ae4b8ae50b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Emits ITE cond; MOV dest,#1; MOV dest,#0 to turn flags into 0/1.

**Needs.**
1. 2 instructions fit the IT block (no 32-bit extra / flags clobber inside).
2. dest not SP/PC.
3. imm_cache for dest invalidated.
4. firstcond mask encoding right (ITE).

**Checked by.**
1. 2508-2509 ot_check inside IT (16-bit forms set no flags there; flags_safe presumed IT-aware).
2. 2502.
3. ot() decode of the two MOVs invalidates dest (arm-thumb-emit.c 275-292), not read in detail.
4. 2507.

**Tried.**  p2.c ran compares into many variables, but the judge reports tcc_machine_load_cmp_result never ran (comparisons go through SETIF/SELECT elsewhere).

**Open.**  The raw o() IT is invisible to ot()'s IT tracking (comment at arm-thumb-gen.c:1369). unreachable: dead code. No caller in source/: grep finds only the definition (arm-thumb-emit.c:2498), its declaration (include/tcc.h:5140) and the comment at arm-thumb-gen.c:1369; the only call is in the unit test tests/unit/arm/armv8m/test_gen_dispatch_smoke.c:784, which no judge build runs. (rework 2026-12-10, claude-opus-5-5)

## `tcc_machine_load_jmp_result`

- hash: 46f62ffc3e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Emits `MOV dest,#1 ; B.W +2 ; <gsym patches jmp chain here> MOV dest,#0` (swapped when invert), materializing a pending jump chain as 0/1.

**Needs.**  1. dest_reg is a real register (not PREG_REG_NONE).
2. On armv6m dest_reg <= 7.
3. The second MOV is exactly 2 bytes, so B.W +2 (target = B.W address + 4 + 2) lands right after it, not mid-instruction.
4. The MOVs do not clobber flags a later reader needs.
5. Caches are reset at the merge point.

**Checked by.**  1. line 2516 (ICE).
2. line 2520 (ICE).
3. NOTHING: it relies on flags_safe() returning NOT_IMPORTANT so MOVS T1 (16-bit) is chosen for 0/1 on low registers; with codegen_flags_live (BLOCK) or dest_reg > 7 the MOV is 32-bit and the branch would land inside it.
4. flags_safe() in th_generic_mov_imm (arm-thumb-gen.c:92), but the branch is emitted before gsym with the flags already consumed.
5. line 2529 codegen_internal_merge_point.

**Tried.**  Searched all of source/ for callers: none. Only the declaration (tcc.h:5141) and a unit test (tests/unit/arm/armv8m/test_gen_dispatch_smoke.c:795) reference it, so no C program can reach it and the judge cannot attack it; no program written.

**Open.**  unreachable: no caller in source/ (rework 2026-12-10: grep of source/ finds only the definition arm-thumb-emit.c:2514 and the declaration tcc.h:5141; the unit test tests/unit/arm/armv8m/test_gen_dispatch_smoke.c:795 is not a judged build). Condition 3 is a latent bug if the function is ever wired in (flags live or high dest_reg gives a 4-byte false-MOV and B.W +2 lands mid-instruction). Dead code; could be removed.

## `gen_increment_tcov`

- hash: 7bbd5363c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Empty stub (trace only); coverage counters are not implemented on Thumb.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed; no effect.

**Tried.**  Reached only under -ftest-coverage (tccdbg.c:3769). Verifier: out/v2.c sets it with `#pragma comment(option, "-ftest-coverage")`: armv8m-tcc segfaults in tcc_tcov_end at -O0 (judge `error`). Rework 2026-12-10: out/rw1.c with `// flags: -ftest-coverage` compiles but fails to link (`undefined symbol '__store_test_coverage'`: lib/tcov.c is not built for ARMv8-M, judge `error`); out/rw2.c, the same plus a no-op `__store_test_coverage` under `#ifdef __TINYC__`, ran it (2 of 2 lines), `same` at every level.

**Open.**  The stub emits no counter increment, so -ftest-coverage on Thumb records nothing (a missing feature, the program output cannot show it); the tcov runtime is not shipped for ARMv8-M, so a real -ftest-coverage link needs it supplied.

## `thumb_call_reg_handler`

- hash: 449960ee38
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the opcode of the th_*_reg handler `fn` called with the given operands, dispatching by pointer compare to direct calls.

**Needs.**  1. Every direct branch calls the same function as fn would (same argument order).
2. Unknown fn falls through to the indirect call.

**Checked by.**  1. lines 2682-2705: each compare is paired with the call of the same name (read all 12, they match).
2. line 2707.

**Tried.**  Read; pairs checked by eye. Callers in arm-thumb-alu.c (167, 706, 1591) pass handler.reg_handler. th_cmp_reg ignores rd, which is harmless. Verifier: out/v1.c (19 of 26 lines) and out/v3.c (16 of 26) ran it, `same` (64-bit shifts and adds, 32-bit ALU ops).

**Open.**  Whether any caller passes a handler outside the 12 (falls to the indirect path, which the comment says is miscompiled for sret) was not enumerated.

## `thumb_require_materialized_reg`

- hash: c6a3167dae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Raises an ICE unless reg is a hardware register 0..15.

**Needs.**  none beyond the types

**Checked by.**  line 2712: rejects PREG_REG_NONE and any value outside 0..15.

**Tried.**  Verifier: out/v3.c (argument rotations g3(b, c, a) that need a move cycle broken through a scratch, arm-thumb-call.c:635) ran 4 of 5 lines, `same` (the ICE line 2714 not, as expected).

**Open.**  nothing

## `thumb_exclude_mask_for_regs`

- hash: b57f55f634
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns a bitmask with bit r set for each regs[i] in 0..15; others (negative, spilled, >15) are ignored.

**Needs.**  none beyond the types

**Checked by.**  line 2723 skips out-of-range values; shifts stay < 32.

**Tried.**  Verifier: out/v1.c and out/v3.c (64-bit shifts by a literal in many shapes) did not reach it: its caller, arm-thumb-alu.c:1225, is the fallback of a 64-bit shift by 1..31 only when the destination half written first aliases the source half still to be read (dst_hi == src_lo for <<, dst_lo == src_hi for >>), which depends on the register allocator; no short program found. Rework 2026-12-10: out/rw3.c (64-bit shifts by literals of second/third parameters, chains, a loop) and out/rw4.c (five to ten live 64-bit values shifted so a dying source half can be reused for the result) did not reach it either, `same`.

**Open.**  unreachable: its only caller is the sh 1..31 fallback of thumb_emit_shift64_mop (arm-thumb-alu.c:1224-1225), reached only when the destination half written first aliases the source half still to be read (dst_hi == src_lo for <<, dst_lo == src_hi for >>, alu.c:1197-1216). Third pass, read along every source of the registers: (1) a spilled or immediate source half is loaded into a scratch chosen with the destination pair already in `excl` (alu.c:1044-1063, 1071-1104), and a spilled destination's scratches are taken while the source registers are still live at this instruction (tcc_ls_find_free_scratch_reg, machine/tccls.c:482, counts intervals with end >= idx), so neither can alias; (2) the linear scan allocates a pair with intervals ending at cur->start still active (strict expiry), so its free-register paths never hand out the source's registers; boundary reuse (ir/regalloc_scan.c:2181-2250) gives the source's exact pair (dst_lo == src_lo, dst_hi == src_hi), alive_share refuses a holder live at cur->start (ra_alive_reg_shareable, regalloc_scan.c:1193-1225), ra:pair_victim only evicts values that outlive cur; (3) after allocation, ra_copy_propagate and ra_retarget_producer refuse a register any interval holds in [def, last use] (regalloc_post.c:716-740, 1129-1155), tcc_ir_move_coalescing renames only r0 and accepts an overlap at dst's last use only when the new value's r0 is that same register (regalloc_post.c:2010-2060), and the phase-3 scratch fixup skips 64-bit intervals (ir/codegen.c:1934-1936). No path yields a pair whose high register is the source's low one, so no judged build reaches the call. Callers rely on ignored values meaning no exclusion; not attacked.

## `thumb_is_hw_reg`

- hash: 71aa973d2a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True iff reg is in 0..15.

**Needs.**  none beyond the types

**Checked by.**  line 2730.

**Tried.**  Trivial. Verifier: out/v1.c and out/v3.c ran it (2 of 2 lines), `same`.

**Open.**  nothing

## `decbranch`

- hash: 93d4a1df29
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Decodes the target/chain address from an emitted Thumb branch instruction (T1 `B<cond>`, T2 `B`, T3 `B<cond>.W`, T4 `B.W`, or `CBZ`/`CBNZ`) at offset `pos`.

**Needs.**
1. Every Thumb branch encoding placed on a patch chain or patched by `th_patch_call` is decoded as the exact inverse of its encoder.
2. Signed offsets are sign-extended properly for T1 (8-bit), T2 (11-bit), T3 (20-bit), and T4 (24-bit), and unsigned forward offset for CBZ/CBNZ.
3. Reading `xb` at `pos + 2` does not read out of bounds on a 16-bit branch at the end of `cur_text_section->data`.

**Checked by.**
1. `arm-thumb-emit.c:550-616` (inverse of `th_encbranch_8`, `th_encbranch_11`, `th_encbranch_b_t3`, `th_packimm_10_11_0`, and `th_cbz`).
2. `arm-thumb-emit.c:553-556, 561-564, 578-582, 598-602, 607-610`.
3. NOTHING — `arm-thumb-emit.c:546` reads `pos + 2` unconditionally before checking instruction width (safe in practice because function epilogue/padding or buffer growth follows).

**Tried.**  `out/cbz_branches.c` (`same`, 39/44 lines ran; missing lines are negative T1/T2/T3/T4 backward-link sign extensions and line 614 error).

**Open.**  Unconditional 2-byte read at `pos + 2` on 16-bit branches; negative-offset backward branches in T1/T2/T3/T4 only tested when link < `pos + 4`.

## `th_patch_call`

- hash: 0bd93912e6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Patches a Thumb branch at offset `t` to jump to `a` (or replaces a 16-bit branch to `t + 2` with `NOP` `0xbf00`) and returns the branch's previous target via `decbranch`.

**Needs.**
1. `a` is not in the middle of an instruction widened over an alignment pad.
2. `decbranch(t)` returns the previous link before `*x` is modified.
3. Opcode, condition, and `Rn` bits are preserved across all branch encodings (T1, T2, T3, T4, CBZ/CBNZ).
4. Out-of-range targets for T1, T2, CBZ/CBNZ, and T3/T4 are rejected rather than silently truncated.
5. Turning a branch to `lt + 2` into `0xbf00` only occurs for 16-bit branches.

**Checked by.**
1. `arm-thumb-emit.c:694-696` (`th_widened_contains_mid`).
2. `arm-thumb-emit.c:698`.
3. `arm-thumb-emit.c:704, 709, 715-716, 724-725, 743`.
4. `th_encbranch_8` / `th_encbranch_11` (`thumb.c:482, 493`) and `arm-thumb-emit.c:738-739` ICE; NOTHING checks 20-bit/24-bit range in `th_encbranch_20` (`thumb.c:501`) for T3/T4 jumps exceeding +/-1 MiB or +/-16 MiB.
5. `a` is an instruction boundary, so `a == lt + 2` cannot hold for a 4-byte branch at `lt`.

**Tried.**  `out/cbz_branches.c` (`same`, 37/43 lines ran).

**Open.**  Range check missing in `th_encbranch_20` for >1 MiB single-function conditional branches; `a == lt + 2` path (line 701) and ICE paths unexercised.

## `tcc_machine_addr_of_stack_slot`

- hash: 3f0dbdda88
- status: draft
- report: fp-offset-cache-stale-register-after-join.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Materializes the address of a local/spill (`is_param == 0`) or stack-parameter (`is_param == 1`) slot into `dest_reg` using `R_FP` or `R_SP`.

**Needs.**
1. `dest_reg != PREG_REG_NONE`.
2. `frame_offset` is adjusted by `param_frame_offset` or `fp_adjust_local_offset` (including `scratch_push_sp_bias` when `!need_frame_pointer`).
3. Offsets outside `th_add_imm`/`th_sub_imm` range materialize without clobbering `base_reg` when `dest_reg == base_reg`.
4. `-ffp-offset-cache` hits only when `cached_reg` still holds `base_reg + frame_offset` across control flow and never elides an instruction inside an `IT` block.

**Checked by.**
1. `arm-thumb-emit.c:2318-2319`.
2. `arm-thumb-emit.c:2321-2327`.
3. `arm-thumb-emit.c:2363-2396`.
4. NOTHING — covered by `docs/bugs/fp-offset-cache-stale-register-after-join.md` (open).

**Tried.**  `out/lea_writeback_pld.c` (31/41 lines ran), `out/nested_tramp_chain.c`, `out/writeback_kinds.c` (`same`).

**Open.**  Lines 2383-2386 (`dest_reg == base_reg` with large offset, impossible when `base_reg == R_FP` or `R_SP` is excluded as destination) and `-ffp-offset-cache` path (known bug).
