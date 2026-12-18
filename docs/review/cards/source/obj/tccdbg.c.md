# source/obj/tccdbg.c

## `dwarf_loclist_entry`

- hash: c3792e4dba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends one DW_LLE_start_length entry [lo,hi) with a one- or two-register location, nothing if the range is empty.

**Needs.**  1. hi>lo, lo/hi are section offsets of the current function
  2. the declared length equals the bytes emitted (regpair/reg_op length helpers match their emitters)
  3. reg0 >= 0 (a negative one emits nothing and is length 0)

**Checked by.**  1. line 2357. 2. dwarf_loc_regpair_len / dwarf_loc_reg_op_len mirror the emitters (read side by side: same branches, uleb sizes). 3. callers: reg0 is a non-spilled register (tccdbg.c: tcc_debug_funcend local-variable code, tccdbg.c 3041-3060) or incoming_reg0>=0 (2422).

**Tried.**  p1.c, p3.c (-g, long long params, register pairs): same.

**Open.**  Pair case with piece_size taken from s->size/2 for a 64-bit value in a non-pair type was not examined; debug info is not compared by the judge.

## `dwarf_code_of`

- hash: dd63d027e4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the code offset recorded for IR instruction i, or -1 if there is no map, i is out of range, or codegen left none.

**Needs.**  none beyond the types

**Checked by.**  2378 range check, 2380 sentinel.

**Tried.**  nothing needed

**Open.**  Whether ir_to_code_mapping_size covers next_instruction_index (the caller asks for that index, so a map of exactly that size gives -1 and no list; a lost list, not a wrong one).

## `dwarf_loclist_for`

- hash: a53dcc4606
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds a .debug_loclists list for a register variable: incoming register over the prologue (parameters) and the allocated register over the live interval's code range; returns 1+offset or 0.

**Needs.**  1. interval start/end map to code addresses inside the function
  2. body_lo is clamped to the end of the prologue
  3. the loclists header is written once and its length patched in tcc_debug_end
  4. reg1 flagged spilled is already turned into PREG_NONE by the caller
  5. an empty range yields no list so the caller keeps a plain location

**Checked by.**  1. 2399-2404 (-1 gives 0). 2. 2405. 3. 2411 (header written once; length patch is in tcc_debug_end, not looked at). 4. caller 3047-3060. 5. 2409.

**Tried.**  p1.c, p3.c with -g: same (lines 2398, 2404-2410 never ran, the empty-range and parameter-only paths).

**Open.**  Live range holes: one [start,end] interval is assumed to hold the value throughout; a value in a register with a hole or a register reused inside the interval would be listed wrongly. Debug info only; the judge cannot see it.

## `cfi_on`

- hash: e442de2fc9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when CFI generation is enabled and a function's CFI state is active.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing needed

**Open.**  nothing

## `cfi_byte`

- hash: fc069fec96
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends one byte to the growable CFI op buffer.

**Needs.**  1. cfi.ops has room after the doubling

**Checked by.**  3232-3237: grows when len==cap, doubled from 64.

**Tried.**  nothing needed

**Open.**  nothing

## `cfi_uleb`

- hash: a16339bb90
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends v as ULEB128 to the CFI op buffer.

**Needs.**  1. v unsigned (callers pass cfa_off and sp_cfa-offsets, never negative)

**Checked by.**  cfi_uleb loops on the unsigned value; callers keep sp_cfa >= 0 by construction.

**Tried.**  nothing needed

**Open.**  A negative cfa_off passed as unsigned long would emit 10 bytes of garbage; not seen reachable.

## `cfi_advance`

- hash: 2aa0aa7e40
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits the DW_CFA_advance_loc form for the halfword distance from cfi.pc to ind and moves cfi.pc.

**Needs.**  1. ind >= cfi.pc and ind-cfi.pc even (Thumb halfwords)
  2. the form fits delta (6 bits, 8, 16, 32)

**Checked by.**  1. 3254 drops delta<=0; evenness: Thumb code is halfword aligned (odd delta is truncated, the remainder stays in cfi.pc). 2. the if-chain 3256-3269 selects by range.

**Tried.**  p1.c, p3.c: only the short form ran; the advance_loc1/2/4 branches (3258-3276) were not reached by -g programs here; read them: byte order little-endian, matches.

**Open.**  advance_loc1/2/4 not run.

## `cfi_def_cfa_offset`

- hash: c2eaaf2621
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits DW_CFA_def_cfa_offset with cfi.cfa_off.

**Needs.**  1. cfi.cfa_off is the up-to-date non-negative offset

**Checked by.**  callers set cfi.cfa_off just before (3301, 3314, 3343).

**Tried.**  nothing needed

**Open.**  nothing

## `cfi_callee_saved`

- hash: 90811dde10
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for r4-r11 and LR, the registers the unwinder must restore.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing needed

**Open.**  nothing

## `cfi_pad`

- hash: f94ec99154
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pads the section with DW_CFA_nop up to a multiple of 4 bytes from start.

**Needs.**  1. start is the record start so the length word is included

**Checked by.**  3393: loop on (data_offset-start)&3; start is the length field's offset in both callers.

**Tried.**  nothing needed

**Open.**  nothing

## `cfi_emit_fde`

