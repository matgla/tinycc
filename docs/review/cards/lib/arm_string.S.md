# lib/arm_string.S

## `__tcc_strcmp`

- hash: 5f4be3e720
- status: draft
- report: string-calls-ignores-asm-label.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the difference of the first differing bytes (as unsigned char) of two NUL-terminated strings, 0 if equal; compares a word at a time (two words per turn) when both pointers share alignment.

**Needs.**
1. The result is r2-r3 of unsigned bytes, so its sign is the strcmp order (bytes >= 0x80 compare high).
2. Strings equal up to and including the NUL give 0; a NUL in s1 ends the compare.
3. Same-alignment test: (s1^s2)&3 == 0 means both pointers are word aligned after the byte head loop.
4. The byte head loop stops at the NUL and at a difference before the word loop starts.
5. Word loop: equal words that contain a NUL end it with 0; the NUL test has no false positive or negative.
6. Word loop: differing words (also when a NUL precedes the difference inside the word) are redone byte by byte from the word start.
7. Word loads are aligned, so they never cross into a page the strings do not touch.
8. r4-r6 and lr are saved and restored, the stack stays 8-byte aligned; only r0-r3 (caller-saved) are otherwise clobbered.
9. Misaligned path re-reads byte 0 (not advanced) and compares it again without harm.

**Checked by.**
1. line 168 (sub r0,r2,r3 on ldrb values, zero extended).
2. lines 104-105, 123-124, 162-163 (NUL in r2 ends); 141/150 for the word loop.
3. lines 108-110, 114-118 (r0 aligned after head loop, r1 has the same low bits).
4. lines 121-124.
5. lines 138-141, 147-150: (x-0x01010101)&~x&0x80808080 is nonzero iff some byte of x is 0; r2==r3 so one word is enough.
6. lines 136-137, 146, 154-156, then 160-165 (NUL in s1 gives diff = 0 - r3, which is 0 when s2 has its NUL there too).
7. lines 117-118 (tst r0,#3 before the word loop), 134-135.
8. lines 97, 169, 173 (4 registers, 16 bytes); no other callee-saved register or r12 is used.
9. lines 110, 159-165 (the first bytes were equal and nonzero, so the loop goes on).

**Tried.**  out/a1.c: 18 strings (empty, 1-17 bytes, 0x80/0xff/0x01 differences at several positions) in all 16 pairs of start offsets 0..3, all string pairs: sign hash same as the hosts, 54 of 54 lines ran.
out/a2.c: lengths 0-39, difference or early NUL at every position, 4 offsets, 4 variants, call result by sign: same, 54 of 54 lines ran.
Called as __tcc_strcmp directly, because a plain strcmp in a test is not always redirected, and the runtime coverage builds with arm-gcc (needs `|| defined(__arm__)`, else "missed").

**Open.**  Not run: the compiler-side redirect strcmp -> __tcc_strcmp (open report string-calls-ignores-asm-label.md covers part of it); reads past the end of the string inside an aligned word were not checked under a sanitizer (the hardware cannot fault inside an aligned word). The return value is a difference, not -1/0/1; I compared signs only, so a caller that needs the exact difference was not tested.

## `__tcc_strlen`

- hash: 23ebd8f0dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the number of bytes before the first NUL at r0 (aligns byte-wise to 4, then scans 4 words per iteration with the (w-0x01010101)&~w&0x80808080 test, then locates the NUL byte-wise).

**Needs.**
1. The word loop never reads outside the object or page of the string: every word read is aligned and contains at least one byte at or before the NUL, or follows only words without a NUL.
2. The zero-byte test has no false negatives. A false positive is harmless because the byte scan follows.
3. After a hit, r0 is backed up to the start of the word containing the NUL, and no earlier word held a NUL.
4. The byte scan finds the first NUL; r0 is then one past it, and the final `sub r0,r0,#1` plus `sub r0,r0,r4` gives NUL - start.
5. The head loop's early exit (NUL before alignment) leaves r0 one past the NUL, as the shared exit label requires.
6. Callee-saved r4-r6 and lr are preserved, and the return value is in r0.
7. Flags and register choice are valid for Thumb-2 (no flag-setting side effects relied on in IT blocks, movw/movt pair gives 0x01010101 and 0x80808080).
8. Callers pass a NUL-terminated string. For const-string folding and the loop `func_purity` table, the function must be pure (it only reads).

**Checked by.**
1. lines 192-193 and 206 (word loop begins only when r0&3==0, and ldr post-increments by 4, so reads stay aligned and inside the 4-byte-aligned word holding the string bytes; an aligned word never crosses a page or MPU boundary).
2. lines 207-209 (the test is exact for "some byte is zero"; it can set bits only at or above the first zero byte, so no false negatives).
3. lines 210, 216, 222, 228, 232 (every exit path has just loaded one word and advanced r0 by 4 after it; the sub at 232 undoes exactly that; earlier words passed the test, so they have no NUL).
4. lines 235-237, 240-241 (the post-incrementing ldrb leaves r0 one past the NUL).
5. lines 194-196 (post-increment before the branch to .Lstrlen_done_dec, so r0 is one past the NUL).
6. lines 187, 242 (push/pop of r4-r6 and lr, pop into pc; r1, r2 are caller-saved; the result is left in r0).
7. lines 201-204, 207-209 (read; the routine assembles and gives correct lengths on QEMU in out/a.c).
8. source/opt/flat/loop/func_purity.c:34 lists it as pure; the code only loads, so that holds. Other callers (const_string_calls.c:50, vrp.c:4305, string.c:684) pass one pointer argument. NUL termination is the caller's duty, as with strlen.

**Tried.**
- out/a.c (all 4 alignments, lengths 0-40, filler bytes 0x01/0x80/0x81/0x7f/0xff next to the NUL): judged by the verifier 2026-12-11: `missed` (0 of 39 lines) only because the judge's coverage is gcov of the compiler, which never sees a runtime `.S` routine. The program does run this function: `L()` compiles to `b.w __tcc_strlen` at -O0 and -O1 (objdump of a.o; lib/arm_string.S is the only ARM definition, lib/builtin.c's C one is for other targets), and every level prints `sum=14500`, the expected value (3280 + 11220), with no BAD line. Conditions 1-5 and 7 are therefore exercised on QEMU for every alignment and every NUL position within a word.

