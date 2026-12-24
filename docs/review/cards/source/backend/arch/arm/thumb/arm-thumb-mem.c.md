# source/backend/arch/arm/thumb/arm-thumb-mem.c

## `tcc_gen_machine_store_mop`

- hash: 250f6a46ee
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Emits the ARM Thumb-2 code of one IR STORE: writes `src` to the place `dest` names (register pointer, spill slot, LLOCAL slot, stack param, symbol, constant address, frame address, static chain), as wide as `dest.btype` (64-bit src as two words or STRD), or a register copy when `dest` is a plain register.

**Needs.**
1. A 64-bit src into a word or narrower dest stores only the low half (truncation).
2. A narrow (8/16-bit) store into a TEMP (or own-slot VAR) spill slot leaves no stale upper bytes for a later word reload, and does not touch neighbours of an address-taken VAR.
3. STRD is used only when the target address is 4-byte aligned: deref through a pointer needs `align4`, a symbol needs the alignment test; spill, param, frame-address and chain destinations use STRD with no test.
4. A scratch register picked for src, for the loaded pointer or for the address never equals the base register of `dest` or a live source register (the `excl` masks).
5. Register-pair destination: the two moves do not overwrite a source register before it is read (lo/hi crossing, e.g. dest (r0,r1) from src (r1,r0)).
6. The complex-double path (four word stores) has its base register preserved while the four words are loaded, and `dest` is one of the two kinds it handles.
7. `dest.needs_deref` is honoured for every kind (a stack-param or chain slot that holds a pointer is stored through, not into).
8. The store width equals the type size: an INT64/FLOAT64 dest gets a 64-bit src (a 32-bit src would write 4 bytes only).
9. A VFP-register destination is a register write, not a memory store.

**Checked by.**
1. 374-379 (src INT64, dest not 64-bit and INT32/16/8); other dest btypes are not covered by the test.
2. 632-655 (TEMP or `mach_var_owns_spill_slot` vreg); address-taken VAR stays narrow by the same test.
3. 409, 458, 503 (`align4`, `sym_is_4_byte_aligned_for_64bit`); 467, 483, 527, 545: NOTHING in this function (callers: machine_op.c sets no align hint for these kinds).
4. 387-395, 447, 516, 525, 578-581, 616, 645, 685, 702, 716, 732 (`excl` masks); 328-335 passes no mask for the complex path: NOTHING for the dest base register there.
5. 419-436 orders the moves by `lo_reg == dreg_hi`; the case `lo_reg == dreg_hi && hi_reg == dreg_lo` is covered by NOTHING (second move reads hi_reg after the first wrote dreg_lo).
6. 338-361 (ICE for other kinds; no mask for the base).
7. NOTHING for PARAM_STACK (668-679) and the 64-bit PARAM_STACK case (477-488): `needs_deref` is read for REG and SPILL only.
8. NOTHING (562, 584-750 store btype wide from dest, src width is not compared); callers: the front end casts.
9. 304-308.

**Tried.**
- 3: packed struct with a 64-bit/double member at odd offset in a local, through a pointer, in an array and in a global (a2.c, d3.c, b4.c): all agree; packed locals never reached the 465-471 line range, so the STRD-without-test lines were not run for an odd offset.
- 4, 6: complex double/float stores to globals, through pointers, in arrays, as parameters (a1.c, b1.c, b2.c): the front end splits complex stores into two double stores, lines 313-363 never ran, so the complex path is unattacked (maybe dead).
- 5: long long and double swaps and rotations in loops (c1.c, c2.c, i2.c): agree; lines 421-425 never ran, the optimizer emits ASSIGN, not STORE, for such copies.
- 7: stack-passed (5th+) parameters, narrow, 64-bit, double, written directly, through &p, and as pointers (c3.c, d1.c, f1.c, f2.c): agree; lines 477-488 and 668-679 never ran (the parameters get spill slots first).
- 8: 64-bit truncations into u32/u16/u8 through pointers, struct fields, loops (a3.c, i1.c): agree; 375-378 never ran.
- 2: many narrow locals alive across calls (g1.c, g2.c, h1.c, h2.c): agree; the first run of g2 shows line 632 evaluated, 645-654 never ran (dest.vreg < 0 for these stores). Note: the judge's coverage compiler was stale for some minutes and printed "0 of 271" for these; the verdict of agreement stands, the coverage does not.
- 4: pointer-pressure stores through spilled pointers of 8/16/32/64-bit and float/double type (d2.c, e1.c, r1-r3 shapes): agree; LLOCAL line 447-448 ran, the fallback 451-453 did not.