- hash: 3e38ce3150
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Closes the function's CFI: emits the CIE once per object and then the FDE (length, CIE pointer, address, size, ops, padding).

**Needs.**  1. CFI was active and the function did not move or leave an open state
  2. CIE fields are consistent with the FDE (code alignment 2, data alignment -4, RA r14)
  3. the lengths are patched after padding
  4. size is the function's true length

**Checked by.**  1. 3403-3407. 2. 3416-3420 read against cfi_advance (/2) and cfi_push ((sp_cfa-4k)/4 with -4). 3. 3423, 3439. 4. caller tcc_debug_funcend (3605) passes size.

**Tried.**  p1.c, p3.c with -g: same.

**Open.**  Whether cie_done survives a second input file of the same TCCState; not tried (single file per judge build).

## `tcc_tcov_block_end`

- hash: de14441512
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Closes the open coverage block record by storing its end line in the high bits of the counter word.

**Needs.**  1. tcov_data.offset is an offset (not a pointer) into tcov_section, so a section realloc is harmless
  2. the 36 low bits are kept

**Checked by.**  1. offset arithmetic at 3788. 2. mask 0xfffffffff.

**Tried.**  Coverage links need __store_test_coverage which the judge runtime lacks (p2.c: link error, not a bug of these functions); gen_increment_tcov is a stub on Thumb. out/p4.c (verifier, 2026-12-10: -ftest-coverage, the program defines __store_test_coverage itself): same, 9 of 10 lines ran (not 3783, the coverage-off return).

**Open.**  The .tcov records are not read back by the judge (the stub ignores them).

## `tcc_tcov_check_line`

- hash: b1c2ed01ed
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  On a new source line, ends the current block and starts another unless the line is the next one.

**Needs.**  1. file is non-NULL when called

**Checked by.**  only called from the statement and expression parsers inside a file.

**Tried.**  out/p4.c (verifier, -ftest-coverage): same, 8 of 9 lines ran.

**Open.**  nothing

## `tcc_tcov_start`

- hash: e0232c3b77
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Allocates debug state, zeroes tcov_data and creates the .tcov section on first use.

**Needs.**  1. runs after dState can be allocated

**Checked by.**  3817-3818 allocate if missing.

**Tried.**  out/p4.c (verifier, -ftest-coverage): same, 9 of 9 lines ran.

**Open.**  nothing

## `tcc_tcov_end`

- hash: 0d0c68973a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  NUL-terminates the last function and file name strings at the end of the section.

**Needs.**  1. tcov_section exists whenever a name was recorded

**Checked by.**  names are recorded only by tcc_tcov_block_begin after tcc_tcov_start created the section.

**Tried.**  out/p4.c (verifier, -ftest-coverage): same, 9 of 9 lines ran.

**Open.**  nothing

## `dwarf_sleb128`

- hash: a24a8236fd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends the signed LEB128 encoding of value to section s.

**Needs.**
1. `>>` on negative long long is arithmetic (implementation-defined, arithmetic on gcc/clang/tcc).
2. dwarf_data1 appends one byte.

**Checked by.**
1. line 991 (host/tcc are arithmetic); 2. dwarf_data1 (not in group).

**Tried.**  Loop ends when remaining value equals the sign fill and bit 6 of the last byte agrees (999): the standard algorithm, correct for LLONG_MIN and -1.

**Open.**  Callers pass only constants (-4, -8) from the CIE writer.

## `dwarf_uleb128_op`

- hash: f19d76568e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends unsigned LEB128 of value to the line program buffer.

**Needs.**  none beyond the types

**Checked by.**  1. dwarf_line_op lines 836-841.

**Tried.**  Terminates on value==0 after at least one byte; correct for 0 and ULLONG_MAX.

**Open.**  Callers pass 1 and 1+PTR_SIZE.

## `dwarf_sleb128_op`

- hash: 04c8d6d827
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends signed LEB128 of value to the line program buffer.

**Needs.**
1. arithmetic right shift.
2. dwarf_line_op appends.

**Checked by.**
1. line 1021; 2. dwarf_line_op.

