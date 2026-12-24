# source/opt/util/const_string_eval.c

## `ir_opt_fold_strcmp_result`

- hash: b5e5b13385
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the byte difference at the first mismatch (or 0 at a common NUL) of two C strings.

**Needs.**
1. both pointers are NUL-terminated strings with known contents
2. the caller accepts the unspecified magnitude of a library strcmp (only the sign is portable)

**Checked by.**
1. str_strcmp.c: strcmp_family_eval, which gets both strings from ir_opt_eval_const_string (NUL-bounded)
2. NOTHING (the loop compares as unsigned char, as C says; magnitude is unspecified in C)

**Tried.**  2: none needed; a program printing the raw value would rely on unspecified behaviour. cmp1-4 and ms2 did not run it: the front end folds strcmp of two literals itself (frontend/gen/builtin/string.c:461), so only operands that become constant later reach ssa_string_fold. Rework: out/rw1.c f1 (strcmp through `const char *` locals holding literals, and through an inlined helper, high-bit bytes 0xff vs 0x01, sign printed): same (6 of 7 lines; 100, the common-NUL return, not reached).

**Open.**  Equal strings (line 100) not run.

## `ir_opt_fold_strncmp_result`

- hash: 845bf88982
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Compares up to n bytes, stopping at a mismatch or a common NUL, returning the byte difference.

**Needs.**
1. n bytes of both strings are readable
2. n == 0 gives 0

**Checked by.**
1. str_strcmp.c: strcmp_family_eval refuses n > strlen(s1)+1 or n > strlen(s2)+1
2. line 110, and the caller's own n == 0 shortcut