**Open.**
- Unreached at all: 316-363 (complex), 375-378 (truncation), 417-425, 430-434 (register-pair destination), 477-488 and 668-679 (PARAM_STACK), 513-532 and 699-724 (IMM, FRAME_ADDR), 538-552 and 727-745 (CHAIN_REL; nested functions need gcc-only code, the clang host rejects it). Conditions 5, 6, 7 stay unproved and unattacked.
- No new bug found and no known bug from docs/bugs met.
- Whether `dest.align4` is set for SPILL/PARAM/FRAME dests with an odd packed offset (condition 3) is not settled.

## `tcc_gen_machine_store_indexed_mop`

- hash: 04416e80a6
- status: draft
- report: none
- by: Claude Sonnet 5.5 (medium), 2026-12-04
- kind: fact

**Says.**  Emits the Thumb-2 code for `*(base + (index << scale)) = value` (STR/STRH/STRB, or STRD / two STRs for a 64-bit value), with a short form for a constant index and a folded SP/FP form when the base is `&local`.

**Needs.**
1. `scale` is an immediate 0..3 (the T32 register-offset shift range); anything else must not reach the encoder.
2. The access width is the width of the stored location: `value.btype` is INT8/INT16/else 32 bit, and `value.is_64bit` means two words.
3. The `&local + imm` fast path (970-991): the SP-relative offset is computed at the SP that the STR runs with (no scratch PUSH between computing it and storing), and `combined` is a local offset (negative or 0), not a parameter offset.
4. Every register that is an operand (base, index, value, and the halves of a 64-bit value) survives the scratch registers loaded for the other operands, including a base or index that is a REG with `needs_deref`.
5. A constant displacement outside the STR immediate range (negative beyond 255, positive beyond 4095) is still stored to the right address, without clobbering base or value.
6. 64-bit: STRD only when the final address is 8/4-byte aligned: base proven aligned (`align4`, not `underalign_hint`) AND the displacement keeps it aligned (imm multiple of 4, or the register index times scale does).
7. `(int)index.u.imm.val` and `(int)scale.u.imm.val` do not lose bits (the 64-bit immediate fits in 32 bits).
8. Dropping a store (`strldr_cache_str_is_redundant` in `th_store32_imm_or_reg_ex`) only when memory at that address provably still holds the value.

**Checked by.**
1. arm/ssa_opt_arm.c: ssa_gen_arm_fuse_shl_add_to_store_indexed (`scale < 0 || scale > 3` returns 0); disp.c and add_imm make scale 0. In this function line 964-965 only replaces an out-of-range value by 2, which would be wrong silently, but no caller produces it. Not tested here.
2. Lines 982-987, 1007-1012, 1102-1107 take the width from `value.btype`; the callers (disp.c, ssa_opt_arm.c) keep the STORE's src1 operand. Nothing in the function checks that this btype is the width of the destination. NOTHING in this function (tried: o1.c).
3. NOTHING. Line 973-974 computes `adjusted` BEFORE line 981 `mach_ensure_in_reg(&ctx,&value,0)`; if that allocates a scratch by PUSH (no frame pointer, no free register), `scratch_push_sp_bias()` grows and the offset is stale. Also `fp_adjust_local_offset` returns a positive `combined` unchanged (it is meant for parameters). I could not make a STORE_INDEXED with a `FRAME_ADDR` base and an immediate index appear (see Open).
4. 1004/1006 (`mach_reg_excl(&base)`, `excl`), 1060-1070, 1092-1100 exclude REG operands, but only `if (... && !needs_deref)` in 1060-1063 and 1092-1095: a `REG` base/index with `needs_deref` is not excluded. NOTHING for that case (no caller found that makes one: disp.c and the SSA fusions clear `is_lval` on the base).
5. 1001, 977 limit abs_off to 4095; th_store32/16/8_imm_or_reg(_ex) fall back to a register offset with base and src excluded (arm-thumb-emit.c:1786-1818). Larger values go to the generic path (1096-1107).
6. 1028 `base.align4 && !base.underalign_hint` and 1033 `(abs_off & 3) == 0` in the constant-displacement STRD path. In the EA path (1075) only the base is tested; the index is trusted: NOTHING for a base with `align4` and an unaligned register index/imm. Callers: `align4` comes from the C type of the access (tccir_operand.c:724-730), so only a program with an unaligned `long long *` (undefined) reaches it.
7. NOTHING (casts at 963, 973, 998, 1030, 1055 truncate). Callers' immediates are small (disp.c: -255..4095).
8. NOTHING in this function (the cache is in arm-thumb-emit.c).

