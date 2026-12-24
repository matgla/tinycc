# lib/arm_mem.S

## `__tcc_memset`

- hash: f81bbc0a8a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Converts ISO order (dest, c, n) to EABI order (dest, n, c) with r3 as temp and tail-jumps to `__aeabi_memset`, which returns dest.

**Needs.**
1. After the swap r1 = n, r2 = c, r0 = dest untouched.
2. The callee returns dest in r0 (ISO memset contract).

**Checked by.**
1. lines 274-276 (r3<-r1, r1<-r2, r2<-r3).
2. line 333 `mov r0, ip` in `__aeabi_memset`.

**Tried.**  ms1.c: all sizes 0..79 x offsets 0..3, return value checked; 4 of 4 lines ran, all agree.

**Open.**  nothing.

## `__aeabi_memclr`

- hash: 88695b7935
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets r2 = 0 and falls into `__aeabi_memset` (adjacent labels).

**Needs.**
1. none beyond the types; `__aeabi_memset` must directly follow (it does, lines 288-291).

**Checked by.**
1. layout, line 290-291.

**Tried.**  ms1.c mode 2 (memclr over sizes 0..79, offsets 0..3): all bytes correct.

**Open.**  nothing.

## `__aeabi_memset`

- hash: 9ef88a2781
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Fills n bytes at dest with the low byte of c (EABI order r0, r1 = n, r2 = c) and returns dest in r0 (saved in ip).

**Needs.**
1. r2 is the byte replicated to 32 bits.
2. n < 8: only the 4/2/1 tail runs, from the low bits of n.
3. n >= 8: the head aligns dest to 4 with 4-(dest&3) bytes; n - head >= 5 so r1 does not underflow.
4. The 16-byte loop leaves r1 = rem - 16 (mod 16 the same low bits), so after `subs`/`bhs` r1 in [-16,-1] and bits 3..0 equal the remaining count mod 16.
5. Tail: bit 3 gives 8 bytes (two word stores), then bit 2/1/0 in order; dest is word aligned there.
6. Only r0-r3, ip are clobbered; r4, r5 are saved and restored (push before use, pop on the only path out of .Lset_dst_al).
7. Unsigned n up to 2^32-1 compares unsigned (blo/bhs).
8. For n < 8, a word/halfword store may go to an unaligned address: relies on unaligned access being allowed (ARMv7-M/v8-M default, non-Device memory).