**Open.**  The judge cannot report coverage for this routine (see Tried); it ran through out/a.c. Not examined: the other callers' handling of the returned value (const folding in const_string_eval.c and vrp.c's kind-2 strlen reasoning), and whether the unrolled loop's reads across a region end can fault when the string ends exactly at the end of a region (they cannot for aligned words; not run at a region end).

## `__tcc_strcpy`

- hash: f3e05b3025
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Thumb-2 word-at-a-time string copy (`lib/arm_string.S`, deciding) that copies NUL-terminated `src` (`r1`) to `dst` (`r0`) and returns original `dst`.

**Needs.**
1. Return value in `r0` equals original `dst`, and callee-saved `{r4, r5, r6, lr}` are restored on every exit path.
2. 4-byte word loads/stores (`.Lstrcpy_word_loop`) execute only when both `dst` and `src` are 4-byte aligned, so aligned reads past NUL never cross a 4-byte boundary.
3. Alignment pre-loop (`.Lstrcpy_align`) stops immediately if a NUL byte is copied before reaching 4-byte alignment.
4. Bit-hack `(w - 0x01010101) & ~w & 0x80808080` detects every NUL byte in both unrolled words before storing the word, never writing past the NUL terminator.
5. On NUL detection in either unrolled word, `r1` backs up by 4 bytes to the word containing NUL (`r0` not yet advanced) and `.Lstrcpy_byte_loop` copies remaining bytes up to and including NUL.
6. When `(dst ^ src) & 3 != 0`, copies byte-by-byte until and including NUL; `dst` and `src` must not overlap.

**Checked by.**
1. `lib/arm_string.S:30-31,81-82` (`push {r4, r5, r6, lr}`, `mov r6, r0`, `mov r0, r6`, `pop {r4, r5, r6, pc}`).
2. `lib/arm_string.S:34-41` (`eor r2, r0, r1; tst r2, #3; bne .Lstrcpy_byte_loop`; `.Lstrcpy_align` loops until `tst r0, #3` is 0).
3. `lib/arm_string.S:42-46` (`cmp r2, #0; beq .Lstrcpy_done`).
4. `lib/arm_string.S:50-67` (magic constants `0x01010101`/`0x80808080`, `sub`/`bic`/`tst` before `str r2, [r0], #4` for both words).
5. `lib/arm_string.S:71-78` (`sub r1, r1, #4` then `.Lstrcpy_byte_loop`).
6. `lib/arm_string.S:34-36,74-78` handles unequal alignment; NOTHING checks `dst`/`src` overlap (caller C UB contract).

**Tried.**  `t02_strcpy_all.c`, `t06_strcpy_bithack.c`, `t10_bounds_ubsan.c`, `t11_alloca_ubsan_ssp.c`, `t14_ssp_omit_fp.c`, `t16_builtin_side_effect.c`, `t17_nobuiltin.c` — all `same` across all 16 `(src & 3, dst & 3)` pairs, lengths `0..32`, `0x01`/`0x7f`/`0x80`/`0xff` carry/borrow stress words, and NUL in both unrolled words.

**Open.**  No line counts reported for `lib/*.S` by `judge`.