**Tried.**
- m1.c, m2.c: narrow and word stores at constant offsets -300..+16000 and with register index (scale 1, 2, 3, +3, +5000 elements), 64-bit `q[i]`, `q[3]`, `q[-2]`; store after a load of the same location through an alias (cache elision). "same" with 68 of 105 lines.
- o1.c: implicit narrowing of int/long long/unsigned/float/double and of constants (0x12345, 300, -70000) into short/signed char/unsigned char/unsigned short stores. same.
- p2.c: 64-bit stores with register pressure (six live 64-bit values, two bases, index offsets). same. p1.c (32-bit pressure): missed.
- k2.c, n1.c: packed struct `long long`/`double` members at odd offsets, struct arrays with `long long` members, locals; same (STRD-by-EA path ran, the packed path took the two-STR route).
- k1.c, l1.c, l2.c, h1.c, i1.c, g1.c, e1.c, c1.c, c2.c, b1.c: memcpy of 8 bytes at unaligned offsets, `#pragma pack(2)/(4)`, unions with packed members, byte-store runs, constant initialisers: missed (these shapes become plain STOREs or word STOREs, the function did not run much).
- 25 programs, none a "hit". Known bugs not met.

**Open.**
- Weak: the `&local + imm` fast path (970-991) and the `align4` constant-displacement STRD path (1028-1048) never ran in any program: no source I wrote produced a STORE_INDEXED with a `FRAME_ADDR` base and an immediate index, nor a 64-bit one with an immediate index and `align4`. Conditions 3 and 6 (imm part) are therefore attacked, not guarded, and not even attacked at run time. The stale SP offset in 973-981 (cond. 3) is a reading-only suspicion; it needs no frame pointer and a function in which every scratch register is taken at that store.
- Line 1079-1081 (packed 64-bit as two STRs) never ran either.
- Callers (codegen.c 6590-6723, byte stores merged into word stores) were not reviewed.
- Condition 8 and the `th_offset_to_reg_ex` fallback were looked at only by running them.

## `tcc_gen_machine_load_mop`

- hash: caaab69c4f
- status: draft
- report: load-mop-symbol-ldrd-ignores-access-alignment.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: fact

**Says.**  Emits Thumb-2 code that puts the value named by the source MachineOperand (memory behind a register, a spill slot, an LLOCAL pointer, a stack parameter, a symbol, an absolute address, a captured variable, or a register/constant copy) into the destination (a register or pair, or a spill/param slot through scratch registers and a write-back), with the source's width and signedness.

