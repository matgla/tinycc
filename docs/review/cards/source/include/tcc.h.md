# source/include/tcc.h

## `is_long_double`

- hash: a708127729
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a long double, or for a double carrying VT_LONG (the ARM long double).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  out/w2.c (added at verification: _Float16 + long double, compare.c:827) runs it: same.

**Open.**  VT_COMPLEX is ignored in the test; callers (attr_checks.c, compare.c) exclude it or only use it on scalars.

## `tcc_float_to_half_bits`

- hash: 246896271a
- status: draft
- report: half-const-fold-carry-to-inf.md, half-round-carry-to-inf.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rounds a float to the nearest binary16 image (ties to even) for constant folding and literals.

**Needs.**  1. inf/NaN and float subnormals map to inf/NaN/0.
2. e>=31 overflows to inf.
3. Normal case: a rounding carry (kept==0x400) bumps the exponent, inf only at e==30.
4. Subnormal range: shift 14-e, ties to even, carry into 0x400 gives the smallest normal.
5. e<-10 gives signed zero.

**Checked by.**  1. 3268-3271. 2. 3274. 3. NOTHING (3286-3287 returns inf for any e). 4. 3297-3304 (e=0 and e=-10 checked by hand). 5. 3292.

**Tried.**  3: out/h1.c, judged `o0`: constants (_Float16)1.99999f etc. fold to 7c00 instead of 4000 (new bug half-const-fold-carry-to-inf.md; the runtime twin is the open half-round-carry-to-inf.md). out/h3.c (subnormal and tie cases, 27 of 31 lines): same. out/h2.c (the same values through a non-constant float, judged `o0`) is the runtime helper's bug half-round-carry-to-inf.md, not this function.

**Open.**  The e<-10 and inf/NaN lines (3269-3271, 3275, 3293) were not run; read only.

## `tcc_half_bits_to_float`

- hash: d991a117de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Exact float value of a binary16 image.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  out/w2.c (added at verification: f16 literals, (float)(_Float16)2.5f via cast.c:937) ran 7 of 12 lines: same. The subnormal path m*2^-24 is exact by reading, sign applied after.

**Open.**  The subnormal and inf/NaN lines (3320-3323, 3326) were not run.

## `tcc_float_to_bf16_bits`

- hash: 988550b6d6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rounds a float to the nearest bfloat16 image by adding 0x7fff plus the kept bit's parity.

**Needs.**  1. inf/NaN handled before the add.
2. The add's carry overflows correctly into the exponent / inf, and into a subnormal's smallest normal.

**Checked by.**  1. 3354. 2. by construction of the add (3357).

**Tried.**  1: out/b1.c ran 8 of 9 lines: same.

**Open.**  The NaN line 3355 was not run.

## `tcc_double_to_bf16_bits`

- hash: c846ccd5a6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rounds a double to the nearest bfloat16 image, explicitly.

**Needs.**  1. inf/NaN, double subnormal, e>=255 overflow.
2. Normal: carry adds into the exponent field (inf at e==254).
3. Subnormal range: shift 46-e, tie to even; e<-7 is zero.
4. A caller's integer or long double operand is converted exactly to double first.

**Checked by.**  1. 3383-3390. 2. 3404 (+ not |). 3. 3407-3420 (e=0 and e=-7 checked by hand). 4. NOTHING for int64 (cast.c:460 goes via double: double rounding for a 64-bit value just above a bf16 tie).

**Tried.**  2,3: out/b1.c (26 of 30 lines): same. 4: not run; the runtime helper rounds through double too, so both agree, and the host semantics of a long long to __bf16 conversion were not checked.

**Open.**  Double rounding for large 64-bit integers and for long double (when it is wider than double).

## `tcc_bf16_bits_to_float`

- hash: f00f5f7ed6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Float value of a bfloat16 image: the image shifted into the top 16 bits.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  out/w2.c (added at verification: (float)(__bf16) constants, cast.c:964) ran 3 of 3 lines: same.

**Open.**  nothing.

## `bitint_container_bits`

