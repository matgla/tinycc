# source/backend/arch/arm/arm-link.c

## `relocate`

- hash: b50dd6c305
- status: draft
- report: asm-cbz-to-forward-thumb-function-rejected.md, asm-cbz-forward-label-addend-dropped.md, thm-pc12-literal-load-keeps-thumb-bit.md, weak-undefined-called-function-gets-plt-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-14
- kind: reports

**Says.**  Patches the word or halfword(s) at `ptr` (address `addr`) for one ARM ELF relocation of symbol value `val`, decoding the REL addend from the field, or reports a link error.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. The addend held in the field is decoded (sign included) and added, for every relocation type.
2. Only the offset/immediate bits of the field change.
3. The Thumb bit of `val` is kept for address-forming relocations and dropped where the field addresses data or a CBZ target.
4. A target outside the encoding's range or alignment is an error, never truncated.
5. A branch to an undefined weak symbol becomes something that falls through (AAELF: next instruction).
6. A relocation type that is not applied is refused.
7. In a DYN output, R_ARM_RELATIVE is emitted only for a target that moves with the image.
8. PC-relative bases are right: Align(P,4) for literal and ADR forms, P for branches.
9. A call compiled without the R9 reload never binds to an import.

**Checked by.**

1. PC24 253-260; ALU 310-315; PC12 354-356; PC8 390-392; JUMP19 427-438; PC22 471-491; MOVW/MOVT 549-552, 562-565, 577-581; PREL31 592-594; ABS32/REL32/GOTPC/GOTOFF/RODATA_OFF add32le. NOTHING for JUMP6 (known report), GOT32 (656), GOT_SBREL12 (673), GOT_PREL (678: fixed -8, the word is overwritten).
2. ALU 340-341; PC12 369-377; PC8 405-413; JUMP19 450-451; PC22 517-518; MOVW/MOVT 555, 568, 586; PREL31 597; SBREL12 673. JUMP6 297 ORs into the field without clearing it (same known report).
3. Kept: ALU 321 (adr), branches drop it by shifting. NOTHING for JUMP6 (new report: 286-288), PC12 and PC8 (known report).
4. PC24 264; JUMP6 288; ALU 330; PC12 360; PC8 396; JUMP19 441; PREL31 595; SBREL12 663; RODATA_OFF 643-644. PC22 506-507 only when the target is not in the PLT or has `val & 2` set: NOTHING for an out-of-range PLT target with `val & 2` clear.
5. NOTHING: 282, 305, 422 and 466 leave the instruction as assembled, which for a branch with addend -4 is a branch to itself (read from the code, see Open).
6. NOTHING: `default` (701-703) only logs.
7. 611 keeps the value for SHN_ABS with a dynamic index; NOTHING for `esym_index == 0` (618: absolute or weak undefined symbol).
8. 320, 358, 394 align; 260, 286, 438, 491 use P.
9. 532-538.

**Tried.**  For each NOTHING without a report: what was run and did not break it.

- 1, GOT32/GOT_PREL/SBREL12 addend: not attacked with an addend; `out/pic.c` (-fPIC, statics, tables, weak address) same, but lines 650-679 did not run under it.
- 4, PLT target out of range: not run (needs more than 16 MB between a call and the PLT).
- 5: `out/wbl.c`, `out/wbls.c` (-static), `out/wbw.c`, `out/whid.c` (hidden) are o0 (fault). In the linked images I disassembled (`out/w.s`, `q.s`, `h.s`, plain, hidden and -static) the branch goes to a PLT stub, so this is the known weak-PLT report's redirect and lines 282-466 were not reached. GNU ld writes `nop.w` for `bl`/`b.w`.
- 6: not run; no tcc asm input found or tried that emits an unhandled type, and the judge cannot link GNU objects.
- 7: not run; the judge builds no shared output.
- Literal, ADR and branch addends (conditions 1, 8): `out/addend.c`, `out/adrfn.c`, `out/neg.c` (negative offsets across sections), `out/brx.c` (cbz at 126, backward b.w/bne.w to a Thumb function) all same.
- `out/wbcc.c` (`beq` to a weak undefined, -static): tcc link error "conditional branch target out of range"; GNU ld also refuses `beq.w` to an undefined weak at this text address, so not filed. Why it differs from the small `q.s` link (which succeeds) was not found.