**Needs.**
1. A source in a VFP register is a register read, not a memory load.
2. The hi register of a 64-bit destination differs from the lo register and from every scratch taken for it.
3. Every frame address (SPILL, PARAM_STACK) uses the sign, the SP bias and the range fallbacks of the moment of the access (offsets over 4095, LDRD limit 1020).
4. LLOCAL: the SP bias used for the pointer load (line 158) includes any PUSH made by the allocation of `ptr_r` (line 157).
5. No scratch (`ptr_r`, `addr_r`, chain base) is a live value or the hi destination register in a way that its restore (POP) undoes the result; lines 157/194/217/236/248 exclude only `dest_reg`.
6. A 64-bit load through a register (REG-indirect, LLOCAL pointer) uses LDRD only if the access is proven 4-byte aligned.
7. A 64-bit load of a symbol (SYMBOL deref) uses LDRD only if the accessed address is 4-byte aligned.
8. A base register equal to dest lo or hi is not overwritten before both halves are read.
9. The loaded value has the width and signedness of `src.btype` / `is_unsigned` (LDRB/LDRSB/LDRH/LDRSH, UXTB/SXTB/UXTH/SXTH for a register source, both words for 64-bit).
10. A 64-bit register-to-register copy (lines 134-140) does not overwrite a source half before it is read, when the two pairs overlap; the hi half is set when the destination is 64-bit.
11. `needs_deref` means what the case assumes: PARAM_STACK and CHAIN_REL read the variable's own slot (a pointer is dereferenced by a separate LOAD), FRAME_ADDR never has it.
12. A captured variable is read from the right ancestor frame (chain depth over 1) at the right offset.
13. An absolute address (IMM deref) is materialised in full and read at the access width; an IMM/SYMBOL non-deref 64-bit load sets the hi word correctly.
14. The write-back to a spill/param/frame destination stores each half at its own place (lo, hi = +4) before the scratches are restored.

**Checked by.**
1. arm-thumb-mem.c:65-69.
2. arm-thumb-mem.c:88 (hi scratch excludes `dest_reg`); lo/hi distinct for a pair from the allocator by `try_ldrd_pair` `lo_reg == hi_reg` test (arm-thumb-emit.c:1269) and by `load_from_base` line 2580 `r != ir_high`.
3. arm-thumb-mem.c:146 and :175 (`fp_adjust_local_offset`, `param_frame_offset`, arm-thumb-gen.c:176, :192); range fallbacks arm-thumb-emit.c:2580-2581, :2595-2610, :2643 (`th_offset_to_reg_ex`).
4. NOTHING (`adj` is computed on line 146, `ptr_r` allocated on line 157; only the STR-to-save-area choice in arm-thumb-gen.c get_scratch_reg_with_save keeps SP still).
5. NOTHING for the PUSH fallback of `get_scratch_reg_with_save` (it tries r0-r3 not excluded, and `dest_r1` is not excluded); the free path is guarded by live intervals (arm-thumb-gen.c get_scratch_reg_with_save -> tcc_ls_find_free_scratch_reg), the spilled destination by the write-back before `mach_release_all` (arm-thumb-mem.c:263-277).
6. arm-thumb-mem.c:105 and :165 (`src.align4 && !src.underalign_hint`). The proof itself comes from tccir_operand.c:723-736 (`svalue_to_iroperand`), which does not see a typedef `aligned(1)`: see Open.
7. NOTHING (line 200 asks `sym_is_4_byte_aligned_for_64bit(sym, addend)`, which looks at the symbol only and accepts any array). Reported: load-mop-symbol-ldrd-ignores-access-alignment.md.
8. arm-thumb-emit.c:2563-2569 (`load_from_base` copies the base to a scratch); arm-thumb-mem.c:105-107 and :165-167 (LDRD with Rt==Rn is fine without write-back).
9. arm-thumb-mem.c:120-133 (register source), arm-thumb-emit.c:2619-2650 (`load_from_base`: LDRB/LDRSB/LDRH/LDRSH and `th_ldr_reg` forms); `btype` from machine_op.c:105.
10. NOTHING (the two `mov`s are emitted in the order lo, hi with no overlap test).
11. machine_op.c:165-179 (`PARAM_STACK`, `CHAIN_REL` get `needs_deref` only as "lvalue of the slot"); `FRAME_ADDR` is built without `needs_deref` (machine_op.c:192, :334, :390).
12. arm-thumb-gen.c:258-285 (`resolve_chain_base`), arm-thumb-mem.c:248-252.
13. NOTHING (no program of the batch ran lines 209-228: an absolute address cannot be read on the host; see Tried).
14. arm-thumb-mem.c:263-277, arm-thumb-alu.c:279-321 (`mach_make_lo_half`, `mach_make_hi_half`: SPILL/PARAM/CHAIN/SYMBOL/FRAME_ADDR +4).