- hash: e92327e907
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Bits of the container (8/16/32/64) of a _BitInt's basic type, 0 for other types.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  out/w1.c ran it.

**Open.**  nothing.

## `bitint_type`

- hash: f61faa2be3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds the type word of an N-bit _BitInt: container by width, DEFSIGN, unsigned flag, marker, N-1 in 6 bits.

**Needs.**  1. 1<=n<=64 (so n-1 fits 6 bits).
2. Signed n>=2 (rejected elsewhere).

**Checked by.**  1. btype.c:284 checks the width; primary.c:152 the literal width. 2. btype.c:925.

**Tried.**  nothing needed.

**Open.**  Callers only.

## `bitint_value`

- hash: b8aa23c188
- status: draft
- report: bitint-container-width-result-not-truncated.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wraps v to N bits (unsigned) or sign-extends from bit N-1 (signed).

**Needs.**  1. t is a bit-precise type (BITINT_WIDTH valid).
2. Width 64 leaves v unchanged.

**Checked by.**  1. callers test IS_BITINT (int.c:32, cast.c:77). 2. BITINT_MASK and the `< 64` test at 3500.

**Tried.**  out/w1.c casts 13 to (unsigned) _BitInt(3): same.

**Open.**  The open report concerns the non-constant path, not this function.

## `bitint_value_bits`

- hash: 9ff1873a15
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Number of significant bits of v.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  out/w1.c: same.

**Open.**  nothing.

## `bitint_literal_width`

- hash: d7e80397ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Smallest _BitInt width holding a wb/uwb literal (signed: one more for the sign bit, min 2).

**Needs.**  1. Unsigned: n>=1. 2. Signed: bits+1, 0 gives 2.

**Checked by.**  1. 3518. 2. 3518.

**Tried.**  out/w1.c: sizeof of 0wb, 127wb, 128wb, 255uwb, 256uwb ... same.

**Open.**  nothing.

## `strbi_is_redirect_target`

- hash: d4ac9ba24d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for the string builtin ids the IR optimizer redirects to __tcc_* helpers.

**Needs.**  1. The set equals the set of ids the optimizer rewrites (a missing id only inlines the function; an extra one blocks inlining, both safe).

**Checked by.**  1. NOTHING in the group; only a performance/semantics trade-off.

**Tried.**  out/w3.c (added at verification: auto-inlined static functions, call.c:2714) ran 4 of 6 lines: same.

**Open.**  The optimizer's redirect list was not compared against this switch.

## `tcc_fit_size`

- hash: dff677933d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rounds a byte size up to 8 below 32 KB, else to a page minus the 16-byte header.

**Needs.**  1. Result >= size. 2. No overflow.

**Checked by.**  1. 3764 and 3765 round up. 2. NOTHING; sizes are far below 2^32 on the target.

**Tried.**  out/h3.c ran it: same.

**Open.**  nothing.

## `tcc_grow_size`

- hash: d85a840446
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Capacity >= need grown by doubling, 1/4, 1/8, then fitted.

**Needs.**  1. Result >= need. 2. Terminates (n>0, increments positive).

**Checked by.**  1. 3771 loop and fit_size are monotone. 2. have?have:16 and the step is >=2.

**Tried.**  executed by every run (5 of 5 lines): same.

**Open.**  need near ULONG_MAX would overflow; callers pass pointer-table sizes.

## `tok_name`

- hash: a7c7eff40f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The token symbol's name, loaded from the spill file if its low bit is set.

**Needs.**  1. ts->str low bit marks spilled, real pointers are even.

**Checked by.**  1. toksym allocation alignment (not checked); tok_name_load at tccpp.c:1059.

**Tried.**  executed by every run: same.

**Open.**  Alignment of strings stored in ts->str was not checked.

## `__builtin_ctz`

- hash: cf88ca4cf1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Count of trailing zero bits of x, 32 for x==0 (self-compile fallback).

**Needs.**
1. x is a 32-bit unsigned (ctz(0) = 32 is a defined extension).

**Checked by.**
1. tcc.h:45-46 handles 0, so the loop terminates; callers (thop_block.c th_push/th_pop) pass a nonzero single-bit mask.