**Open.**

- When the weak-PLT report is fixed by skipping the PLT, the early returns at 282/422/466 will be reached and `bl`/`b.w` to a weak symbol must be rewritten to `nop.w`, or the failure becomes a hang (condition 5).
- Barely or never run: ARM-state branches 244-276 (no ARM state on the target), MOVW/MOVT 541-588 (tcc asm rejects `:lower16:`; only foreign objects), PREL31, ABS32 DYN path, GOT*, RODATA_OFF, hot veneer (521-523, `hot_text_fill_veneer`), LOCAL_CALL, V4BX.
- (carried over from the 12-08 card) Line 593 `(x * 2) / 2` relies on signed overflow to sign-extend the PREL31
  field; a host compiler may drop it (affects only the range check).
- `out/whid.c` shows a hidden weak undefined also gets a PLT entry, with -static too in the reduced link; this belongs in the weak report (`build_got_entries`), not in this function.

## `code_reloc`

- hash: 52035248ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial: table lookup, 1 for branch-like ARM relocs, 0 for data relocs, -1 for unknown.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/v1.c (static calls, a function pointer, data pointers, libc calls; judge same): 4 of 7 lines; out/v2.c (a called weak undefined function in the default non-static link gets a PLT entry, see docs/bugs/weak-undefined-called-function-gets-plt-address.md; the call is never taken; judge same): 6 of 7 lines, all but the -1 return (53). Added by the verifier.

**Open.**  Classification of R_ARM_PREL31, V4BX, THM_PC12, THM_PC8, THM_ALU_PREL_11_0 as code (1) and MOVT_PREL/MOVW_PREL_NC as data (0) was read, not run.

## `gotplt_entry_type`

- hash: 94c911e23b
- status: draft
- report: weak-undefined-called-function-gets-plt-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial: table lookup mapping an ARM relocation type to NO_GOTPLT_ENTRY, AUTO_GOTPLT_ENTRY, BUILD_GOT_ONLY, ALWAYS_GOTPLT_ENTRY, or -1.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/v1.c (static calls, a function pointer, data pointers, libc calls; judge same) and out/v2.c (a called weak undefined function in the default non-static link gets a PLT entry, see docs/bugs/weak-undefined-called-function-gets-plt-address.md; the call is never taken; judge same): 4 of 11 lines (the NO/AUTO returns); BUILD_GOT_ONLY, ALWAYS and -1 never. Added by the verifier.

**Open.**  AUTO for R_ARM_THM_PC12 and ABS/MOVW/MOVT data relocs is why weak-undefined and literal-load reports arise (the PLT decision is in tccelf_reloc.c, not here).

## `write_thumb_instruction`

- hash: 959ca4c4ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial: writes a 2- or 4-byte Thumb opcode little-endian by halfword (high halfword first), and ignores other sizes.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/v2.c (a called weak undefined function in the default non-static link gets a PLT entry, see docs/bugs/weak-undefined-called-function-gets-plt-address.md; the call is never taken; judge same): 6 of 7 lines (relocate_plt writes the PLT words; every size was 4 or 2, the other-size fall-through 114 never). Added by the verifier. Reading: size 4 writes opcode>>16 at p and opcode at p+2; size 2 writes the low 16 bits.

**Open.**  The caller must have p with room for op.size bytes; not checked here.

## `create_plt_entry`

- hash: cfc48308d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Deciding (layout): reserves a 32-byte PLT0 when the PLT is empty, then a 32-byte entry, stores got_offset at entry+4 and returns the entry's offset; the rest of the entry is filled by relocate_plt.

**Needs.**  1. PLT0 is the first 32 bytes, so the first entry offset is 32.
2. section_ptr_add returns zeroed memory or the entry is fully written later.
3. got_offset is the entry's own GOT slot.
4. Entry size matches what relocate_plt and the PLT symbol size assume (32).

**Checked by.**  1. line 136-140: data_offset is read after PLT0 is added.
2. NOTHING here: relies on relocate_plt (arm-link.c) writing the code words.
3. tccelf_reloc.c: put_got_entry passes the slot offset.
4. NOTHING here: constant 32 repeated at 138 and 144.