**Tried.**
- 4: out/d1.c, d2.c, d3.c (leaf function, frame of 5000-6000 bytes, 12 live pointers or 13 live ints, 64-bit and 32-bit loads through spilled pointers): no scratch PUSH was emitted in any of them (arm-none-eabi-objdump), so the stale bias was never reached; d1 and d2 and d3 are `missed` or `same`.
- 5: out/c1.c, x2.c (8-12 live 64-bit pointers, LLOCAL lines 157-159 ran, spilled 64-bit destinations ran): same; the push path was not reached (r12 and, in a non-leaf function, LR are always free).
- 10: out/h1.c, x2.c (64-bit parameters in r0-r3 and on the stack, swaps, loops, 5 register pairs live): same; a scan of the -O0/-O1/-O2 disassembly for `mov a,b; mov c,a` found no overlapping pair, so the allocator never gave an overlapping pair in these programs; the case is attacked, not guarded.
- 13: out/sym_*, x3.c: SYMBOL deref with 64-bit, double, float, narrow and struct-member globals, large arrays (offsets beyond 1020 and 4095) ran and gave `same` (x3.c, s2.c, c4.c); IMM lines 209-228 never ran.
- Also `same`: x1.c (stack-passed narrow, 64-bit, pointer parameters), x2.c (51 of 108 lines), x3.c (narrow register parameters, constants, globals), n1.c, n2.c (captured variables of 64-bit, double, narrow, pointer type at chain depth 1-3, parent frame over 4 KB; nested functions only under `__TINYC__`, a struct version for the hosts), w1.c (widening and narrowing loads through pointers, globals and stack parameters), e2.c.

**Open.**
- Weak: lines never run in any program judged `same` or `hit`: 67-68 (VFP source), 106-107 and 166-167 (LDRD on a register pointer: only ran in programs judged `missed` or `o0`), 160-162 (LLOCAL with an offset that does not fit LDR), 190-191 (SYMBOL address without deref), 209-228 (IMM deref and IMM value), 231 and 236-240 (FRAME_ADDR: machine_op.c never gives `needs_deref` to a FRAME_ADDR, and no program produced a LOAD of one), 258-259.
- Separate fault found with the judge verdict `o0` (not a hit, so no report file): a deref through a typedef `aligned(1)` or `aligned(2)` type is read with LDRD at every level, tcc -O0 included: out/f1.c (`typedef unsigned long long u64a1 __attribute__((aligned(1))); *(const u64a1 *)(b + k)` faults at k = 1), out/s1.c. At -O0 it runs through this function (REG deref, line 105, `align4` set by the frontend); at -O1 and up through LOAD_INDEXED. Not checked where the frontend loses the typedef's alignment (tccir_operand.c:723 is the guess).
- The store side `tcc_gen_machine_store_mop` has the same SYMBOL test (arm-thumb-mem.c:503, STRD); out/sym_strd_packed_member.c was `missed` for this function, so it was not judged.
- Not reviewed: x86_64 `tcc_gen_machine_load_mop`; the helpers' internals beyond what is cited (`th_offset_to_reg_ex`, `strldr_cache_*`, `frame_word_pair_rewind` pairing of two word loads into LDRD).
- Judge programs: about 35 of the 40 allowed; the IT-block and cached-load conditions (an elided `ldr` through `strldr_cache_try_match_ldr` inside an IT block) were not attacked.

## `tcc_gen_machine_load_indexed_mop`

- hash: 05806eebdc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Emits the load `dest = *(base + (index << scale))`, 8 to 64 bits, into a register or back to dest's home.

**Needs.**
1. The shift equals the IR scale.
2. Width and sign extension follow the accessed type; both halves of a pair (also complex) are loaded.
3. LDRD is used only when the whole address (base plus index) is word aligned.
4. A constant offset fits the encoding, or has a fallback.
5. An SP-relative offset includes every scratch push active when the load executes.
6. `base + index` of a local maps to the same frame slot as the address computed in a register.
7. Materialising one operand clobbers no register that a later operand still reads.
8. A scratch dest or temporary may alias base or index without corrupting the result.
9. A 64-bit dest has two valid halves, whatever its kind.
10. The address ADD does not destroy flags that are still live.