**Checked by.**
1. lines 293-295.
2. lines 296-297, 325-332 (lsls #30: C = bit 2, N = bit 1; lsls #31: N = bit 0).
3. lines 298-305 (n >= 8 guaranteed by line 296).
4. lines 311-316.
5. line 319 (lsls #29: C = bit 3), 320-322.
6. lines 307, 318.
7. unsigned condition codes in 297, 312, 316.
8. NOTHING (hardware property; CCR.UNALIGN_TRP not checked).

**Tried.**  For 8: ms1.c with sizes 0..7 at offsets 0..3 under QEMU (default config, unaligned allowed): correct. All 37 of 37 lines ran; no byte outside the range changed (0x55 guard bytes checked). Not tried: n >= 2^31, or UNALIGN_TRP set.

**Open.**  Condition 8 only (platform property). Known report aeabi-memset-args-swapped-in-const-string-eval.md concerns a caller (const_string_eval), not this code.

## `__aeabi_memcpy`

- hash: e4e1e353fc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Copies n bytes from src (r1) to dest (r0) forwards and returns dest in r0; r4-r7 are saved, only r0-r3, ip and flags are clobbered.

**Needs.**
1. n < 8 goes to the small path; n >= 8 may subtract the alignment count (1..3) without underflow.
2. The alignment prologue gives a word-aligned dest, advances src and r2 by the same count, and keeps r2 unsigned-correct.
3. LDM/STM (r1!, r0!) run only with both pointers word aligned; unaligned src uses single LDR (allowed on v8-M) and dest stays word aligned for STM.
4. The 16-byte loop test (`subs; bhs`) is an unsigned compare and the loop exits with r2 = remaining-16 (mod 2^32), whose low 4 bits equal the remaining count.
5. The tail's `lsls #29` / `lsls #31` put bits 3,2 and 1,0 in C/N exactly as the following conditional LDM/LDR/LDRH/LDRB use them, and the flags survive the IT blocks (loads and stores do not set flags).
6. After the 8- and 4-byte steps the pointers are still halfword/byte aligned as the halfword and byte steps need (or unaligned access is allowed).
7. The small path (n < 8) uses `lsls #30` (C = bit 2, N = bit 1), recomputes flags after the word copy, and `lsls #31` for the byte; zero n copies nothing.
8. Register contract: ip holds the original dest, pop restores r4-r7, no LR use, stack stays 8-byte aligned (push of 16 bytes).
9. Source and dest do not overlap (memcpy contract); callers: thumb_local_libc_helper maps memcpy here, struct assignment emits it.
10. Unaligned LDR/LDRH/STR to dest in the n<8 path and src in the usrc path fault if CCR.UNALIGN_TRP is set or the memory is Device.

**Checked by.**
1. lines 47-48 (cmp #8, blo), line 54 (n>=8 so r2-r3 >= 5).
2. lines 51-59: ands/rsb/subs, byte loop moves r0, r1 and r3 together.
3. lines 61-62 (tst r1,#3 selects usrc), dest aligned by 51-60; usrc stores via stmia at 100 only after dest alignment.
4. lines 63-64, 68-69, 92-93, 101-102 (subs/bhs/blo on unsigned carry).
5. lines 72-85, 104-121: bit positions follow from shift counts 29 and 31, flags are untouched between lsls and the IT blocks.
6. dest/src word aligned at 70 (path 1); 8 and 4 byte steps keep halfword alignment; usrc path uses single LDR/LDRH/LDRB.
7. lines 128-139.
8. lines 46, 49, 86-88, 122-124, 140-141.
9. NOTHING in this function (memcpy contract); arm-thumb-call.c: thumb_inline_aligned_copy_call has `thumb_copy_args_overlap` for the inline path only.
10. NOTHING (the helper assumes unaligned access to Normal memory is allowed; a memcpy into Device/peripheral memory or with UNALIGN_TRP faults).

**Tried.**
- 10: not run; the judge cannot trap a fault under QEMU in a correct program.
- 9: not run (undefined behaviour for memcpy).
- Programs out/a.c (all src/dst offsets 0..3 x n 0..40 with guard bytes) and out/b.c (n 47..200) calling memcpy / __aeabi_memcpy through a pointer: judge said "missed, 0 of 81 lines ran" for both, so they prove nothing. The link apparently binds to another memcpy, or the lines are counted differently; I did not find out why.
- Verifier (Opus): the 0 lines came from the guard: the runtime coverage build is arm-none-eabi-gcc (not __TINYC__), so a.c/b.c called newlib memcpy there. out/a2.c and out/b2.c are the same programs with `#if defined(__TINYC__) || defined(__arm__)`: a2.c same, 81 of 81 lines ran (all offsets 0..3 x n 0..40, small and both aligned/unaligned src paths); b2.c same, 67 of 81 (n 47..200).

**Open.**  Conditions 9 and 10 (overlap, Device memory / UNALIGN_TRP) are not testable here. The memmove part of the file (line 145 on) not reviewed.

## `__aeabi_memmove`

- hash: 7b114a8e8a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  ARM EABI memory move (`__aeabi_memmove`, `__aeabi_memmove4`, `__aeabi_memmove8`, deciding) that copies `n` (`r2`) bytes from `src` (`r1`) to `dest` (`r0`) safely across overlapping ranges and returns `dest` in `r0`.

**Needs.**
1. Return value in `r0` is always original `dest`, including when `n == 0` or `dest == src`.
2. `n == 0` copies zero bytes without touching memory; `dest == src` preserves memory without redundant copying.
3. Backward top-down copy is taken iff `0 < (uintptr_t)(dest - src) < n`; forward copy (`.Lcpy`) handles `dest < src` (including overlap) and disjoint ranges.
4. Forward path peels at most 3 alignment bytes only when `n >= 8` and loads each piece before storing so `dest < src` overlaps do not clobber unread `src`.
5. Backward path for `n < 8` (`.Lmov_small`) loads before storing top-down and refreshes flags after clobbering `r3`; for `n >= 8`, aligns `dest + n` down by `(dest + n) & 3` (leaving `n >= 5`), then either uses aligned `ldmdb`/`stmdb` 16-byte loop + `.Lmov_tail` (8/4/2/1) or unaligned-source `ldr`s + `stmdb` (`.Lmov_usrc`) with flags refreshed before `.Lmov_u4` bit-2 test.
6. Callee-saved `{r4, r5, r6, r7}` are preserved on every path; `ldm`/`stm`/`ldmdb`/`stmdb` are executed only on 4-byte aligned pointers; unaligned `ldr`/`ldrh`/`str`/`strh` do not trap (`CCR.UNALIGN_TRP == 0`).

**Checked by.**
1. `lib/arm_mem.S:163-164,166,206,241,258-260` (and `.Lcpy` lines 46,87,123,140).
2. `lib/arm_mem.S:160-164` (`bhs .Lcpy` when `n == 0` into `.Lcpy_small`; `beq .Lmov_ret` when `dest == src` and `n > 0`).
3. `lib/arm_mem.S:160-162` (`subs r3, r0, r1; cmp r3, r2; bhs .Lcpy`).
4. `lib/arm_mem.S:47-141` (`cmp r2, #8`, `ldmia`/`ldr` before `stmia`/`str`).
5. `lib/arm_mem.S:169-258` (`.Lmov_small` line 250 `lsls r3, r2, #30` refreshes flags; `.Lmov_al` lines 172-179; `.Lmov_dst_al` line 181 `tst r1, #3`; `.Lmov_usrc` line 229 `lsls r3, r2, #29` refreshes flags after `subs r1, r1, #8`).
6. `lib/arm_mem.S:171,205,240` (`push`/`pop {r4-r7}`), `172-182` (alignment guards before `ldmdb`/`stmdb`). NOTHING in code checks hardware `CCR.UNALIGN_TRP` (target Normal-memory contract).

**Tried.**  `t01_memmove_basic.c`, `t05_memmove_structs.c`, `t09_memmove_const_overlap.c`, `t10_bounds_ubsan.c`, `t11_alloca_ubsan_ssp.c`, `t14_ssp_omit_fp.c`, `t15_omit_fp_alloca.c`, `t16_builtin_side_effect.c`, `t17_nobuiltin.c`, `t18_memmove_edge_sizes.c` — all `same` across all alignments, overlaps, struct copies, `-fsanitize=bounds`, `-fsanitize=undefined`, `-fstack-protector-strong`, and `-fno-builtin`.

**Open.**  Hardware `CCR.UNALIGN_TRP == 0` assumption on Normal memory (not testable via QEMU user/AN505 with TRP=0); no line counts reported for `lib/*.S` by `judge`.