**Tried.**  none: both are checked. Rework: out/rw1.c f2 (strncmp of locals holding literals with n = 2 and 3, mismatch 0xf0 vs 0x10, and an inlined strncmp("q","qr",2) that stops at the NUL): same (8 of 9 lines; 111, the n == 0 return, is shadowed by the caller's shortcut).

**Open.**  nothing

## `ir_opt_fold_memcmp_result`

- hash: 3abec6156a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Compares n bytes as unsigned char and returns the first byte difference, or 0.

**Needs.**
1. n bytes of both operands are known
2. bytes beyond the first NUL are only compared when known

**Checked by.**
1. str_strcmp.c: strcmp_family_eval refuses n > strlen+1 of either
2. same refusal: bytes past the first NUL are never read

**Tried.**  none: the window limit covers it. Rework: out/rw1.c f3 (memcmp of locals holding literals, n = 2 and 3 with 0xf0 vs 0x10, and an inlined memcmp("az","ay",3)): same (7 of 7 lines).

**Open.**  nothing

## `ir_opt_fold_memchr_offset`

- hash: 34beaccad0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Index of the first byte equal to c in the first n bytes of s, or -1, written to *out_offset.

**Needs.**
1. out_offset non-NULL
2. n bytes of s are known
3. c compared as unsigned char

**Checked by.**
1. line 143
2. str_memchr.c: memchr_eval refuses n > strlen(s)+1
3. line 148 and the caller's (unsigned char) cast

**Tried.**  none. Rework: out/rw1.c f4 (memchr of a local holding "hello" for 'l', and through an inlined helper: needle 0x16f truncated to 'o', 'z' not found in 6 bytes, NUL found at index 5): same (8 of 9 lines; 144, the NULL out_offset guard, never taken by its only caller).

**Open.**  The caller's SYMREF base requirement not looked at.

## `ir_opt_btype_size`

- hash: 9a36a330ef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte width of a store of the given btype; 0 for a struct, 4 for anything unnamed.

**Needs.**
1. INT32, FLOAT32 and the pointer type are 4 bytes on this target
2. a struct width is unknown, and callers give up on 0
3. FUNC (btype 5) never names a store target

**Checked by.**
1. default branch
2. sb_apply line 345 returns 0 on size <= 0; the sb_range_undisturbed use at 650 maps 0 to width 1
3. NOTHING

**Tried.**  3: not tried; a function-typed lvalue is not stored through. Verifier: out/ms2.c (stack buffers through __aeabi_memset with fill == count, array initialisers, memcpy/strcpy, then strlen/strcmp) ran 6 of 12 lines, same.

**Open.**  fl1.c (float/double union stores after memset) ran only ir_opt_stack_addr_offset; the width cases 8 and 4 were not exercised by a stored float. The width-1 fallback at 650 for a struct lvalue is narrower than the real access: a read-only use there, so not harmful, not checked as a write.

## `ir_opt_stack_addr_offset`

- hash: 6e5ed169be
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Accepts a bare frame address (no vreg, not an lvalue, local) and returns its frame offset.

**Needs.**
1. the operand is the address of a frame slot, not a load from it
2. the offset is in the same space as the tracked buffer's base

**Checked by.**
1. line 179 tag, vreg -1, !is_lval
2. line 179 irop_is_local

**Tried.**  none. Verifier: out/ms2.c (stack buffers through __aeabi_memset with fill == count, array initialisers, memcpy/strcpy, then strlen/strcmp) ran 4 of 5 lines, same.

**Open.**  Ran in ms1.c, fl1.c with the accept path; the reject path (line 180) ran in ms1.

## `ir_opt_is_memcpy_like_name`

- hash: d02fe64a31
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for the memcpy/memmove family names, aeabi included.

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  none. Verifier: out/ms2.c (stack buffers through __aeabi_memset with fill == count, array initialisers, memcpy/strcpy, then strlen/strcmp) ran 2 of 2 lines, same.

**Open.**  memcpy and __aeabi_memcpy* take (dst, src, n) like memcpy, so the single parameter order in sb_apply is right for them. memmove with overlapping dst/src is applied as a plain copy of a constant source, which is fine.

## `ir_opt_is_memset_like_name`

- hash: 4158203e17
- status: draft
- report: aeabi-memset-args-swapped-in-const-string-eval.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for memset and the __aeabi_memset{,4,8} names.

**Needs.**
1. every accepted name takes (dst, fill, n), since sb_apply reads param 1 as the fill and param 2 as the length

**Checked by.**
1. NOTHING: __aeabi_memset* take (dst, n, c)

**Tried.**  Confirmed: out/ms1.c is a hit (O1/O2/Os give 6, want 0). Verifier: out/ms2.c (stack buffers through __aeabi_memset with fill == count, array initialisers, memcpy/strcpy, then strlen/strcmp) ran 2 of 2 lines, same.

**Open.**  __aeabi_memclr* is not in the list, good. memset4/8 not tried separately; same branch.

## `ir_opt_callee_arg_model`

- hash: 0b193b402f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Looks a callee name up in the str_arg_models table; NULL when absent or name is NULL.

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  none. Verifier: out/ms2.c (stack buffers through __aeabi_memset with fill == count, array initialisers, memcpy/strcpy, then strlen/strcmp) ran 5 of 7 lines, same.

**Open.**  The model table's contents (src_dst_disjoint, read_only bits) judged only for the strcpy family: strncpy/strncat have disjoint 0, which is the safe side. Not otherwise audited.

## `ir_opt_callee_arg_is_read_only`

- hash: 2e08de9b8f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the table marks the argument read-only; false for an unknown name or an index outside 0..31.

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  none. Verifier: out/ms2.c (stack buffers through __aeabi_memset with fill == count, array initialisers, memcpy/strcpy, then strlen/strcmp) ran 4 of 5 lines, same.

**Open.**  The answer no is always safe. nothing.

## `ir_opt_block_copy_dest_offset`

- hash: d211b79d2a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Accepts a BLOCK_COPY destination slot (STACKOFF, no vreg, not llocal) and returns its offset.

**Needs.**
1. dest is a frame slot of the function being scanned
2. the offset is in the same space as base_off

**Checked by.**
1. line 258 tag, vreg -1, !llocal
2. NOTHING: unlike ir_opt_stack_addr_offset it does not test irop_is_local

**Tried.**  ms1/fl1/cmp1-3 did not run this function. Verifier: out/ms2.c (stack buffers through __aeabi_memset with fill == count, array initialisers, memcpy/strcpy, then strlen/strcmp) ran 4 of 5 lines, same.

**Open.**  Whether a STACKOFF that is not local (a stack-passed parameter slot) can be a BLOCK_COPY dest at an offset that collides with a tracked buffer's offset was not decided.

## `sb_put`

- hash: 33e0f58d03
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a known byte in the map; when scanning backward it keeps a nearer write already seen.

**Needs.**
1. pos in 0..255
2. backward: the first (nearest) write wins
3. forward: the last write wins

**Checked by.**
1. line 272
2. line 274
3. lines 276-277 overwrite

**Tried.**  none. Verifier: out/ms2.c (stack buffers through __aeabi_memset with fill == count, array initialisers, memcpy/strcpy, then strlen/strcmp) ran 5 of 7 lines, same.

**Open.**  Backward overwriting a SB_POISON slot is refused by line 274 (poison != UNKNOWN), as intended.

## `sb_clobber`

- hash: fb2be3886e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks a byte unknown (forward) or poisoned if still undecided (backward) when something unknown writes it.

**Needs.**
1. pos in range
2. forward: later unknown write hides an earlier known byte
3. backward: a later unknown write must stop an earlier known one from being used

**Checked by.**
1. line 282
2. line 286
3. lines 289-290 set POISON only when UNKNOWN; a KNOWN byte (nearer write) stays

**Tried.**  none. Verifier: out/ms2.c (stack buffers through __aeabi_memset with fill == count, array initialisers, memcpy/strcpy, then strlen/strcmp) ran 5 of 8 lines, same.

**Open.**  Not reached by a judged program (no sb_clobber line ran).

## `sb_note_cover`

- hash: 1763b07a43
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Remembers the copy that covers byte 0, the nearest to the use.

**Needs.**
1. only a copy reaching byte 0 counts
2. nearest write wins: last seen forward, first seen backward

**Checked by.**
1. line 313
2. line 315 for backward; forward overwrites

**Tried.**  none. A later store inside the copied range is caught in ir_opt_eval_stack_const_string by the strlen check against rodata. Verifier: out/ms2.c (stack buffers through __aeabi_memset with fill == count, array initialisers, memcpy/strcpy, then strlen/strcmp) ran 9 of 11 lines, same.

**Open.**  Not reached by a judged program.

## `sb_first_nul`

- hash: 30fed78239
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of the first NUL in the map if every byte before it is known.

**Needs.**
1. every byte up to and including the NUL is SB_KNOWN, none unknown or poisoned
2. a NUL within 256 bytes

**Checked by.**
1. line 461
2. line 459, else returns 0

**Tried.**  none. Verifier: out/ms2.c (stack buffers through __aeabi_memset with fill == count, array initialisers, memcpy/strcpy, then strlen/strcmp) ran 6 of 8 lines, same.

**Open.**  nothing.

## `sb_scan_forward`

- hash: 7aecb0e892
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and the length of the NUL-terminated string a forward scan of the straight-line prologue (up to the first jump/jump target or the use) proves is in the frame buffer at base_off; reports the stop index.

**Needs.**
1. Every instruction before the stop that may write the range is represented (sb_apply gives up otherwise).
2. The scan stops at any entry point, so no hidden entry joins the prologue (jump targets mark blocks).
3. Stores through other pointers, calls, asm after the stop do not change the bytes (caller's job: sb_range_undisturbed).
4. Narrow/wide immediate stores are split bytewise at their own width.

**Checked by.**
1. sb_apply lines 340-341, 431-432, 451-452 (STORE through non-slot, other calls, indexed stores give up).
2. line 490 (is_jump_target / jump ops break).
3. NOTHING in this function; callers ir_opt_eval_stack_strlen 709/713 and ir_opt_eval_stack_const_string 740 call sb_range_undisturbed. That check is unsound for calls returning a pointer into the buffer: see strlen-fold-stack-buf-written-via-strchr-result.md.
4. sb_apply 344-360.

**Tried.**  out/p3.c straight-line stores (same). out/p4.c: hit through condition 3 (found in sb_call_preserves_range, not in the scan).

**Open.**  Float/double immediate stores through a union never reached the scan (p1, p2: arg not a plain stack address); not looked at further.

## `sb_callee_name`

- hash: ca2eefd4f7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Name of the library-helper callee of a call, NULL for indirect or unit-own functions.

**Needs.**  none beyond the types

**Checked by.**  none needed

**Tried.**  nothing

**Open.**  nothing

## `sb_frame_addr_offset`

- hash: df6b0efcf0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Recognises a bare frame address (not lvalue, not llocal) and returns its offset.

**Needs.**  none beyond the types

**Checked by.**  none needed

**Tried.**  nothing

**Open.**  nothing

## `sb_call_preserves_range`

- hash: 04b7d704bb
- status: draft
- report: strlen-fold-stack-buf-written-via-strchr-result.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when a call can not write [base_off, base_off+span) judged only from its frame-address arguments and the callee's arg model.

**Needs.**
1. Every argument that can reach the range is a bare frame address examined here, or a vreg whose producer is checked elsewhere.
2. A read-only argument is not retained or returned as a pointer into the range.
3. Unknown callees get no trust.
4. An address below the range (enclosing object) is read-only or the strcpy-like disjoint case.

**Checked by.**
1. sb_range_undisturbed 643-644 refuses any bare frame address outside call params.
2. NOTHING: strchr, strrchr, memchr, strstr, strpbrk, index, rindex are read-only in str_arg_models but return a pointer into the argument.
3. lines 555-556 and 549 (NULL model gives 0).
4. lines 555-563.

**Tried.**  p4.c: hit (strchr result written in loop, strlen folded). Reported.

**Open.**  Argument index >= 8 (SB_MAX_ARGS) not scanned; frame address passed in the 9th+ argument of a call - not tried.

## `sb_scan_block_backward`

- hash: 6999fca9cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Walks back from the use to the top of its basic block and returns the length of the NUL-terminated string the block's own writes establish.

**Needs.**
1. Every write between the establishing stores and the use is seen (sb_apply gives up on unrepresentable ones).
2. Stores through unrelated pointers/vreg pointers into the buffer do not occur in the block (nothing outside the scan can name the range).
3. The walk stops at the block top; a jump above means it walked out.
4. A nearer unknown write poisons the byte, not leaves a stale earlier one.

**Checked by.**
1. sb_apply (same gives-up lines as the forward scan).
2. NOTHING in this function; the caller does not call sb_range_undisturbed on this path, so a pointer written through a vreg (e.g. result of strchr earlier in the block, or a pointer parameter aliasing the buffer) is not seen. Stores via vreg dst return 0 in sb_apply line 340 (non-STACKOFF dst), which covers it in-block. Address escape before the block is not checked (the comment claims soundness without dominance).
3. lines 684-685, 691-692.
4. sb_clobber 289-290, sb_put 274.

**Tried.**  Only the strchr loop (p4) which was caught on the forward path. Verifier: p5.c `back` (string written inside an if-block, strlen there): 10 of 13 lines, same.

**Open.**  Whether an address escaped in an earlier block (pointer stored in a global, then written in an inner loop body call) can break the backward path: not tried, no program written.

## `ir_opt_eval_stack_strlen`

- hash: b166d37ec9
- status: draft
- report: strlen-fold-stack-buf-written-via-strchr-result.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 with the length of a string held in a frame buffer at the use, using the forward scan plus an undisturbed check, else the block-backward scan.

**Needs.**
1. Forward-scan map valid at the use (undisturbed check).
2. The undisturbed check is complete.
3. The backward fallback is sound without dominance.

**Checked by.**
1. lines 706-714.
2. NOTHING (strchr result escape): reported.
3. lines 717 and sb_scan_block_backward.

**Tried.**  p4.c hit.

**Open.**  nothing

## `ir_opt_eval_stack_const_string`

- hash: 45a49bb837
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a rodata symref and length when the frame buffer is a verbatim copy of a rodata string, for strcpy inlining.

**Needs.**
1. Forward-scan map exact, covering copy reaches byte 0.
2. Buffer undisturbed afterwards.
3. Rodata string is of exactly that length and the copy covered the NUL.

**Checked by.**
1. 736-739.
2. 740, same incomplete helper as above (strchr result): the same missing condition applies on this path, not separately run.
3. 757-761.

**Tried.**  Verifier: p7.c (memcpy of "hey" then strcpy to a local; the same strcpy inside a strchr-writing loop): 10 of 28 lines, same (it gives up before the rodata match, line 739 onward not reached).

**Open.**  The strcpy-source path with a strchr result write in a loop ran (p7.c) but did not reach the fold, so whether the same escape breaks it is still open.

## `resolve_str_builtin_by_tok`

- hash: 1b84f9c884
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a builtin token to a STRBI id, STRBI_UNKNOWN otherwise.

**Needs.**  none beyond the types

**Checked by.**  none needed

**Tried.**  nothing

**Open.**  nothing

## `resolve_str_builtin_id`

- hash: f81ca18f46
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Token mapping then name lookup to a STRBI id.

**Needs.**  none beyond the types

**Checked by.**  none needed

**Tried.**  nothing

**Open.**  nothing

## `ir_opt_eval_const_string_operand`

- hash: ec53c15f7c
- status: draft
- report: eval-const-u64-address-taken-after-use.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Resolves a non-lval operand to a symref `&const_string + K` (through single-def ASSIGN / ADD chains of vregs), returning it as a new pool symref, or 0.

**Needs.**
1. The operand is the address, not the loaded value (not lval).
2. The base symbol is a read-only, defined, NUL-terminated object whose bytes are its final value (not weak/alias-replaceable, not tentative, not writable).
3. The vreg holds one value at use_idx: single def, def dominates use, and nothing else writes it (no address taken, before or after use in a loop).
4. Each ADD operand really is symref + constant (width/sign: addend cast to int32 stays in the object).
5. The chain is not changed by a barrel shift on the defining instruction.
6. The resulting offset stays inside the object (callers rely on it).

**Checked by.**
1. line 33 (and const_eval.c:340 re-test).
2. const_eval.c: ir_opt_get_constant_string_from_symref (tentative, SHF_WRITE, st_size/NUL). Weak definitions overridable at link time: NOTHING (not testable in one TU).
3. lines 46 (only LEA between 0 and use_idx: a LEA after the use in a loop is NOTHING; same gap as the open report), 49, 52 (def before use).
4. ADD: eval_const_u64 at 71/74 (not reviewed here); addend truncation at line 85: NOTHING beyond the callers.
5. line 57.
6. const_eval.c get_constant_string rejects addend <0 or >= st_size; no check here.

**Tried.**
- c1.c, c2.c, d2.c: ASSIGN/ADD chains (`p += 3`, `p + 1`, loop `p += 1`, conditional): same; the ADD case (63-72, 76-89) ran only in c1.c, c2.c and d2.c stop before it (17 lines: through the ASSIGN at 61-62).
- b1.c, d1.c: negative offsets (`p -= 2`), subobject of a const struct, alias to a const array, embedded NUL tables: same (d1 ADD part did not run).
- b2.c, b3.c, b4.c, a1-a4.c: address of the string pointer taken in a loop (setp(&p,..)): missed, 0 lines; p stays a stack variable, so the LEA path is not reached this way.

**Open.**  Operand-swapped ADD (lines 73-75) never ran. A vreg with a real LEA after the use was not built (the address-taken path 46 only reachable with a vreg that is also LEA'd). Weak/alias replacement and the callers' use of the offset were not checked. Weak: the code hardly ran beyond the plain chains.

## `sb_apply`

- hash: cd918478a3
- status: draft
- report: aeabi-memset-args-swapped-in-const-string-eval.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Folds one instruction's constant writes into the byte map of the frame buffer at base_off (store, BLOCK_COPY, memset-like or memcpy-like call), and returns 0 when the instruction may write the buffer in a way the map cannot show.

**Needs.**
1. Every instruction that can write the buffer's bytes is a STORE, BLOCK_COPY, memset/memcpy-like call (all handled) or makes sb_apply return 0, or is caught by sb_range_undisturbed. Any other op (asm output, nested-function call, VLA, atomic, ASSIGN to a slot) that returns 1 here must not write the buffer.
2. A STORE to the frame covers exactly the btype width, at the right offset, with the right bytes (immediate value, float/double/int64 bit patterns).
3. A non-immediate store to the range clobbers its bytes (backward: poisons them).
4. Range clipping: bytes below 0 or at/above SB_TRACK_MAX are dropped without wrong writes (rel + size arithmetic, int overflow).
5. BLOCK_COPY: the blob is exactly the string plus its NUL (size <= strlen+1), destination is a plain frame slot.
6. memset-like: argument order of each name is right (dst, fill, n).
7. memcpy-like: dst is a bare frame address, src a constant string, n <= strlen+1; memmove with overlap does not matter because src is const.
8. Backward mode: the write nearest the use wins (sb_put skip, poison on unknown clobber).
9. The cover (sb_note_cover) names the write nearest the use that reaches byte 0.
10. Calls that return 1 for the caller's prologue are only memset/memcpy-like, so no other call (nested function, setjmp-returns-twice) can run unseen within the map's straight-line range.

**Checked by.**
1. NOTHING in sb_apply: the default `return 1` (454) lets every other op through. Partly covered by sb_range_undisturbed (const_string_eval.c: INLINE_ASM/SETJMP/LONGJMP/IJUMP return 0; direct lvalue writes by STORE/STORE_INDEXED/POSTINC/BLOCK_COPY after writes_end return 0). Not covered there: ASM_OUTPUT, ATOMIC ops, ASSIGN, VLA ops with a slot dest. The walk in sb_scan_block_backward (688) calls sb_apply only.
2. 344 (btype size), 358-360 (imm64 bytes). Float/double immediate bit patterns are NOT checked by anything here; whether irop_get_imm64_ex returns float bits depends on another file.
3. 353-354, 289-290 (sb_clobber).
4. 348 / 390 (return 1 early), sb_put 272, sb_clobber 282. Memset path (425-427) and memcpy (444-446) rely on sb_put's bounds check.
5. 340, 345, 377 (ir_opt_block_copy_dest_offset), 386.
6. NOTHING for the __aeabi_memset* names (412, 415-417 reads param 1 as fill): open report aeabi-memset-args-swapped-in-const-string-eval.md.
7. 437 (ir_opt_stack_addr_offset), 441.
8. 274-275 (sb_put), 289-290 (sb_clobber).
9. 313-319 (sb_note_cover).
10. sb_range_undisturbed 591-596 and 593 `in_prologue`; for calls outside the prologue sb_call_preserves_range only looks at frame-address params, so a nested function (static chain, no frame-address argument) or a callee reaching the buffer through a pointer saved earlier is not seen -- an escape of the address is rejected earlier by 'bare frame address at or below the range' (a LEA of the buffer elsewhere). The static-chain bug class: NOTHING names the chain (SET_CHAIN, INIT_CHAIN_SLOT) here.

**Tried.**
- 1 / 10: out/a2.c, out/g2.c (nested function writes buf[0] in a loop, strlen read each trip): same, folding did not happen or was right.
- 1: out/a3.c asm with "memory" clobber and buffer input in a loop: same (INLINE_ASM stops it).
- 2: out/b1.c, out/c1.c (int, long long, char stores, overwritten by a variable): same. Float/double/int64 casts out/g1.c, unions out/f1.c, out/f2.c: same / missed (union and cast stores did not reach a STORE with a frame lvalue: f1 missed entirely).
- 3: out/c1.c f/g/h/k (variable store over a known byte, short store): same.
- 5: out/d1.c, out/d2.c, out/c2.c f (struct initialiser with embedded NUL, long string copies): same; lines 386-395 never ran in any program.
- 6/7: out/b2.c, out/c3.c (memset, memcpy, memmove on a frame buffer with offsets, overlapped strcpy): same.
- 8: out/e2.c (variable-index stores in the loop): same (but only 25 lines ran).
- 4: out/e1.c strlen(buf+10) with a BLOCK_COPY at offset 0 and at negative rel: missed (the use was not a bare frame address).
- 9: not reached.

**Open.**  The code hardly ran: BLOCK_COPY (367-396) ran only to line 380 in d2.c and never past the size check, so 5 and 9 are unexercised. Lines 341, 346, 349, 369-371 (their return paths), 418, 422-424, 432-442 partly unexercised. Weak: no program with a different-pointer path, no `__aeabi_memset` (known report), no float/double immediate stores that reach sb_apply (union/cast shapes were missed), no ASM_OUTPUT / ATOMIC / VLA writers to a frame buffer, no setjmp path. Assumed sb_range_undisturbed and the callers cover those; not confirmed.

## `sb_range_undisturbed`

- hash: 8c4751740b
- status: draft
- report: strlen-fold-ignores-frame-addr-above-range.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 if the frame range [base_off, base_off+span) cannot change after `writes_end`, and no address of it escapes, so a byte map built earlier is valid at the use.

**Needs.**
1. No store/block copy overwrites the range after writes_end.
2. No pointer to the range (or an enclosing/same object) escapes to a vreg, a callee, or asm.
3. Calls that receive an address in/below the range are read-only or known disjoint.
4. Calls receiving an address above the range cannot reach down into it.
5. Opaque ops (asm, setjmp, ijump) stop the scan.
6. A write whose lvalue starts below the range but extends into it (struct width) is seen.

**Checked by.**
1. 656-659.
2. 643 for bare addresses at/below the end; above the end NOTHING (see 4).
3. 549, 556-563.
4. NOTHING: 544 and 643 assume an address above is another object; same array breaks it (bug).
5. 598-603.
6. NOTHING: width 0 (struct) becomes 1 at 651-652, so a struct dest starting below base_off is missed.

**Tried.**
- 4: out/a1.c, out/a3.c: hit at -O1/-O2/-Os, only switching off both ssa_string_fold and ssa:const_string_fold fixes it (new bug, strlen-fold-ignores-frame-addr-above-range.md).
- 6: out/a2.c, out/a4.c: missed (fold never reached the function), proves nothing.

**Open.**  Condition 6 untested: struct copy into an enclosing struct. Most of the function's lines ran only in the a1/a3 hits.