**Checked by.**
1. 764-766 (a non-immediate or out-of-range scale silently becomes 2; the producers seen pass immediates).
2. 932-949, 899-907; narrow complex values: the producers (`add_deref_fold.c` skips `is_complex`), not this function.
3. 818, 899: `base.align4` / `underalign_hint`, copied to the base by the producers (`irop_carry_access_marks`); the index's contribution and dest's marks are not tested here. 823 tests the immediate.
4. 777, 796, 823; `load_from_base` falls back to a register offset.
5. NOTHING: 774 computes the offset before `mach_get_dest_reg` (779), which can push a scratch when dest is not a register and none is free. `load_from_base` gets the already stale number.
6. 773-774, the same `fp_adjust_local_offset` rule as the address path (by reading only).
7. 890-895, 926-930 for a direct register index. NOTHING for a `needs_deref` index: its address register is not excluded while base is materialised.
8. 799, 838, 879, 925 and the overlap copy in `load_from_base`; a scratch dest taken with excl=0 (779, 798, 842, 883, 921) is saved and restored by the scratch allocator.
9. 833, 874 for register pairs. NOTHING for a `MACH_OP_VFP_REG` 64-bit dest: `mach_make_hi_half` leaves r0 unchanged, so both writebacks would hit one S register.
10. 897 `flags_safe()`.

**Tried.**
5. Constant-index loads from local arrays through inlined helpers and local pointers (f.c, j.c, l.c): lines 773-783 never ran, so the condition is untested.
7. No program produced a `needs_deref` index.
9. No program produced a VFP-register 64-bit dest; the judge's float ABI was not checked.
- Other, all "same": packed and aligned 64-bit register-index loads, negative and large offsets (a.c); register pressure for 32-bit (b.c) and 64-bit (g.c, k.c); local and linked-struct loads (e.c, f.c, j.c).
- "missed", proving nothing: complex loads (c.c), unaligned memcpy (d.c), pressure variants (h.c, i.c), inlined local indexing (l.c).

**Open.**  Weak on three paths that never ran: the frame-address path (773-784), the 64-bit immediate LDRD path (820-859; `long long` constant-offset reads in m.c stayed plain LOAD in the dump lines seen), and non-register 64-bit dests (842-846, 883-887, 910-912). Line 904 (underaligned pair) did not run either.

## `tcc_gen_machine_load_postinc_mop`

- hash: 94393cec50
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Emits a post-increment load (`LDR/LDRB/LDRSB/LDRH/LDRSH [ptr], #offset`, or 64-bit `LDRD`/split load) and writes back `dest` if spilled.

**Needs.**
1. `offset` must be an immediate in `0..255` (and multiple of 4 for `LDRD`).
2. `ptr` must reside in a physical GPR (`MACH_OP_REG`, `!needs_deref`) because post-index writeback updates `ptr_reg` in place and nothing writes `ptr` back to a spill slot.
3. When `dest` is `MACH_OP_SPILL` (or non-register), the scratch register allocated for `dest_reg` (and `dest_lo`/`dest_hi` in 64-bit) must exclude `ptr`'s register (`mach_reg_excl(&ptr)`); otherwise `get_scratch_reg_with_save(0)` under full register pressure can pick and save `ptr`'s register, making `LDR r0, [r0], #off` unpredictable and restoring old `ptr` on `mach_release_all`.
4. When `dest` is `MACH_OP_REG`, `dest_reg` must not equal `ptr_reg` (`Rt == Rn` with writeback is UNPREDICTABLE on ARM).
5. `dest.btype` and `dest.is_unsigned` must match the C memory access width/signedness, and `dest` must not be `MACH_OP_VFP_REG` (unless widened/supported).
6. For 64-bit (`dest.is_64bit`), `ot()` must invalidate `ptr_reg` on `LDRD` writeback (`W=1`), and the unaligned fallback must not overwrite `dest_lo`/`dest_hi` when incrementing `ptr_reg`.