**Tried.**  Not reachable from the judge: defined only under `#ifdef __TINYC__` (tcc.h:39), i.e. when tcc compiles itself; the judge's host-built compiler never has it. No program.

**Open.**  unreachable: compiled out of every judged compiler (tcc.h:39 `#ifdef __TINYC__`; armv8m-tcc soft/hard, x86_64-tcc and the coverage build are gcc-built), only a self-hosted tcc has this body; its callers thop_block.c th_push/th_pop use the gcc builtin under the judge.

## `__builtin_popcount`

- hash: ed8c50afb7
- status: draft
- report: bit-builtin-argument-pending-compare-not-materialised.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Number of set bits of x.

**Needs.**
1. Argument is the plain integer value (not a pending compare).

**Checked by.**
1. Loop over unsigned x ends since >> shifts in zeros. The open report bit-builtin-argument-pending-compare-not-materialised concerns the builtin call path in the frontend, not this body.

**Tried.**  Not reachable from the judge: defined only under `#ifdef __TINYC__` (tcc.h:39), i.e. when tcc compiles itself. No program.

**Open.**  unreachable: compiled out of every judged compiler (tcc.h:39 `#ifdef __TINYC__`; the judged armv8m-tcc soft/hard, x86_64-tcc and the coverage build are gcc-built), only a self-hosted tcc has this body.

## `tcc_getclock_ms`

- hash: 8adf5b33d4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Wall-clock milliseconds as unsigned (wraps), for -bench.

**Needs.**
1. Only differences are used.

**Checked by.**
1. Callers in driver/tcc.c subtract; wrap is harmless.

**Tried.**  out/r1.c (`#pragma comment(option, "-bench")` sets do_bench during the compile, tccpp.c:5046 -> libtcc.c:4771; tcc.c:701 then reads the clock): same, 3/4 lines (not 98, the gettimeofday failure fallback). The `// flags:` filter refuses -bench, the pragma does not.

**Open.**  The gettimeofday failure path (line 98) cannot be forced. With the pragma start_time stays 0 (tcc.c:446, set only for a command-line -bench at 567), so the printed total is the absolute clock: cosmetic, the caller's.

## `tcc_getclock_us`

- hash: 3c3ad6bdb7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Wall-clock microseconds as unsigned (wraps ~71 min), 0 if gettimeofday fails.

**Needs.**
1. Only differences are used.

**Checked by.**
1. regalloc.c / function.c take now - phase_start.

**Tried.**  out/r1.c (`#pragma comment(option, "-bench")`, do_bench set mid-compile; function.c:1140/1309 read it per function): same, 3/4 lines (not 110, the gettimeofday failure return 0).

**Open.**  The gettimeofday failure path (line 110) cannot be forced.

## `sym_first`

- hash: cb459d091c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  First member/parameter of a type Sym, loading a spilled list.

**Needs.**
1. ref non-NULL; spilled list loaded before walking.

**Checked by.**
1. Line 1162 compares ref->next with the sentinel and loads.

**Tried.**  out/g1.c, out/g2.c: same, 2/2 lines.

**Open.**  nothing.

## `func_cache_token`

- hash: 94d7bf02cd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Key for by-token analysis caches; 0 for GNU nested functions.

**Needs.**
1. Nested functions never share a cache key with a same-named function.

**Checked by.**
1. Line 1170 returns 0 when a.nested_func; callers function.c:525,1456 pass it to the purity lookup/cache.

**Tried.**  out/g1.c (plain functions), out/g2.c (nested functions): same, 2/2 lines.

**Open.**  nothing.

## `sym_enum_val`

- hash: de45a9e2dd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reads the 64-bit enumerator value from enum_val_w.

**Needs.**
1. enum_val_w has at least 8 bytes.

**Checked by.**
1. memcpy of sizeof v, no alignment assumption.

**Tried.**  out/g1.c (enumerators -3, INT_MAX, INT_MIN, 1u<<31 in a switch): same, 3/3 lines.

**Open.**  nothing.

## `sym_set_enum_val`

- hash: b0e300f4c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stores a 64-bit enumerator value into enum_val_w.