**Tried.**  out/v2.c (a called weak undefined function in the default non-static link gets a PLT entry, see docs/bugs/weak-undefined-called-function-gets-plt-address.md; the call is never taken; judge same): 8 of 8 lines, two PLT entries (hook, hook2) after PLT0; output same. Added by the verifier (the judge's link is not -static, so a called weak undefined function reaches the PLT).

**Open.**  Whether relocate_plt reads exactly the 32-byte stride and whether PLT0 is ever left unwritten when no entry follows (it cannot: the PLT0 is only added together with an entry).

## `arm_hot_text_veneer_bytes`

- hash: 78ecc127a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Deciding: counts the veneers arm_add_hot_text_veneers will add (one per symbol and side for THM_PC22/THM_JUMP24 relocs of .text) times HOT_VENEER_SIZE, to size .text once.

**Needs.**  1. Same relocation set as the adder (types PC22/JUMP24, 0 < sym < nb_syms).
2. Same side decision, against the block without veneers.
3. One veneer per (symbol, side), as the adder's veneer_of reset per side.
4. Alignment padding of one byte per veneer is covered by the caller's +8 (tccelf_output.c:1110).
5. Returned size is an upper bound or exact: .text is not grown afterwards.

**Checked by.**  1. line 785 mirrors arm-link.c:827-841 in the adder.
2. line 787 calls the same hot_text_branch_side; hot_text_end is the unmodified block end (adder restores it at 835).
3. line 788-791 seen[] bits.
4. NOTHING here: caller's constant +8 only covers 8 odd-alignment pads, not one per veneer. But HOT_VENEER_SIZE is assumed even so only the first veneer can be misaligned; I did not check the constant.
5. tccelf_output.c: the text_tail is added once.

**Tried.**  Compared the two loops by reading; they agree. out/v1.c (static calls, a function pointer, data pointers, libc calls; judge same), out/v2.c (a called weak undefined function in the default non-static link gets a PLT entry, see docs/bugs/weak-undefined-called-function-gets-plt-address.md; the call is never taken; judge same): only the early return without a hot block ran (6 of 19); the counting loop needs --hot-text, which the judge's link cannot be given.

**Open.**  HOT_VENEER_SIZE is 20 (arm-link.c:721, even); section_reloc fallback in the adder when text_section->reloc is NULL (the counter returns 0 there, the adder does nothing too, as no relocs).

## `arm_hot_text_fill_got`

- hash: 40b0ecc333
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Deciding: when a hot block exists, writes the .text base (+1, Thumb) and the block start as raw offsets into the two reserved GOT slots.

**Needs.**  1. The GOT section exists and is materialized.
2. Slot indices HOT_GOT_SLOT_* * PTR_SIZE * 2 are the reserved slots with the layout of the other entries.
3. sh_addr of .text is final when called (before relocate_sections).
4. hot_text_start is an offset within .text.

**Checked by.**  1. line 889 section_materialize; NOTHING checks that s1->got is non-NULL, the caller (tccelf_output.c:1587) is in the path where the GOT is built when hot text is used.
2. NOTHING here.
3. caller order, tccelf_output.c:1587 before 1589.
4. NOTHING here.

**Tried.**  out/v1.c (static calls, a function pointer, data pointers, libc calls; judge same), out/v2.c (a called weak undefined function in the default non-static link gets a PLT entry, see docs/bugs/weak-undefined-called-function-gets-plt-address.md; the call is never taken; judge same): only the early return without a hot block ran (3 of 6); the GOT writes need --hot-text.

**Open.**  Whether s1->got can be NULL with hot text on and no other GOT use.

## `relocate_plt`

- hash: a862f6e382
- status: draft
- report: weak-undefined-called-function-gets-plt-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Once final section addresses are known, fills each 32-byte PLT entry (ldr ip literal, add pc/r9, load r9 and target from the GOT, cmp/bne/bx) with the PC-relative GOT offset, and points every GOT slot named by plt->reloc at PLT0.

**Needs.**
1. s1->plt exists and the entries are 32 bytes, PLT0 first (create_plt_entry layout).
2. The literal at p+28 is reached by `ldr ip,[pc,#24]` at p: p must be 4-aligned in the final image.
3. The offset stored equals got_off + got_addr - entry_addr - 8 (PC of the add at p+4), only in the non-separation mode.
4. The mode tests agree: line 179 tests `!= 1`, 193 tests truthy; the two must be the same set of values (0/1 only).
5. Each instruction written fits its slot (ldr.w ip 4 bytes, add 2, ldr.w r9 4, ldr.w ip 4, cmp.w 4, b.ne 2, bx 2) and the bytes p+20..21 are a harmless nop.
6. The slot p+4 is read before it is overwritten (the stored GOT offset).
7. GOT slot value for a lazy entry must be a Thumb address (bit 0 set) if anything ever branches to it.
8. rel->r_offset is an offset into got->data, not an absolute address.
9. The p+28 literal is a 32-bit value; --hot-text (arm-link.c:926) relies on it being the GOT offset in separation mode.

**Checked by.**
1. arm-link.c:154 (null plt); PLT0 skipped by `p += 32` (162).
2. NOTHING (plt section alignment set elsewhere, not read).
3. arm-link.c:183.
4. NOTHING (only 0 and 1 are assigned in libtcc.c:2711/2736/5053/5155).
5. arm-link.c:191-214 (sizes by construction of the encoders; not run).
6. arm-link.c:178 before 186/191.
7. NOTHING (226 writes plt->sh_addr, no +1; PLT0 is all zeros anyway, so nothing can resume through it).
8. NOTHING (tccelf_layout.c:1122 treats relocplt specially; not read).
9. arm-link.c:926 reads it back.

**Tried.**
- 2: not run, no program reaches a PLT.
- 4: only grep of assignments.
- 7, 8: a weak-undefined call (out/b.c) is the only program that creates a PLT; it is the known bug, tcc -O0 crashes (o0). A weak-undefined address-only test (out/c.c) and a plain strlen/printf program (out/a.c) never create one: 3 of 29 lines ran (the early return).

**Open.**  Weak: the code hardly ran. Lines 157-229 were never shown running by the judge (static link, no shared library, so create_plt_entry is never called except for the known weak bug). The encodings of th_ldr_imm/th_cmp_imm/th_b_t1 as used here (size, PC-literal form) were read, not executed; the dynamic-linker/resolver path (PLT0 is zeros) not reviewed.

## `arm_add_range_veneers`

- hash: 444fabc758
- status: draft
- report: range-veneer-drops-branch-addend.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For each executable alloc section, retargets every THM_PC22/JUMP24 call whose callee sits in a linker-script memory region more than 8 MB away to a per-(section, callee) veneer `ldr.w pc,[pc,#0]` + ABS32 literal appended to the caller's section.

**Needs.**
1. A relocation is rewritten only if the veneer reaches the same target: the branch addend is zero.
2. Only a branch that cannot reach is veneered: the region origin distance stands in for the real address distance.
3. The veneer literal holds the callee address with the Thumb bit (callee is a function symbol).
4. The veneer is word-aligned and its literal is in the same section within PC reach.
5. The veneer is in the caller's section and so in the caller's memory region.
6. Indexes stay valid when the symtab or relocation section grows (re-fetched by index).
7. One veneer per (section, callee); names are unique across sections.
8. Undefined, reserved or out-of-range symbol and section indexes are skipped.

**Checked by.**
1. NOTHING (veneer-drops-branch-addend.md)
2. 1015-1016 (origin difference only; the real distance is not known before layout)
3. 1030 (value off|1) and R_ARM_ABS32 at 1028 (the relocation of the callee symbol, not this function)
4. 1023, 1026 (ldr.w pc,[pc,#0] reads the word at the aligned PC+4 = off+4 when off is word-aligned)
5. 1023-1025 (section_ptr_add on s)
6. 997-1000, 1006, 1032
7. 1018, 1029 (n_veneers is function-wide)
8. 985-989, 1007, 1010

**Tried.**
1. out/b1.c: `bl target+2` from a RAM section to a flash symbol: crashes (o0); out/b2.c without the addend works (same, after its wrong `// expect: 14` for the first line was corrected to 16); out/b3.c (verifier) `bl target+2` within flash: same. New bug.
2. out/a1.c: calls, a static callee, tail calls (B.W), RAM-to-RAM calls and several callers: same (41 of 45 lines ran).
3. Not run: regions of different origin within 8 MB (needs a custom linker script; one try of -T under the judge failed for the missing harness symbols).

**Open.**  Condition 2 on a region larger than 16 MB, or two regions closer than 8 MB that each hold sections far apart, is not tried. Lines 992, 1008, 1011, 1017 never ran. Only one linker script (the harness one) was available.

## `arm_add_hot_text_veneers`

- hash: 11aaf738f3
- status: draft
- report: range-veneer-drops-branch-addend.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  When linking with `--hot-text`, redirects cross-boundary Thumb `BL`/`B.W` relocations in `.text` through 20-byte IP-relative veneers placed on the caller's side and rejects non-branch PC-relative relocations that cross the hot-block boundary.

**Needs.**
1. No-op when `--hot-text` produced no hot block (`!s1->hot_text_end`), and pre-allocated `.text` space covers all emitted veneers and 2-byte alignment padding.
2. Cross-boundary classification (`hot_text_branch_side` / `hot_text_in_block`) uses the un-veneered hot block end (`block_end`) even after `side == 1` veneers extend `s1->hot_text_end`.
3. Every `sym_index` read from `.rel.text` is within initial `1 .. nb_syms - 1`, and pointers into `sr->data` and `symtab_section->data` remain valid across `put_veneer_reloc` and `set_elf_sym`.
4. Non-branch PC-relative relocations (`hot_text_pc_relative`) crossing between the hot block and outside are diagnosed with `tcc_error_noabort`.
5. Redirected `R_ARM_THM_PC22` / `R_ARM_THM_JUMP24` branches have plain PC-bias addend (`-4`, no `sym + N` offset) so jumping to the veneer lands at offset 0 of the veneer.
6. A global veneer symbol name `__tcc_hot_veneer_%d` does not collide with an existing non-undefined global symbol.
7. Caller sites preserve `R9` (GOT base) and allow `IP` (`R12`) clobbering per AAPCS.

**Checked by.**
1. `arm-link.c:829` (`if (!s1->hot_text_end) return;`) and `tccelf_output.c:1110` (`arm_hot_text_veneer_bytes(s1) + 8`).
2. `arm-link.c:827,850,858,862,880-881` (saves `block_end`, temporarily restores `s1->hot_text_end = block_end` during classification, advances `s1->hot_text_end` after `side == 1`).
3. `arm-link.c:843,846,876` and `put_veneer_reloc` (`arm-link.c:805-820`, writes veneer relocs into separate `.rel.text.veneers` section so `sr` does not grow; `symtab` and `rel` reloaded after `set_elf_sym`).
4. `arm-link.c:851-860` (`hot_text_pc_relative(type)`).
5. NOTHING (retargets `rel->r_info = ELFW(R_INFO)(veneer_of[sym_index], type)` at line 878 leaving the instruction's implicit addend intact; same gap as `range-veneer-drops-branch-addend.md` line 61).
6. NOTHING (`set_elf_sym` at lines 874-875 with `STV_HIDDEN` ignores a duplicate if `__tcc_hot_veneer_%d` already exists; `__tcc_*` is reserved namespace).
7. `tccelf_output.c:922-923` (`--hot-text` enabled only when `s1->text_and_data_separation` is set, reserving `R9` as GOT base).

**Tried.**  All 18 judged programs in `out/` ran lines 823-830 (early return when `!s1->hot_text_end`), because `judge` builds single-file bare-metal ELFs with `-fno-pic -mno-sb-relative-got` (and its flag whitelist rejects `-mpic-data-is-text-relative` and `--hot-text=FILE`).

**Open.**  Lines 831-884 (veneer emission, `R_ARM_YASOS_HOT_VENEER` relocation, `hot_text_pc_relative` cross-boundary check, `=name` flash-copy exemption, and YAFF/GOT slot runtime execution) are unexercised under `judge` and require YasOS `-mpic-data-is-text-relative -ffunction-sections -Wl,--hot-text=FILE` plus the YasOS loader.