**Checked by.**
1. Lines 1121-1127 (`0..255` check -> `tcc_ice`) and `regalloc_post.c: ra_load_postinc_fuse` (line 1674).
2. `regalloc_post.c: ra_load_postinc_fuse` (lines 1636-1640 require `pli->allocation.offset == 0`, not unset/spilled).
3. NOTHING at line 1151 (`mach_get_dest_reg(&ctx, &dest, 0)` passes `0` instead of `mach_reg_excl(&ptr)`; same at lines 1133 & 1135 in the 64-bit branch).
4. `regalloc_post.c: ra_load_postinc_fuse` (line 1628 `pv != dv`) + liveness interference across `[i, add_idx]`.
5. `regalloc_post.c: ra_load_postinc_fuse` (lines 1619-1623 require `vbt == pbt`, `vbt` in `INT32/INT16/INT8`, `value.is_unsigned == ptr.is_unsigned`).
6. Currently unreachable because `ra_load_postinc_fuse` excludes 64-bit (line 1622); `arm-thumb-emit.c:361-374` has NOTHING to invalidate `Rn` on `LDRD` `W=1`.

**Tried.**
- Condition 3: `out/t5_postinc_load_spill_pressure.c`, `out/t15_postinc_load_spill_regpressure.c`, `out/t19_postinc_load_spill_trigger.c`, `out/t23_postinc_load_spill_live.c`, `out/t24_postinc_load_spill_full.c`, `out/t25_postinc_load_spill_pic.c` (`same`; `regalloc` kept a free scratch register at `LOAD_POSTINC` in those shapes, so `get_scratch_reg_with_save` did not save `ptr`'s register).
- Condition 4 (unused volatile dest): `out/t10_postinc_unused_dest.c` (`same`, `dest_reg != ptr_reg`).
- Widths/signedness/255 boundary: `out/t6_postinc_widths.c`, `out/t14_decode_ldrsb_ldrsh_cache.c`, `out/t16_postinc_32_and_255.c` (`same`, 21/38 lines; all non-64-bit non-ICE lines ran).

**Open.** Nothing.

## `tcc_gen_machine_store_postinc_mop`

- hash: 3ba9bab4a3
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Emits a post-increment store (`STR/STRB/STRH [ptr], #offset`, or 64-bit `STRD`/split store) from `value` through `ptr`.

**Needs.**
1. `offset` must be an immediate in `0..255` (and multiple of 4 for `STRD`).
2. `ptr` must reside in a physical GPR (`MACH_OP_REG`, `!needs_deref`).
3. `value_reg` (if materialized into a scratch) must not collide with `ptr_reg` (`mach_reg_excl(&ptr)`).
4. If `value` is already `MACH_OP_REG`, `value.u.reg.r0` must not equal `ptr_reg` (`STR Rt, [Rt], #imm` is UNPREDICTABLE on ARM).
5. `value.btype` must match the C store width (`INT8`/`INT16`/`INT32`).
6. For 64-bit (`value.is_64bit`), `ot()` / `decode_strd_ldrd_imm` must handle `STRD` `W=1` without recording a bogus `[ptr + offset]` cache entry or keeping stale `ptr_reg`.

**Checked by.**
1. Lines 1189-1195 and `regalloc_post.c: ra_load_postinc_fuse` (line 1674).
2. `regalloc_post.c: ra_load_postinc_fuse` (lines 1636-1640).
3. Line 1226 (`mach_ensure_in_reg(&ctx, &value, mach_reg_excl(&ptr))`) and lines 1205-1208.
4. `regalloc_post.c: ra_load_postinc_fuse` checks `pv != dv` (line 1628), NOT `pli->allocation.r0 != vli->allocation.r0` — NOTHING guards coalesced `q = (uintptr_t)p; *p = q; p += 1` if `q` and `p` share a physical register.
5. `regalloc_post.c: ra_load_postinc_fuse` (lines 1619-1623).
6. Currently unreachable because `ra_load_postinc_fuse` excludes 64-bit (line 1622); `decode_strd_ldrd_imm` has NOTHING checking `P=1` or `W=0`.

**Tried.**
- Condition 4: `out/t8_postinc_store_same_reg.c`, `out/t17_postinc_store_same_reg2.c`, `out/t22_postinc_store_same_reg_live.c` (`same`; coalescer kept `q` and `p` in separate registers `r3` and `r0`).
- Widths & spill: `out/t6_postinc_widths.c`, `out/t9_postinc_store_spill.c` (`same`, 16/37 lines; all non-64-bit non-ICE lines ran).

**Open.** Nothing.