**Needs.**
1. enum_val_w has at least 8 bytes.

**Checked by.**
1. memcpy of sizeof v.

**Tried.**  out/g1.c: same, 3/3 lines.

**Open.**  nothing.

## `sym_flag_set`

- hash: 9cddee9522
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets a SYMF_* bit in the side table and marks attr_facts.

**Needs.**
1. Flag set before attr_facts is read; sym_facts allocates the entry.

**Checked by.**
1. sym_facts creates it (symtab.c:125-146), line 1309 sets attr_facts.

**Tried.**  out/g1.c (`const int a[static 4]` parameter, declarator.c:693): same, 4/4 lines.

**Open.**  nothing.

## `sym_flag`

- hash: c09877445e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if SYMF_* flag is set for s.

**Needs.**
1. attr_facts only set when an entry exists, else no facts means flag clear.

**Checked by.**
1. Line 1313 short-circuits on attr_facts; sym_facts_get returns an empty default if the slot is missing.

**Tried.**  out/g1.c, out/g2.c: same, 2/2 lines.

**Open.**  nothing.

## `tok_str_access`

- hash: 17f67007dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the token buffer: heap, inline, or reloaded from spill.

**Needs.**
1. allocated_len encodes the state: >0 heap, 0 inline, <0 spilled.

**Checked by.**
1. Lines 1650-1654 test each case; tok_str_unspill (tccpp.c:2618) errors on a missing copy.

**Tried.**  out/g1.c (nested function-like macros), out/g2.c: same, 6/6 lines.

**Open.**  nothing.

## `nested_capture_owned_by`

- hash: 38186ac314
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when capture j of nf names a vreg of the function cur (chain-depth levels up from nf).

**Needs.**
1. depth d is the number of parent_nf steps from nf (1 = direct parent).
2. NULL owner means the outermost parent; cur NULL means outermost.
3. A walk that runs past the outermost parent does not match.

**Checked by.**
1. 1930-1936: loop steps parent_nf d times; line 1932 stops a walk through NULL before dereferencing; depth set at nested.c:980,1009 as parent depth + 1; 2 relies on the outermost's parent_nf being NULL.

**Tried.**  out/g2.c (nested function two levels deep capturing from both parents, sibling nested calls): same, 6/7 lines (not 1933).

**Open.**  nothing.

## `tcc_svalue_const_i64`

- hash: 028b244a7d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: constant SValue of v.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  out/g1.c (inline asm statement, ir/gen/asm.c:95): same, 2/2 lines.

**Open.**  nothing.

## `tcc_ir_svalue_call_id`

- hash: 230506eda9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Wrapper: SValue for call id.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  Not reachable: no caller anywhere in source/ (grep `tcc_ir_svalue_call_id(` finds only its definition, tcc.h:3192). No program.

**Open.**  unreachable: dead code, no caller in source/ (grep `tcc_ir_svalue_call_id(` finds only its definition, tcc.h:3192).

## `tcc_ir_svalue_call_id_argc`

- hash: a6dc2f9a44
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: SValue for call id with argc.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  out/g1.c, out/g2.c: same, 2/2 lines.

**Open.**  nothing.

## `dwarf_read_sleb128`

- hash: 80c0d40b6e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Decodes one signed LEB128 value starting at *ln (at most 10 bytes, never reading at or past `end`), advances *ln past what it consumed, and returns the sign-extended int64.

**Needs.**
1. Reads stay below `end`.
2. At most DWARF_MAX_128 = 10 bytes consumed, and no shift count reaches 64.
3. Sign extension happens only when the last byte has bit 0x40 set and the bits so far are fewer than 64.
4. *ln is advanced by the bytes consumed.

**Checked by.**
1. `dwarf_read_1` macro: `(ln) < (end) ? *(ln)++ : 0`. Past the end it yields 0, which has no 0x80 bit, so the loop ends.
2. Loop bound `i < DWARF_MAX_128`. i is at most 9, so the shift is at most 63. The `(i+1)*7 < 64` test (line 4888) guards the sign-extension shift: i=8 gives shift 63, i=9 gives 70 and is skipped.
3. Lines 4888-4889.
4. Line 4893. `cp` is advanced by the macro.