**Tried.**  Same termination rule as dwarf_sleb128 (1029); correct for negative deltas and large ones. Ran the judge program p1.c (-g, #line jumps backward/forward by 70000, 900000): same, all 9 lines ran.

**Open.**  Only advance_line deltas (int) are passed, never near LLONG_MIN.

## `x86_64_fde`

- hash: c3c5b60a4e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes one FDE for a function at (start,size) with the fixed rbp-frame CFI program, patching the length at the end.

**Needs.**
1. Every function uses push rbp; mov rbp,rsp (1+3 bytes) and ends with leave/ret at size-1.
2. size >= 5 so size-5 is not negative.
3. eh_frame_section CIE already written (eh_start valid).

**Checked by.**
1. NOTHING (design assumption: naked/asm functions and functions with extra epilogues get wrong CFI, only unwinding affected).
2. x86_64_fdes only filters st_size==0; NOTHING for 1..4.
3. tcc_eh_frame_start caller.

**Tried.**  Not run by the judge: x86_64 target is not the judged one here (the ARM tcc). Verification, 2026-12-10: the pack's judge runs armv8m-tcc, where TCC_EH_FRAME is off (tcc.h:5107-5112, TCC_TARGET_ARM_THUMB), so it cannot count this function; p1.c built with the instrumented x86_64-tcc (R.tcc_run_x86, -O0 and -O1) printed the hosts' output, and its counters show this function ran (line 1136: 12 calls).

**Open.**  Whether functions with size<5 (e.g. a naked 1-byte `ret`) produce advance_loc4 of a huge unsigned delta; not run.

## `x86_fde_cmp`

- hash: 7d7e1389c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Orders X86Fde by section index, then address.

**Needs.**  none beyond the types

**Checked by.**  1. lines 1174-1176.

**Tried.**  Total order, returns 0/1 for greater: fine for qsort. Verification, 2026-12-10: the pack's judge runs armv8m-tcc, where TCC_EH_FRAME is off (tcc.h:5107-5112, TCC_TARGET_ARM_THUMB), so it cannot count this function; p1.c built with the instrumented x86_64-tcc (R.tcc_run_x86, -O0 and -O1) printed the hosts' output, and its counters show this function ran (line 1171: 12 calls).

**Open.**  nothing

## `x86_64_fdes`

- hash: 1f5cb8767b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Collects function symbols with size from the symtab, sorts them, emits one FDE per non-nested function range.

**Needs.**
1. Only executable-section STT_FUNC symbols with size are used.
2. Sorted by (shndx,value) so a nested/alias range follows its container.
3. `v[i]=v[i-1]` keeps the running container for subsequent comparisons.
4. value+size does not wrap.
5. (int)size fits.

**Checked by.**
1. 1193-1195.
2. 1202 with x86_fde_cmp.
3. 1207.
4. NOTHING (addr_t 64-bit, sym values from the TU).
5. NOTHING (function > 2GB impossible).

**Tried.**  Not run by the judge (x86_64 only, not available in the judged configuration for this card). Verification, 2026-12-10: the pack's judge runs armv8m-tcc, where TCC_EH_FRAME is off (tcc.h:5107-5112, TCC_TARGET_ARM_THUMB), so it cannot count this function; p1.c built with the instrumented x86_64-tcc (R.tcc_run_x86, -O0 and -O1) printed the hosts' output, and its counters show this function ran (line 1185: 2 calls, one per build).

**Open.**  Two functions with equal start but different size: sort order among equals is unspecified, so the surviving FDE may carry the smaller size; not tried (x86_64).

## `tcc_eh_frame_end`

- hash: d513467f8b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits all x86_64 FDEs (on that target) and the zero terminator of .eh_frame.

**Needs.**  none beyond the types

**Checked by.**  1. state.c: caller at line 404.

**Tried.**  Trivial wrapper. Verification, 2026-12-10: the pack's judge runs armv8m-tcc, where TCC_EH_FRAME is off (tcc.h:5107-5112, TCC_TARGET_ARM_THUMB), so it cannot count this function; p1.c built with the instrumented x86_64-tcc (R.tcc_run_x86, -O0 and -O1) printed the hosts' output, and its counters show this function ran (line 1381: 2 calls).

**Open.**  nothing

## `sort_eh_table`

- hash: cd9bd1da73
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  qsort comparator on eh_search_table entries by pc_offset (unsigned).

**Needs.**  none beyond the types

**Checked by.**  1. uint32_t locals, line 1399-1402.

**Tried.**  Correct, no subtraction. Verification, 2026-12-10: the pack's judge runs armv8m-tcc, where TCC_EH_FRAME is off (tcc.h:5107-5112, TCC_TARGET_ARM_THUMB), so it cannot count this function; p1.c built with the instrumented x86_64-tcc (R.tcc_run_x86, -O0 and -O1) printed the hosts' output, and its counters show this function ran (line 1397: 38 calls, from tcc_eh_frame_hdr at link).

**Open.**  nothing

## `put_new_file`

- hash: 6479605b1a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the current source file (the upper one for inline :asm:) and, when a new file was entered, registers it with DWARF or stabs.

**Needs.**
1. `file` non-NULL.
2. For ":asm:" file, f->prev exists (else NULL return handled by callers).

**Checked by.**
1. caller context (always inside a compile).
2. line 1961 `f &&`, and callers check `!f` (2125); the call at 2686 ignores the result.

**Tried.**  Judge ran 8/10 lines (not the :asm: branch 1960, nor stabs branch 1967).

**Open.**  The :asm: branch with f->prev==NULL: new_file stays set and nothing is emitted; not run.

## `dwarf_emit_set_address`

- hash: a1476b540e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits DW_LNE_set_address for sec at offset with a line-data relocation and resets last_pc/cur_section.

**Needs.**
1. Extended opcode length is 1+PTR_SIZE and then exactly PTR_SIZE bytes are written.
2. RELA targets keep the offset in the addend; REL targets store it in the data.
3. For REL, data_addend>>(i*8) with i<PTR_SIZE stays below int width (PTR_SIZE 4).

**Checked by.**
1. line 2026 and loop 2041.
2. 2031-2037.
3. NOTHING for PTR_SIZE 8 REL (no such target).

**Tried.**  p1.c (-g): 14 of 14 lines ran, output same.

**Open.**  nothing

## `dwarf_loc_reg_op_len`

- hash: 08b50accef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Returns the byte length dwarf_emit_reg_op emits for regno.

**Needs.**
1. Must equal the bytes dwarf_emit_reg_op emits for every int regno.

**Checked by.**
1. Both use the same cases: <0 nothing, 0..31 one byte, else 1+uleb size (checked by reading).

**Tried.**  p1.c: 4 of 6 lines (not negative-strict nor regx).

**Open.**  Callers: empty location for negative reg0 (length 0) is an empty DWARF expression, not a bug here.

## `dwarf_emit_reg_op`

- hash: f6d35326e2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Emits DW_OP_regN or DW_OP_regx N, nothing for a negative register.

**Needs.**
1. Matches dwarf_loc_reg_op_len.

**Checked by.**
1. Same branch structure; regx case: 1 + uleb.

**Tried.**  Read only; regx not reached (ARM regs < 32 here).

**Open.**  Whether a VFP register >= 32 is ever mapped to regx: not looked at.

## `dwarf_reg_piece_size_for_sym`

- hash: 4db5d73640
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Half of the symbol's size, or a pointer-size default when that is not positive.

**Needs.**  none beyond the types

**Checked by.**  1. NOTHING: size 1..1 gives 4, size odd (e.g. 3) loses a byte; callers only use it for reg pairs.

**Tried.**  p1.c with long long: 6 of 7 lines (default branch not run).

**Open.**  A non-8-byte value in a pair; not found how to construct.

## `dwarf_loc_regpair_len`

- hash: c6b2982e32
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns bytes of the two-register piece expression.

**Needs.**
1. Equals what dwarf_emit_regpair_expr emits.

**Checked by.**
1. Sum of reg_op_len + 1 + uleb(piece) per half, same as emitter 2345-2350.

**Tried.**  Matches by reading; ran 3/3 lines.

**Open.**  nothing

## `dwarf_emit_regpair_expr`

- hash: 498b9610aa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits reg0 piece(n) reg1 piece(n) expression.

**Needs.**
1. Matches dwarf_loc_regpair_len; piece_size > 0.

**Checked by.**
1. Lines 2345-2350 mirror the length; piece_size >0 from dwarf_reg_piece_size_for_sym.

**Tried.**  Ran 8/8 lines under p1.c.

**Open.**  nothing

## `put_stabs`

- hash: 9790f5d54d
- status: draft
- report: pragma-option-g-crashes-in-tcc-debug-end.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Empty stub: stabs output was removed; ignores all arguments.

**Needs.**  none beyond the types

**Checked by.**  none (trivial).

**Tried.**  no program ran it: every call is in a stabs branch (`s1->dwarf == 0` with do_debug set), and -g, the only option the judge allows that sets do_debug, sets s1->dwarf to 5 (libtcc.c:4779-4780); only `-gdwarf-0`-like spellings would leave it 0 (inference), which the judge refuses.

**Open.**  unreachable: every call (tccdbg.c:1681-1684, 1949, 1967, 1990, 2002, 2185-2190, 2259, 2286-2288, 3146-3154, 3490) sits in a `s1->dwarf == 0` branch under do_debug; tcc_debug_new (tccdbg.c:712-713, called from tccelf.c:64-67 whenever do_debug is set) forces dwarf to DEFAULT_DWARF_VERSION, so a command-line -g (the only -g form the judge's `// flags:` takes, FLAG_OK) never leaves it 0. The one other route, `#pragma comment(option, "-gdwarf-0")` (tccpp.c:5046 -> libtcc.c:4783 sets dwarf = 0 after tcc_debug_new was skipped), segfaults tcc at every level (rework program jobs/rw11-dbg/s1.c, rc 139 at -O0/-O1/-O2; the same with "-g", "-g1", "-gdwarf"): open bug pragma-option-g-crashes-in-tcc-debug-end.md, so no judged build completes; its likely fix (create the state lazily via tcc_debug_new) would force dwarf != 0 again.

## `put_stabs_r`

- hash: 5c7fe3a71b
- status: draft
- report: pragma-option-g-crashes-in-tcc-debug-end.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Empty stub, ignores all arguments.

**Needs.**  none beyond the types

**Checked by.**  none (trivial).

**Tried.**  no program ran it: every call is in a stabs branch (`s1->dwarf == 0` with do_debug set), and -g, the only option the judge allows that sets do_debug, sets s1->dwarf to 5 (libtcc.c:4779-4780); only `-gdwarf-0`-like spellings would leave it 0 (inference), which the judge refuses.

**Open.**  unreachable: every call (tccdbg.c:1681-1684, 1949, 1967, 1990, 2002, 2185-2190, 2259, 2286-2288, 3146-3154, 3490) sits in a `s1->dwarf == 0` branch under do_debug; tcc_debug_new (tccdbg.c:712-713, called from tccelf.c:64-67 whenever do_debug is set) forces dwarf to DEFAULT_DWARF_VERSION, so a command-line -g (the only -g form the judge's `// flags:` takes, FLAG_OK) never leaves it 0. The one other route, `#pragma comment(option, "-gdwarf-0")` (tccpp.c:5046 -> libtcc.c:4783 sets dwarf = 0 after tcc_debug_new was skipped), segfaults tcc at every level (rework program jobs/rw11-dbg/s1.c, rc 139 at -O0/-O1/-O2; the same with "-g", "-g1", "-gdwarf"): open bug pragma-option-g-crashes-in-tcc-debug-end.md, so no judged build completes; its likely fix (create the state lazily via tcc_debug_new) would force dwarf != 0 again.

## `put_stabn`

- hash: 489bbab6c4
- status: draft
- report: pragma-option-g-crashes-in-tcc-debug-end.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Empty stub, ignores all arguments.

**Needs.**  none beyond the types

**Checked by.**  none (trivial).

**Tried.**  no program ran it: every call is in a stabs branch (`s1->dwarf == 0` with do_debug set), and -g, the only option the judge allows that sets do_debug, sets s1->dwarf to 5 (libtcc.c:4779-4780); only `-gdwarf-0`-like spellings would leave it 0 (inference), which the judge refuses.

**Open.**  unreachable: every call (tccdbg.c:1681-1684, 1949, 1967, 1990, 2002, 2185-2190, 2259, 2286-2288, 3146-3154, 3490) sits in a `s1->dwarf == 0` branch under do_debug; tcc_debug_new (tccdbg.c:712-713, called from tccelf.c:64-67 whenever do_debug is set) forces dwarf to DEFAULT_DWARF_VERSION, so a command-line -g (the only -g form the judge's `// flags:` takes, FLAG_OK) never leaves it 0. The one other route, `#pragma comment(option, "-gdwarf-0")` (tccpp.c:5046 -> libtcc.c:4783 sets dwarf = 0 after tcc_debug_new was skipped), segfaults tcc at every level (rework program jobs/rw11-dbg/s1.c, rc 139 at -O0/-O1/-O2; the same with "-g", "-g1", "-gdwarf"): open bug pragma-option-g-crashes-in-tcc-debug-end.md, so no judged build completes; its likely fix (create the state lazily via tcc_debug_new) would force dwarf != 0 again.

## `dwarf_get_section_sym`

- hash: 852e042814
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Adds a local STT_SECTION symbol for section s to the symtab and returns its index (a new one every call, no dedup).

**Needs.**
1. s->sh_num is set (section already has an ELF index).
2. Duplicates are harmless (only symtab size).

**Checked by.**
1. caller: tcc_debug_* only call it on emitted sections; no check in the function.
2. Harmless by design: the linker accepts duplicate section symbols.

**Tried.**  dbg1.c (-g) ran all lines; no wrong output.

**Open.**  nothing

## `dwarf_reloc`

- hash: 49ceabf068
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Adds a relocation of type rel against symbol sym at the current end of section s, addend 0.

**Needs.**
1. rel is the right type for the target and the field written right after is 4 bytes at s->data_offset.
2. RELA targets want addend 0 (true for the ARM REL32/DW callers).

**Checked by.**
1. callers write the data4 right after (tccdbg.c: tcc_eh_frame_start/ dwarf_strp users).
2. caller-chosen; NOTHING in the function.

**Tried.**  dbg1.c -g exercised the ranges/DW reloc; no difference. x86_64 path is not this target.

**Open.**  nothing

## `dwarf_string`

- hash: 1d398cd776
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends str to debug string section dw and writes a 4-byte reference to it at the end of s with a relocation against sym.

**Needs.**
1. dw is not s (section_ptr_add(dw) must not move s).
2. offset fits 32 bits; PTR_SIZE==4 puts the offset in the data, otherwise in the addend.
3. str is NUL-terminated.

**Checked by.**
1. callers pass distinct sections (dwarf_strp/line_strp).
2. 4-byte target: yes, section sizes are small.
3. callers pass C strings.

**Tried.**  dbg1.c ran all 9 lines; no difference.

**Open.**  nothing

## `dwarf_strp`

- hash: 2db18ad8c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes a .debug_str reference to str into s.

**Needs.**  none beyond the types

**Checked by.**  none (trivial).

**Tried.**  none

**Open.**  nothing

## `dwarf_line_strp`

- hash: 9496fec11f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes a .debug_line_str reference to str into s.

**Needs.**  none beyond the types

**Checked by.**  none (trivial).

**Tried.**  none

**Open.**  nothing

## `dwarf_line_op`

- hash: 050f48d1a6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends one byte to dwarf_line.line_data, growing it by 1024 when full.

**Needs.**
1. line_data/line_size/max_size are consistent (size<=max; data NULL when max 0).
2. tcc_realloc cannot fail silently (it aborts).

**Checked by.**
1. fields zero-initialised by tcc_debug_new (dState is mallocz) and only changed here.
2. libtcc.c: tcc_realloc.

**Tried.**  dbg1.c ran all lines (single growth only).

**Open.**  nothing

## `dwarf_register_text_section`

- hash: 0329642d69
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the section-symbol index for sec, creating and caching it on the first call.

**Needs.**
1. cache arrays are consistent (n<=max, pointer NULL when max 0).
2. sec->sh_num is valid when first registered.
3. cache is reset between compilations (n_dwarf_text_sections).

**Checked by.**
1. lines 860-865 grow by 16 before storing.
2. caller: tcc_debug_funcstart passes cur_text_section.
3. NOTHING in this function; reset not visible in code.md.

**Tried.**  dbg1.c: 11 of 12 lines (hit path 854 not reached, a single section).

**Open.**  reset of the cache between files, and -ffunction-sections with many sections (not run).

## `dwarf_add_line_reloc`

- hash: 84887ab459
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends a (line_data_offset, sym_index, addend) record to dwarf_line_relocs, growing by 16.

**Needs.**
1. array pointer/count/max consistent.
2. line_data_offset is the position the 4/8 address bytes will have (caller takes line_size before writing them).

**Checked by.**
1. lines 879-884 grow before store.
2. caller: dwarf_emit_set_address takes reloc_offset = line_size just before the bytes.

**Tried.**  dbg1.c ran all lines.

**Open.**  nothing

## `dwarf_file`

- hash: c39d7a7fa1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets dwarf_line.cur_file to the file-table number of the current source file, adding it (and its directory) to the tables if absent.

**Needs.**
1. '<command line>' maps to file 1.
2. A file with a directory part is matched by (directory, base name) pair; one without by base name with dir_entry 0.
3. file->filename is restored after the temporary NUL split on every path.
4. File numbers follow DWARF version: dwarf<5 are 1-based, dwarf5 0-based (index_offset), and dir_entry uses the same convention in both the lookup and the store.
5. The scan starts at 1 so entry 0 (the main file) is never matched in the no-slash search and in the directory search.

**Checked by.**
1. line 897.
2. lines 902-932 (no-slash: 905-906, slash: 920-926).
3. lines 927 and 939 restore *undo; the early return at 929 restores at 927; the break path falls to 939.
4. 895, 908, 924, 928, 943, 945 use index_offset consistently.
5. NOTHING: j/i start at 1; a duplicate of the main file is just added as a second entry (harmless: a duplicate file entry, same number semantics).

**Tried.**  dbg1.c, -g with #line to a/b/x.c, x.c, a/b/x.c again, /x.c, a/b/y.c: 29 of 35 lines ran (not 905-912: the no-slash branch was never entered, although `#line 20 "x.c"` names a file without `/`; why it did not arrive there without a slash was not examined), output equal.

**Open.**  -gdwarf-5 vs 4 not selected separately; verifying the emitted table needs readelf, not a judge verdict.

## `dwarf_uleb128_size`

- hash: a22bb23d20
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the number of bytes of the ULEB128 encoding of value.

**Needs.**  none beyond the types

**Checked by.**  none (trivial).

**Tried.**  dbg2.c (opus verification; -g, long long locals in register pairs, so dwarf_loc_regpair_len runs): 6 of 6 lines ran, same.

**Open.**  the do/while form is the same loop as dwarf_uleb128, so they agree for every value.

## `dwarf_sleb128_size`

- hash: d95494dd05
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the number of bytes of the SLEB128 encoding of value.

**Needs.**
1. Loop terminates exactly when dwarf_sleb128 / dwarf_sleb128_op would stop, for all 64-bit values including LLONG_MIN/MAX.
2. >> on negative values is arithmetic (host and target).

**Checked by.**
1. lines 964-973 are the same condition as dwarf_sleb128_op (1018-1032): end=value>>63, last=end&0x40, continue while value!=end or sign bit differs.
2. tcc and its hosts (gcc/clang) use arithmetic shift; NOTHING beyond that.

**Tried.**  dbg1.c ran all 9 lines (small offsets only). By hand: -64 -> 1 byte, 64 -> 2 bytes, LLONG_MIN -> 10, as the _op loop. Callers pass an int, so the range is 32-bit.

**Open.**  nothing

## `dwarf_uleb128`

- hash: e407a5f0fc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends the ULEB128 encoding of value to section s.

**Needs.**
1. same byte count as dwarf_uleb128_size.
2. dwarf_data1 appends one byte.

**Checked by.**
1. identical loop (977-986 vs 949-959).
2. macro on section_ptr_add.

**Tried.**  dbg1.c ran all 6 lines.

**Open.**  nothing

## `tcc_get_dwarf_info`

- hash: 2865fbe6a0
- status: draft
- report: vla-address-of-gives-slot-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Emits DWARF DIEs for the type of Sym `s` (struct/union/enum/base/pointer/array/subroutine chain) into .debug_info and returns the offset of the outermost DIE, patching the forward type references.

**Needs.**
1. Pointer/array chain peeled to the innermost type without losing qualifiers that matter, and VT_DEFSIGN only kept for char.
2. A struct is emitted once; recursion through a self-pointer finds it in the hash (debug_find) and terminates.
3. pos_type is sized for exactly the members that the later two loops visit (same STRUCT_NODEBUG filter).
4. Every forward reference slot (pos_sib, pos_type[], last_pos) is patched with the right offset.
5. Types with no DWARF base entry (void, unknown) return 0 and the pointer chain still links.
6. Bitfield position/size and enum values/signedness are encoded correctly.
7. Array bounds come from ref->c (incomplete/flexible/VLA arrays give c <= 0).
8. Function types: parameter list walked via sym_first, empty list uses the EMPTY abbrev, retval equals the outermost DIE.

**Checked by.**
1. 2689-2696, 2846-2849
2. 2700, 2771 (tcc_debug_find / tcc_debug_remove)
3. 2708-2714 vs 2731-2736 vs 2760-2764: same filter STRUCT_NODEBUG
4. 2756, 2767, 2808, 2859, 2884, 2919, 2951, 2961, 2970
5. 2820, 2852
6. 2744-2748, 2782, 2802-2805
7. NOTHING (2895: c - 1 is written as unsigned LEB for c = 0 / -1; not checked against a DWARF reader)
8. 2915, 2930-2961

**Tried.**
- 7: flexible array member, `int fl[]` in struct, VLA locals, 2-D arrays under -g (a1.c): no crash, output same; the encoded bound itself was not inspected (no readelf under the judge).
- Struct/union/enum/bitfield/anon/self-referential/function-pointer-returning-pointer-to-array/K&R/variadic/empty struct under -g (a1.c, a2.c): same, 203 of 208 lines ran.

**Open.**  Lines 2712, 2735, 2764 (STRUCT_NODEBUG members), 2820 (unknown base type), 2913 never ran. DWARF content was not decoded, only that the build does not crash and the program output matches. Found on the way (not in this function): b1-b4.c (`o0`, `int (*pv)[n] = &vla; (*pv)[i]`, with and without -g) are the open docs/bugs/vla-address-of-gives-slot-address.md (verification 2026-12-11: `sizeof *pv` is right, 16; b4's 32 is 16 + a wrong `(*pv)[1]`).

## `tcc_eh_frame_start`

- hash: 32c7e7efd5
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Emits the DWARF `.eh_frame` CIE (version 1, `"zR"` augmentation, `FDE_ENCODING`) into a new `eh_frame_section` at `s1->eh_start` when `s1->unwind_tables` is enabled.

**Needs.**
1. `s1->unwind_tables` is cleared for non-ELF output formats before creating `.eh_frame`.
2. `eh_frame_section` is created once per `TCCState` and `s1->eh_start` stays the CIE reference base for FDE `CIE Pointer` offsets.
3. The x86_64 CIE header (`"zR"`, length 1, `FDE_ENCODING`), alignment factors (`1`, `-8`), return column (`16`), and initial CFA rule (`rsp+8`, `rip` at `cfa-8`) match `x86_64_fde` and `tcc_eh_frame_hdr`.
4. The CIE record is padded to 4-byte alignment with `DW_CFA_nop` and its length excludes the 4-byte length field.

**Checked by.**
1. `source/obj/tccelf.c:71-72` clears `s->unwind_tables` for non-ELF output; `tcc_eh_frame_start:1037` returns early when `!s1->unwind_tables`.
2. `source/obj/tccelf.c:73` calls `tcc_eh_frame_start` once in `tccelf_new`; `tcc_eh_frame_start:1058` saves `s1->eh_start`.
3. `tcc_eh_frame_start:1061-1086`, matching `source/obj/tccdbg.c:1136-1163` (`x86_64_fde`) and `tcc_eh_frame_hdr:1451-1458`.
4. `tcc_eh_frame_start:1127-1130`.

**Tried.**  `out/eh4_nounwind.c` (`-fno-asynchronous-unwind-tables`) and `out/dyn1.c`..`out/dyn4_empty_data.c` (`24 of 24` lines ran) all judged `same`.

**Open.**  Multi-file `tcc a.c b.c` invocations call `tcc_eh_frame_end` per TU, emitting extra `0` terminators and re-scanning `symtab_section` in `x86_64_fdes` (sibling function).

## `tcc_eh_frame_hdr`

- hash: f27b82c6e4
- status: draft
- report: x86-64-backtrace-segfaults-duplicate-crt-fde.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Builds and sorts the `.eh_frame_hdr` binary-search table from `.eh_frame` FDEs using `DW_EH_PE_sdata4 | DW_EH_PE_datarel` offsets (first to reserve section size before layout, then to fill final relocated addresses).

**Needs.**
1. Non-empty `eh_frame_section` exists; `eh_frame_hdr_section` exists on `final != 0` and has the same entry count as `final == 0`.
2. Every FDE's referenced CIE is validated directly (not assumed compatible from a prior FDE with the same relative `cie_offset`) and `return_address_register` fits in 1 byte.
3. `.eh_frame` contains no duplicate or conflicting FDEs for the same PC range.
4. `sort_eh_table` orders `DW_EH_PE_sdata4 | DW_EH_PE_datarel` `pc_offset` entries by signed 32-bit comparison (or all code lies on the same side of `.eh_frame_hdr`).
5. `eh_frame_section` has been relocated before `tcc_eh_frame_hdr(s1, 1)` runs.

**Checked by.**
1. `tcc_eh_frame_hdr:1412-1417`.
2. `tcc_eh_frame_hdr:1445-1466` caches relative `cie_offset != last_cie_offset` instead of CIE pointer and uses `dwarf_read_1` at `1457`: NOTHING guards distinct CIEs at equal distance or multi-byte return column.
3. NOTHING: `tcc_eh_frame_hdr` indexes duplicate FDEs (`x86_64_fdes` emits bogus `rbp`-frame FDEs for `crt1.o`'s `_start` alongside `crt1.o`'s `DW_CFA_undefined: rip` FDE, crashing `backtrace()` in `out/eh3_bt.c`).
4. `source/obj/tccdbg.c:1397-1403` (`sort_eh_table`) compares `uint32_t` (unsigned): NOTHING enforces signed ordering if code spans both sides of `.eh_frame_hdr` (`source/obj/tccelf_layout.c:468-532` places `SHF_EXECINSTR` before `.eh_frame_hdr`).
5. `source/obj/tccelf_output.c:1589,1611` runs `relocate_sections` before `tcc_eh_frame_hdr(s1, 1)`.

**Tried.**  `out/eh3_bt.c` judged `o0` (SIGSEGV rc=139 at `-O0`/`-O1`/`-O2`/`-Os` and `-no-pie` vs hosts `16`); `out/eh4_nounwind.c` and `out/dyn1.c`..`out/dyn4_empty_data.c` (`42 of 45` lines ran) judged `same`.

**Open.**  Equal-`cie_offset` collision across distinct CIEs and `sort_eh_table` signedness under custom `-T` section ordering were not tested.

## `tcc_tcov_block_begin`

- hash: 1b66c160e3
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Closes any open `.tcov` line block, records the current file name and function name in `.tcov` when either changes, and opens a new line block entry when `ind` or `file->line_num` advances.

**Needs.**
1. `s1->test_coverage == 0` is checked before reading `s1->dState` or `tcov_section` (allocated by `tcc_tcov_start`).
2. `nocode_wanted` suppresses emission outside functions and in dead code (`funcname` non-NULL).
3. When `file->true_filename` changes, preceding function/file lists are NUL-terminated and `tcov_data.last_file_name` indexes the `file->true_filename` suffix for later `strcmp` checks.
4. When `funcname` changes, the preceding block list is NUL-terminated, `funcname\0` is written, `.tcov` is 8-byte aligned, and the 64-bit starting `file->line_num` is written.
5. Distinct basic blocks (on the same line or across a function boundary on the same line) receive distinct block entries and counter increments.
6. The counter symbol `label` passed to `put_extern_sym` and counter emission has a valid token (`sym->v != 0`) and a working backend/runtime increment path.
7. `tcov_data.line << 8` does not overflow signed `int` for large line numbers (`>= 1 << 23`).

**Checked by.**
1. `source/obj/tccdbg.c:3703-3704` (`tcc_tcov_block_end` also checks `s1->test_coverage == 0` at `tccdbg.c:3782`).
2. `source/obj/tccdbg.c:3704`; `source/frontend/gen/core/state.c:210, 228`.
3. `source/obj/tccdbg.c:3707-3735` (relies on `section_realloc` zeroing newly reserved bytes at `3714, 3716` instead of writing `'\0'` explicitly; `getcwd` return value at `3726` is unchecked).
4. `source/obj/tccdbg.c:3737-3751` (relies on `section_realloc` zeroing at `3743, 3748`).
5. NOTHING (`tccdbg.c:3752` tests `ind == tcov_data.ind && tcov_data.line == file->line_num`, and in the IR front end `ind` stays `0`, so two blocks on one line or a new function starting on the previous block's line merge/skip).
6. NOTHING (`tccdbg.c:3756, 3762` passes `label.v == 0`, which `source/frontend/gen/sym/elfsym.c:114` skips; on ARM `source/backend/arch/arm/thumb/arm-thumb-emit.c:2667` `gen_increment_tcov` is an empty stub, and `lib/tcov.c` is not in `lib/Makefile:82` `OBJ-armv8m`).
7. NOTHING (`tccdbg.c:3761` shifts signed `int tcov_data.line << 8`).

**Tried.**  `out/t01_tcov.c` (`// flags: -ftest-coverage` without runtime stub) failed to link (`error`: `undefined symbol '__store_test_coverage'`). With a no-op `__store_test_coverage` stub, `out/t02_tcov_stub.c`, `out/t04_tcov_rich.c` (using `<stdio.h>`'s `_putchar_unlocked` to switch `true_filename`, same-line `if/else`, and `goto` label), `out/t07_tcov_all.c`, and `out/t08_tcov_line.c` (`#line 16777216`) all judged `same`, covering 48 of 48 lines of `tcc_tcov_block_begin`.

**Open.**  `.tcov` runtime counter values cannot be verified through `DIR/judge` because `lib/tcov.c` is not built for ARMv8-M, `gen_increment_tcov` is a stub, and host compilers do not emit `.tcov`.

## `tcc_tcov_reset_ind`

- hash: 024bf4b616
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Resets `tcov_data.ind` to `0` at a label so the next statement starts a new coverage block.

**Needs.**
1. `s1->dState` is non-NULL when called.
2. Resetting `tcov_data.ind` to `0` makes `ind != tcov_data.ind` in `tcc_tcov_block_begin`.

**Checked by.**
1. `source/frontend/gen/stmt/block.c:1562-1563` (`if (debug_modes)` guarantees `tcc_debug_new` or `tcc_tcov_start` allocated `s1->dState`; the function itself does not check `s1->test_coverage == 0`).
2. NOTHING (in the IR front end `ind` is `0`, so `tcov_data.ind = 0` is a no-op).

**Tried.**  `out/t04_tcov_rich.c` and `out/t07_tcov_all.c` (`goto`/label under `-ftest-coverage`): `same`, covering 3 of 3 lines.

**Open.**  Nothing beyond `tcc_tcov_block_begin`.