**Tried.**  Nothing needed. Hand-checked the byte boundaries: i=9 contributes only bit 0 of the byte (the rest is shifted out), which matches the 64-bit width. One theoretical point: `-1LL << n` is a left shift of a negative value, which is UB before C23. It is not a real miscompile on the supported hosts, and the shift is a constant-free runtime value, so no program would show it. The only caller (tccdbg.c:1456) discards the result.

**Open.**  Nothing besides the signed-shift remark above. Not reached on armv8m-tcc: the only caller, tcc_eh_frame_hdr (tccdbg.c:1456), runs on the dynamic-link path (tccelf_output.c:1447); p1-p3 did not reach it. Rework x1 (a plain printf program), judged on x86_64-tcc (`eval --func source/include/tcc.h:dwarf_read_sleb128`, x86 mode by the reach data: the host executable is linked dynamically, so .eh_frame_hdr is built): same at every level, 10 of 10 lines ran. Only well-formed CIEs that tcc wrote itself were decoded (data_alignment_factor -8, one byte); multi-byte and 10-byte values not run.

## `wait_sem`

- hash: ec3adba691
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial. Locks the semaphore, creating it lazily on first use (three per-OS variants: Win32, Apple, POSIX). All are compiled only under CONFIG_TCC_SEMLOCK (default 1, tcc.h:298-299).

**Needs.**  None beyond the types. The lazy `init` check is not thread-safe if two threads make the first call at once. That is the same in every variant and is the design of this lock.

**Checked by.**  Not applicable. The POSIX variant retries sem_wait on EINTR.

**Tried.**  (Verifier) The claim that CONFIG_TCC_SEMLOCK is off was false: it defaults to 1 and every compile runs it (tcc_enter_state, the tcc_malloc wrappers). out/p1.c, p2.c, p3.c: 5 of 5 lines ran, output correct.

**Open.**  Nothing.

## `post_sem`

- hash: 83ba78e5c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial. Releases the lock taken by `wait_sem` (LeaveCriticalSection, dispatch_semaphore_signal or sem_post, one per OS).

**Needs.**  None beyond the types. The caller must have called `wait_sem` before.

**Checked by.**  Not applicable.

**Tried.**  (Verifier) Not unreachable: out/p1.c, p2.c, p3.c ran 3 of 3 lines, output correct.

**Open.**  Nothing.

## `tok_is_ident`

- hash: 6fec96d607
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if token T is the identifier spelled exactly S (LEN bytes), else 0.
**Needs.**
1. T indexes a live table_ident slot (TOK_IDENT <= T < tok_ident, slot non-NULL).
2. S has at least LEN readable bytes (memcmp).
3. A spilled name is reloaded before comparison.
4. Length compared first so a different-length name is not read.
**Checked by.**
1. line 4053 (range and NULL test).
2. callers pass string literals with their strlen (method.c ms_type_name, btype.c).
3. tok_name (4046) loads via tok_name_load when str low bit set.
4. line 4053 ts->len != len.
**Tried.**  Read the callers; every one passes a literal with matching length. No program: the answer 'no' is safe for the callers shown. out/tcch.c (verifier, 2026-12-10: VLA, octal/hex literals, \t\v\f\r, -minline-atomics): same, every line ran.
**Open.**  Callers beyond the shown excerpt were not each checked for LEN.

## `tcc_diag_parse_enter`

- hash: 6f0966baf3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Starts a new diag parse id (++diag_parse_next), stores it in diag_parse and returns the previous id for tcc_diag_parse_leave.
**Needs.**
1. Every enter is paired with a leave restoring the returned value.
2. diag_parse_next does not wrap to an id still in use.
**Checked by.**
1. callers function.c:894-896 pair them; the second use (1924) was not followed to its leave.
2. NOTHING (unsigned counter, 2^32 bodies needed).
**Tried.**  Nothing run; wrap needs 4 billion function bodies. out/tcch.c (verifier, 2026-12-10: VLA, octal/hex literals, \t\v\f\r, -minline-atomics): same, every line ran.
**Open.**  The pairing of the check-only use at function.c:1924 on error/longjmp paths.

## `is_space`

- hash: 519953f9cc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 for space, tab, VT, FF, CR (not newline).
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial).
**Tried.**  nothing; trivial. out/tcch.c (verifier, 2026-12-10: VLA, octal/hex literals, \t\v\f\r, -minline-atomics): same, every line ran.
**Open.**  nothing.

## `isid`

- hash: fd1691ed5c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 for an ASCII letter or underscore, else 0 (no digits, no $).
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial).
**Tried.**  nothing; trivial. out/tcch.c (verifier, 2026-12-10: VLA, octal/hex literals, \t\v\f\r, -minline-atomics): same, every line ran.
**Open.**  nothing.

## `isnum`

- hash: 173268b40c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 for ASCII '0'..'9'.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial).
**Tried.**  nothing; trivial. out/tcch.c (verifier, 2026-12-10: VLA, octal/hex literals, \t\v\f\r, -minline-atomics): same, every line ran.
**Open.**  nothing.

## `isoct`

- hash: 99085a67d8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 for ASCII '0'..'7'.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial).
**Tried.**  nothing; trivial. out/tcch.c (verifier, 2026-12-10: VLA, octal/hex literals, \t\v\f\r, -minline-atomics): same, every line ran.
**Open.**  nothing.

## `toup`

- hash: ecf460c2a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  ASCII lowercase letter to uppercase, other values unchanged.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial).
**Tried.**  nothing; trivial. out/tcch.c (verifier, 2026-12-10: VLA, octal/hex literals, \t\v\f\r, -minline-atomics): same, every line ran.
**Open.**  nothing.

## `vla_size_ctype`

- hash: 0745ce2d1f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  the type for a VLA size slot: long long on 8-byte pointers, int otherwise.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial).
**Tried.**  nothing; trivial. out/tcch.c (verifier, 2026-12-10: VLA, octal/hex literals, \t\v\f\r, -minline-atomics): same, every line ran.
**Open.**  nothing.

## `tcc_diag_anchor_enter`

- hash: 101bcbb492
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  sets diag_anchor and returns the old one for restoring.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial).
**Tried.**  nothing; trivial. out/tcch.c (verifier, 2026-12-10: VLA, octal/hex literals, \t\v\f\r, -minline-atomics): same, every line ran.
**Open.**  nothing.

## `tcc_icf_try_fold`

- hash: b7ab91676d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  stub for builds without icf: never folds (returns 0).
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial).
**Tried.**  nothing; trivial. tcch.c: "did not run".
**Open.**  unreachable: compiled out of every judged target. This inline stub exists only under CONFIG_TCC_O0_ONLY (tcc.h:4409-4418), which only `./configure --disable-optimizer` sets (configure:815). The judge's armv8m-tcc (soft and hard) and x86_64-tcc build the real tcc_icf_try_fold of icf.c (tcc.h:4420), and the line counter finds no code for the stub (lines_run_many leaves it out). (rework 2026-12-10, claude-opus-5-5)

## `tcc_icf_reset`

- hash: 18da514f6c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  no-op stub.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial).
**Tried.**  nothing; trivial. tcch.c: "did not run".
**Open.**  unreachable: compiled out of every judged target. A CONFIG_TCC_O0_ONLY stub (tcc.h:4409-4418), set only by `./configure --disable-optimizer` (configure:815). Every judged build compiles icf.c's real function (tcc.h:4421). (rework 2026-12-10, claude-opus-5-5)

## `tcc_icf_section_changed`

- hash: 621010a815
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  no-op stub.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial).
**Tried.**  nothing; trivial. tcch.c: "did not run".
**Open.**  unreachable: compiled out of every judged target. A CONFIG_TCC_O0_ONLY stub (tcc.h:4409-4418), set only by `./configure --disable-optimizer` (configure:815). Every judged build compiles icf.c's real function (tcc.h:4422). (rework 2026-12-10, claude-opus-5-5)

## `tcc_is_inline_machine_call`

- hash: 3a83aa22bf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 when NAME starts with __tcc_ax_ or __tcc_mc_.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial).
**Tried.**  nothing; trivial. out/tcch.c (verifier, 2026-12-10: VLA, octal/hex literals, \t\v\f\r, -minline-atomics): same, every line ran.
**Open.**  nothing.

## `add64le`

- hash: 950558fc86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Adds signed X to the 64-bit little-endian value at P, in place, modulo 2^64.
**Needs.**
1. P points at 8 writable bytes.
2. Addition wraps as unsigned.
**Checked by.**
1. callers (relocation code); not verified per caller.
2. read64le returns uint64_t, x converts to unsigned: defined wraparound.
**Tried.**  Read read64le/write64le (tcchelpers.c:42-51): symmetric, byte-order independent. tcch.c on the ARM judge: "did not run" (its callers are all in backend/arch/x86_64/x86_64-link.c). Rework: out/rw_x86.c (global pointer and long long initialisers, so x86_64-link.c relocates R_X86_64_64 relocations) judged in x86_64 mode (review_pipeline.judge(x86=True); the pack's own judge is ARM because the group is mixed): same, output 138/140 equal to the hosts at -O0..-Os. The instrumented x86_64-tcc (lines_run_many in x86 mode) counts 3 of 3 lines run.
**Open.**  Callers' bounds on P.

## `dwarf_read_uleb128`

- hash: d3ad7b791f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Decodes an unsigned LEB128 from *ln bounded by END, advancing *ln.
**Needs.**
1. Reads never pass END.
2. At most 10 bytes consumed, shifts stay below 64.
3. *ln updated even when truncated.
**Checked by.**
1. dwarf_read_1 macro (tcc.h:4854) yields 0 at END, which also ends the loop.
2. DWARF_MAX_128 = 10; max shift 63, defined.
3. line 4872.
**Tried.**  Paper check: at i=9 high bits of the byte drop (acceptable for over-long input). The only caller is tcc_eh_frame_hdr (tccdbg.c:1455), which runs on the dynamic-link path of tccelf_output.c (1447, 1611); the ARM judge links statically (tcch.c: "did not run"). Rework: out/rw_x86.c, built by x86_64-tcc, which links dynamically against the host libc with unwind tables, in x86_64 mode (review_pipeline.judge(x86=True)): same, equal to the hosts at every level. The instrumented x86_64-tcc counts 8 of 8 lines run.
**Open.**  An 11-byte encoding leaves its tail unread (cp stops after 10), not skipped; harmless to well-formed input.

## `bitint_compute_bits`

- hash: b4947d028e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 32 for a type whose container (byte/short/int) fits a 32-bit register, 64 for a 64-bit container, 0 for a type with no container.

**Needs.**
1. bitint_container_bits maps every container basic type (BYTE, SHORT, INT, LLONG) to its true width and anything else to 0.
2. Container <= 32 bits is computed in 32 bits on the target (a 64-bit container in 64), so the threshold 32 matches the backend.
3. A caller comparing BITINT_WIDTH(t) with the result gets 0 (no reduction) for non-container types.

**Checked by.**
1. tcc.h:3478-3479: the chain of VT_BTYPE tests.
2. tcc.h:3491: `cb <= 32 ? 32 : 64`; target is 32-bit ARM, 64-bit values are LLONG only.
3. NOTHING beyond tcc.h:3491 `cb == 0 ? 0`; caller cast.c:80 filters with IS_BITINT first, so a 0 never arises there.

**Tried.**
3. Nothing reaches the 0 path (only caller guards with IS_BITINT; pointers not tried).
- out/a1.c, out/a2.c: _BitInt/unsigned _BitInt of widths 1,3,5,7,9,12,16,20,31,32,33,40,63,64 with +,-,*,/,<<,>>,++,compare: same, all 3 lines ran.

**Open.**  Weak: the function is 5 lines and mostly exercised through gen_bitint_reduce; the 0 branch and VT_LONG-flagged containers were not reached. A bit-field of _BitInt type was not tried.
