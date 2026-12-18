# lib/builtin.c

## `__tcc_strncmp`

- hash: 9679f55e1a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Compares at most n bytes as unsigned char, stops at NUL, returns the difference.

**Needs.**
1. n bytes of each, or up to a NUL, are readable.

**Checked by.**
1. caller (the string-call rewrite keeps strncmp's own contract).

**Tried.**  Rework 2026-12-10: out/p5.c calls the runtime's __tcc_* functions by name on the target (tcc and the runtime-coverage build both define __arm__; the hosts call the C library), since the judge's runtime coverage builds the program with arm-none-eabi-gcc, which never redirects to __tcc_*: judged same, 10 of 10 lines ran (n=0, n stopping before/at a difference, a NUL in both, a shorter rhs, a byte above 0x7F). Earlier out/p2.c (calls through strncmp) was missed for that reason.

**Open.**  nothing

## `__tcc_memmove`

- hash: 11b472c231
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Copies n bytes handling overlap, returns dst.

**Needs.**
1. src<dst copies backward, else forward: correct for overlap.
2. Pointer compare of unrelated objects: fine on a flat address space.

**Checked by.**
1. line 620-628.
2. flat memory.

**Tried.**  Rework 2026-12-10: out/p5.c calls the runtime's __tcc_* functions by name on the target (tcc and the runtime-coverage build both define __arm__; the hosts call the C library), since the judge's runtime coverage builds the program with arm-none-eabi-gcc, which never redirects to __tcc_*: judged same, 9 of 9 lines ran (overlap both ways, dst==src). Earlier out/p2.c missed (calls through memmove are not measured).

**Open.**  nothing

## `__tcc_bcopy`

- hash: de92de36c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  bcopy: memmove with swapped arguments.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  Rework 2026-12-10: out/p5.c calls the runtime's __tcc_* functions by name on the target (tcc and the runtime-coverage build both define __arm__; the hosts call the C library), since the judge's runtime coverage builds the program with arm-none-eabi-gcc, which never redirects to __tcc_*: judged same, 3 of 3 lines ran (overlap both ways). Earlier out/p2.c missed.

**Open.**  nothing

## `__tcc_mempcpy`

- hash: 4a6d4d7f24
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Forward copy of n bytes, returns dst+n.

**Needs.**
1. Regions do not overlap (mempcpy's contract).

**Checked by.**
1. caller; the C contract.

**Tried.**  Rework 2026-12-10: out/p5.c calls the runtime's __tcc_* functions by name on the target (tcc and the runtime-coverage build both define __arm__; the hosts call the C library), since the judge's runtime coverage builds the program with arm-none-eabi-gcc, which never redirects to __tcc_*: judged same, 6 of 6 lines ran (n=3, n=0 result pointer). Earlier out/p2.c missed.

**Open.**  nothing

## `__tcc_strcpy_count`

- hash: 45db67d5f7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Copies the string with its NUL and returns its length.

**Needs.**
1. src NUL-terminated, dst big enough.
2. Length fits int.

**Checked by.**
1. call.c sprintf rewrite: caller.
2. NOTHING (strings over 2 GiB cannot exist on this target).

**Tried.**  Rework 2026-12-10: out/p5.c calls the runtime's __tcc_* functions by name on the target (tcc and the runtime-coverage build both define __arm__; the hosts call the C library), since the judge's runtime coverage builds the program with arm-none-eabi-gcc, which never redirects to __tcc_*: judged same, 7 of 7 lines ran ("hello", empty string). Earlier out/p2.c missed.

**Open.**  nothing

## `__tcc_strcat`

- hash: 1b82c659ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Appends src after dst's NUL, returns dst.

**Needs.**
1. Both NUL-terminated, room in dst, no overlap.

**Checked by.**
1. caller (C contract).

**Tried.**  Rework 2026-12-10: out/p5.c calls the runtime's __tcc_* functions by name on the target (tcc and the runtime-coverage build both define __arm__; the hosts call the C library), since the judge's runtime coverage builds the program with arm-none-eabi-gcc, which never redirects to __tcc_*: judged same, 6 of 6 lines ran (append, empty append). Earlier out/p2.c missed.

**Open.**  nothing

## `__tcc_strchr`

- hash: 7807ab5b22
- status: draft
- report: strchr-char-conversion.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the first occurrence of c (or the NUL) in s, else null.

**Needs.**
1. c is converted to char before comparing.
2. s is NUL-terminated.

**Checked by.**
1. NOTHING: line 684 compares *s with the int c.
2. caller.

**Tried.**  out/p1.c: strchr(s, 0x1FF) and strchr(s, 0x162) return null on tcc, hosts find the byte: judged o0.

**Open.**  nothing

## `__tcc_strlen`

- hash: 5d7016b879
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts bytes up to NUL: aligns byte-wise, scans a word at a time, then bytewise in the last word.

**Needs.**
1. A word read from an aligned address stays inside the page (so it cannot fault).
2. The null-byte test is exact on the first word with a NUL (the haszero trick, false positives only above a real NUL).
3. Reading beyond the object is harmless.

**Checked by.**
1. alignment loop at 768 makes wp 4-aligned.
2. __TCC_HAS_NULL_BYTE definition (line 24) is the standard form; the byte loop at 792 finds the exact byte.
3. NOTHING (it is a deliberate over-read; the sanitizer would flag it in user code, not in the library).

**Tried.**  Not built for ARM (lib/builtin.c:761 `#if !defined(__arm__) && !defined(__x86_64__)`; the judge: "not compiled for the target (preprocessor guard)"): the ARM runtime uses arm_string.S, so this code never runs on the target.

**Open.**  whether -fsanitize=address instruments this read when the library is built with it

## `__chk_fail`

- hash: dfc7eb855e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Writes a message to fd 2 and aborts; never returns.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  Rework 2026-12-10: out/p4.c (docs/bugs/chk-size-minus-one-aborts.md's reproducer, __builtin___strcpy_chk with a run-time size of (unsigned long)-1) judged o0, the known report (a fault of __tcc_strcpy_chk, not of this function): tcc_run at -O1 prints "*** buffer overflow detected ***: terminated" on stderr, rc 1, so this function ran through __tcc_chk_fail_or_abort; no line counts, since the program ends in abort() before the runtime coverage dumps its counters. The message and the abort are as the section says.

**Open.**  nothing

## `__tcc_chk_record_call`

- hash: bed1959b33
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Increments chk_calls.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  Rework 2026-12-10: out/p5.c calls the runtime's __tcc_* functions by name on the target (tcc and the runtime-coverage build both define __arm__; the hosts call the C library), since the judge's runtime coverage builds the program with arm-none-eabi-gcc, which never redirects to __tcc_*: judged same, 3 of 3 lines ran (through __tcc_strcpy_chk / __tcc_strcat_chk with a size that fits).

**Open.**  nothing

## `__tcc_chk_fail_or_abort`

- hash: 51cf303e54
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Calls __chk_fail.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  Rework 2026-12-10: out/p4.c judged o0 (known docs/bugs/chk-size-minus-one-aborts.md, whose fault is __tcc_strcpy_chk's size == -1 test): its stderr "*** buffer overflow detected ***: terminated" and rc 1 show this function ran and called __chk_fail; no line counts (the program ends in abort() before the coverage dump).

**Open.**  nothing

## `__tcc_strnlen`

- hash: 0b36e9b406
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Length of s, capped at n, reading no more than n bytes.

**Needs.**
1. s[0..min(n,len+1)) is readable.

**Checked by.**
1. loop test order at 835: len<n is tested before s[len].

**Tried.**  Rework 2026-12-10: out/p5.c calls the runtime's __tcc_* functions by name on the target (tcc and the runtime-coverage build both define __arm__; the hosts call the C library), since the judge's runtime coverage builds the program with arm-none-eabi-gcc, which never redirects to __tcc_*: judged same, 5 of 5 lines ran (capped, uncapped, empty, n=0). Earlier out/p2.c missed.

**Open.**  nothing

## `__tcc_fortify_str`

- hash: 4914c03076
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Aborts when a non-null s has no NUL in its first n bytes.

**Needs.**
1. n is the object's remaining size.

**Checked by.**
1. fortify.c: the caller supplies n; not judged here.

**Tried.**  Rework 2026-12-10: out/p5.c calls the runtime's __tcc_* functions by name on the target (tcc and the runtime-coverage build both define __arm__; the hosts call the C library), since the judge's runtime coverage builds the program with arm-none-eabi-gcc, which never redirects to __tcc_*: judged same, 3 of 4 lines ran: a terminated string inside n and a null pointer pass; line 847 (the failing call) not run, see __tcc_chk_fail_or_abort. out/p3.c (-ffortify through a null_terminated_string_arg declaration, strcpy, strcat, __builtin___strcpy_chk/strcat_chk) was missed: the coverage build is gcc's, which emits no such call.

**Open.**  whether n computed by the frontend is right (another file). The failing call (__tcc_chk_fail_or_abort) ends the program in abort(), before the runtime coverage dumps its counters, so its line is never counted; __chk_fail's run is shown by out/p4.c.

## `__tcc_fortify_strcpy`

- hash: 2242741209
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Aborts when the source string and its NUL do not fit n bytes.

**Needs.**
1. n is the destination's size.
2. s is not null (null would fault in strnlen).

**Checked by.**
1. fortify.c caller.
2. NOTHING (null source to strcpy is UB anyway).

**Tried.**  Null source is UB in strcpy, so a crash is allowed. Rework 2026-12-10: out/p5.c calls the runtime's __tcc_* functions by name on the target (tcc and the runtime-coverage build both define __arm__; the hosts call the C library), since the judge's runtime coverage builds the program with arm-none-eabi-gcc, which never redirects to __tcc_*: judged same, 3 of 4 lines ran (a fitting source); line 855 not run.

**Open.**  The failing call (__tcc_chk_fail_or_abort) ends the program in abort(), before the runtime coverage dumps its counters, so its line is never counted; __chk_fail's run is shown by out/p4.c.

## `__tcc_fortify_strcat`

- hash: 1209b5485d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Aborts when dst's string plus src's string plus NUL do not fit n bytes.

**Needs.**
1. dl==n (no NUL in dst) fails first, so n-dl is positive afterwards.
2. strnlen(s, n-dl)==n-dl means no NUL within the room left: fail.

**Checked by.**
1. line 863 short-circuit.
2. line 863.

**Tried.**  Rework 2026-12-10: out/p5.c calls the runtime's __tcc_* functions by name on the target (tcc and the runtime-coverage build both define __arm__; the hosts call the C library), since the judge's runtime coverage builds the program with arm-none-eabi-gcc, which never redirects to __tcc_*: judged same, 4 of 5 lines ran (strings that fit the room left); line 864 (the failing call) not run.

**Open.**  The failing call (__tcc_chk_fail_or_abort) ends the program in abort(), before the runtime coverage dumps its counters, so its line is never counted; __chk_fail's run is shown by out/p4.c.

## `finitef`

- hash: d4d4e04997
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 unless the float's exponent field is all ones (inf/NaN).

**Needs.**
1. Exponent field of the float bit pattern is read (union punning, 32-bit float).

**Checked by.**
1. lib/builtin.c:377

**Tried.**  out/all.c (verifier) calls it through a function pointer; output agrees with the hosts (judge `same`). Its lines cannot be counted: the judge's runtime coverage build is arm-none-eabi-gcc, where the `#if __TINYC__ && __arm__` guard drops it ("not compiled for the target"); out/floorz.c shows the program links lib/builtin.c's copies.

**Open.**  nothing

## `copysign`

- hash: e5d0e716fd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns x's magnitude with y's sign bit.

**Needs.**
1. Double and 64-bit integer layouts agree; masks cover bit 63.

**Checked by.**
1. lib/builtin.c:390

**Tried.**  out/all.c (verifier) calls it through a function pointer; output agrees with the hosts (judge `same`). Its lines cannot be counted: the judge's runtime coverage build is arm-none-eabi-gcc, where the `#if __TINYC__ && __arm__` guard drops it ("not compiled for the target"); out/floorz.c shows the program links lib/builtin.c's copies.

**Open.**  nothing

## `copysignf`

- hash: 9f9c5b7a8f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns x's magnitude with y's sign bit (float).

**Needs.**
1. 32-bit masks.

**Checked by.**
1. lib/builtin.c:403

**Tried.**  out/all.c (verifier) calls it through a function pointer; output agrees with the hosts (judge `same`). Its lines cannot be counted: the judge's runtime coverage build is arm-none-eabi-gcc, where the `#if __TINYC__ && __arm__` guard drops it ("not compiled for the target"); out/floorz.c shows the program links lib/builtin.c's copies.

**Open.**  nothing

## `fabs`

- hash: e2eca6e363
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears the sign bit of a double.

**Needs.**
1. Mask 0x7FFF... applied to bits.

**Checked by.**
1. lib/builtin.c:415

**Tried.**  out/all.c (verifier) calls it through a function pointer; output agrees with the hosts (judge `same`). Its lines cannot be counted: the judge's runtime coverage build is arm-none-eabi-gcc, where the `#if __TINYC__ && __arm__` guard drops it ("not compiled for the target"); out/floorz.c shows the program links lib/builtin.c's copies.

**Open.**  nothing

## `fabsf`

- hash: 56439b6c5f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears the sign bit of a float.

**Needs.**
1. Mask 0x7FFFFFFF.

**Checked by.**
1. lib/builtin.c:427

**Tried.**  out/all.c (verifier) calls it through a function pointer; output agrees with the hosts (judge `same`). Its lines cannot be counted: the judge's runtime coverage build is arm-none-eabi-gcc, where the `#if __TINYC__ && __arm__` guard drops it ("not compiled for the target"); out/floorz.c shows the program links lib/builtin.c's copies.

**Open.**  nothing

## `fmax`

- hash: 40e4273674
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the larger of two doubles, the other if one is NaN.

**Needs.**
1. NaN operand yields the other operand.
2. Otherwise larger value.

**Checked by.**
1. lib/builtin.c:433-440
2. lib/builtin.c:441-445

**Tried.**  out/all.c (verifier) calls it through a function pointer; output agrees with the hosts (judge `same`). Its lines cannot be counted: the judge's runtime coverage build is arm-none-eabi-gcc, where the `#if __TINYC__ && __arm__` guard drops it ("not compiled for the target"); out/floorz.c shows the program links lib/builtin.c's copies.

**Open.**  signed-zero ordering is unspecified; nothing else.

## `fmin`

- hash: 95391d8108
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the smaller of two doubles, the other if one is NaN.

**Needs.**
1. NaN operand yields the other.
2. Otherwise smaller value.

**Checked by.**
1. lib/builtin.c:450-453
2. lib/builtin.c:454-456

**Tried.**  out/all.c (verifier) calls it through a function pointer; output agrees with the hosts (judge `same`). Its lines cannot be counted: the judge's runtime coverage build is arm-none-eabi-gcc, where the `#if __TINYC__ && __arm__` guard drops it ("not compiled for the target"); out/floorz.c shows the program links lib/builtin.c's copies.

**Open.**  signed-zero ordering is unspecified; nothing else.

## `fmaxf`

- hash: 0d012329eb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Float fmax.

**Needs.**
1. NaN operand yields the other.
2. Otherwise larger.

**Checked by.**
1. lib/builtin.c:461-464
2. lib/builtin.c:465-467

**Tried.**  out/all.c (verifier) calls it through a function pointer; output agrees with the hosts (judge `same`). Its lines cannot be counted: the judge's runtime coverage build is arm-none-eabi-gcc, where the `#if __TINYC__ && __arm__` guard drops it ("not compiled for the target"); out/floorz.c shows the program links lib/builtin.c's copies.

**Open.**  signed-zero ordering is unspecified; nothing else.

## `fminf`

- hash: ef70d67fca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Float fmin.

**Needs.**
1. NaN operand yields the other.
2. Otherwise smaller.

**Checked by.**
1. lib/builtin.c:472-475
2. lib/builtin.c:476-478

**Tried.**  out/all.c (verifier) calls it through a function pointer; output agrees with the hosts (judge `same`). Its lines cannot be counted: the judge's runtime coverage build is arm-none-eabi-gcc, where the `#if __TINYC__ && __arm__` guard drops it ("not compiled for the target"); out/floorz.c shows the program links lib/builtin.c's copies.

**Open.**  signed-zero ordering is unspecified; nothing else.

## `floor`

- hash: d9467909a2
- status: draft
- report: floor-negative-zero-returns-minus-one.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rounds the operand toward -infinity by masking the fraction bits and adding one ulp-of-integer for negative non-integers.

**Needs.**
1. Inf/NaN returned unchanged.
2. |x| >= 2^52 (2^23) is already integral and returned unchanged.
3. Zero (either sign) is returned as itself; -0.0 stays -0.0.
4. 0 < |x| < 1: result 0.0 for positive, -1.0 for negative.
5. Mask shift 52-exp (23-exp) is within 1..52 (1..23), so no undefined shift.
6. Negative non-integer: truncation toward zero plus one integer unit (carry into exponent is right).

**Checked by.**
1. lib/builtin.c:493
2. lib/builtin.c:496
3. NOTHING (the exp < 0 branch, lines 499-504, returns -1 for -0.0)
4. lib/builtin.c:499-504
5. exp is in 0..51 after the earlier returns, so the shift is 1..52.
6. lib/builtin.c:513-514

**Tried.**  3: out/floorz.c, judged `o0`: floor(-0.0) = -1 (host -0), floorf(-0.0f) = -1. New bug floor-negative-zero-returns-minus-one.md (verifier: -O1 and -O2 print the same). out/all.c (verifier): 2.5, -2.5, huge, 0.25, integral and -0.75 agree with the hosts.

**Open.**  Result at -O1/-O2 when the call is constant-folded was not looked at.

## `floorf`

- hash: e61ca49fa2
- status: draft
- report: floor-negative-zero-returns-minus-one.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rounds the operand toward -infinity by masking the fraction bits and adding one ulp-of-integer for negative non-integers.

**Needs.**
1. Inf/NaN returned unchanged.
2. |x| >= 2^52 (2^23) is already integral and returned unchanged.
3. Zero (either sign) is returned as itself; -0.0 stays -0.0.
4. 0 < |x| < 1: result 0.0 for positive, -1.0 for negative.
5. Mask shift 52-exp (23-exp) is within 1..52 (1..23), so no undefined shift.
6. Negative non-integer: truncation toward zero plus one integer unit (carry into exponent is right).

**Checked by.**
1. lib/builtin.c:531
2. lib/builtin.c:533
3. NOTHING (the exp < 0 branch, lines 535-540, returns -1 for -0.0)
4. lib/builtin.c:535-540
5. exp is in 0..51 after the earlier returns, so the shift is 1..52.
6. lib/builtin.c:548-549

**Tried.**  3: out/floorz.c, judged `o0`: floor(-0.0) = -1 (host -0), floorf(-0.0f) = -1. New bug floor-negative-zero-returns-minus-one.md (verifier: -O1 and -O2 print the same). out/all.c (verifier): 2.5, -2.5, huge, 0.25, integral and -0.75 agree with the hosts.

**Open.**  Result at -O1/-O2 when the call is constant-folded was not looked at.

## `__tcc_ullabsu`

- hash: 692776eb8e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Absolute value of a long long as unsigned long long.

**Needs.**  none beyond the types (negation is done on the unsigned value, so LLONG_MIN is defined).

**Checked by.**  lib/builtin.c line of the return.

**Tried.**  out/all.c (verifier, direct call; -5, 9, LLONG_MIN): 2 of 2 lines, judge `same`.

**Open.**  nothing

## `__tcc_umaxabsu`

- hash: 10b521f40e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Absolute value of a long long as unsigned long long.

**Needs.**  none beyond the types (negation is done on the unsigned value, so LLONG_MIN is defined).

**Checked by.**  lib/builtin.c line of the return.

**Tried.**  out/all.c (verifier, direct call; the tree has no caller of it): 2 of 2 lines, judge `same`.

**Open.**  nothing

## `__tcc_memcmp1`

- hash: 2e595f14b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Difference of the first bytes as unsigned chars.

**Needs.**  none beyond the types (reads one byte of each).

**Checked by.**  lib/builtin.c line of the return.

**Tried.**  out/all.c (verifier, direct call, both orders): 4 of 4 lines, judge `same`.

**Open.**  nothing

## `__tcc_memcmp`

- hash: a3632b728d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Compares n bytes as unsigned chars, using 4-byte word loads while both pointers are 4-aligned.

**Needs.**
1. Word loop is only taken when both pointers are 4-aligned.
2. Word loop never reads past n bytes (n >= 4 checked).
3. After a differing word the byte loop finds the first differing byte and returns the byte difference.

**Checked by.**
1. lib/builtin.c:583
2. lib/builtin.c:584
3. lib/builtin.c:590-592 (tail loop restarts at the unconsumed word)

**Tried.**  out/all.c (verifier, direct call: aligned and unaligned pointers, difference in the last word, n=14/15/16): 12 of 12 lines, judge `same`.

**Open.**  The `unsigned*` read of byte memory is a type-punned load; tcc does not do TBAA on it, not tried at -O2.

## `__clzsi2`

- hash: b05adc88ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the number of leading zero bits of a 32-bit value, 32 for 0.

**Needs.**
1. x==0 handled before the smear (the multiply-table maps 0 to a wrong index).
2. For x!=0 the smear makes 2^k-1 and the de Bruijn multiply/table_2_32 maps it to 31-k.

**Checked by.**  1: line 201. 2: lines 203 CLZI (table_2_32 de Bruijn, standard).

**Tried.**  out/t1.c (all powers of two, +-1 neighbours, 5000 pseudo-random values) judged `same`, but its line counts show no clz/ctz line: the judge's coverage build compiles the program with arm-none-eabi-gcc, which inlines CLZ/RBIT and never calls the runtime. out/t3.c (verifier-added) calls __clzsi2/__clzdi2/__ctzsi2/__ctzdi2 directly (powers of two +-1 for 0..63, 0, 3000 random values): 4 of 4 lines ran, same at every level.

**Open.**  nothing.

## `__clzdi2`

- hash: 7003ece458
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Same for 64 bits, 64 for 0.

**Needs.**
1. x==0 handled.
2. smear covers 32 bits shift (x>>32) and table_2_64 matches the multiplier.

**Checked by.**  1: line 208. 2: line 210 CLZL.

**Tried.**  out/t1.c (all powers of two, +-1 neighbours, 5000 pseudo-random values) judged `same`, but its line counts show no clz/ctz line: the judge's coverage build compiles the program with arm-none-eabi-gcc, which inlines CLZ/RBIT and never calls the runtime. out/t3.c (verifier-added) calls __clzsi2/__clzdi2/__ctzsi2/__ctzdi2 directly (powers of two +-1 for 0..63, 0, 3000 random values): 4 of 4 lines ran, same at every level.

**Open.**  nothing.

## `__ctzsi2`

- hash: 86eaee2cc7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trailing zero count of a 32-bit value, 32 for 0.

**Needs.**
1. x==0 handled (x&-x is 0 and the table would give 0).
2. x&-x isolates the lowest bit, de Bruijn table_1_32.

**Checked by.**  1: line 215. 2: line 217 CTZI.

**Tried.**  out/t1.c (all powers of two, +-1 neighbours, 5000 pseudo-random values) judged `same`, but its line counts show no clz/ctz line: the judge's coverage build compiles the program with arm-none-eabi-gcc, which inlines CLZ/RBIT and never calls the runtime. out/t3.c (verifier-added) calls __clzsi2/__clzdi2/__ctzsi2/__ctzdi2 directly (powers of two +-1 for 0..63, 0, 3000 random values): 4 of 4 lines ran, same at every level.

**Open.**  nothing.

## `__ctzdi2`

- hash: b9e1c666d8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trailing zero count of a 64-bit value, 64 for 0.

**Needs.**
1. x==0 handled.
2. 64-bit isolate+de Bruijn with ull constant.

**Checked by.**  1: line 222. 2: line 224 CTZL.

**Tried.**  out/t1.c (all powers of two, +-1 neighbours, 5000 pseudo-random values) judged `same`, but its line counts show no clz/ctz line: the judge's coverage build compiles the program with arm-none-eabi-gcc, which inlines CLZ/RBIT and never calls the runtime. out/t3.c (verifier-added) calls __clzsi2/__clzdi2/__ctzsi2/__ctzdi2 directly (powers of two +-1 for 0..63, 0, 3000 random values): 4 of 4 lines ran, same at every level.

**Open.**  nothing.

## `__popcountsi2`

- hash: 9606abe797
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Number of set bits of a 32-bit value (SWAR).

**Needs.**
1. Mask 0x3f keeps up to 32.
2. All arithmetic on unsigned, so no overflow UB.

**Checked by.**  1: line 229 POPCOUNTI mask. 2: parameter type unsigned int.

**Tried.**  out/t1.c (powers of two, neighbours, 5000 random values, 32 and 64 bit): `same`, all 2 lines ran.

**Open.**  nothing.

## `__popcountdi2`

- hash: 774957dd6b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Number of set bits of a 64-bit value (SWAR).

**Needs.**
1. Mask 0x7f keeps up to 64.
2. Constants are ull so the 64-bit multiply is not truncated.

**Checked by.**  1,2: line 234 POPCOUNTL.

**Tried.**  out/t1.c (powers of two, neighbours, 5000 random values, 32 and 64 bit): `same`, all 2 lines ran.

**Open.**  nothing.

## `__paritysi2`

- hash: 59b71d2507
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Parity (popcount mod 2) of a 32-bit value.

**Needs.**
1. Mask 0x01 of the popcount byte sum gives low bit of the count (valid since count <=32 fits the top byte).

**Checked by.**  1: line 239.

**Tried.**  out/t1.c (powers of two, neighbours, 5000 random values, 32 and 64 bit): `same`, all 2 lines ran.

**Open.**  nothing.

## `__paritydi2`

- hash: 6c8fec6492
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Parity of a 64-bit value.

**Needs.**
1. Mask 0x01 of the top-byte sum is the low bit of the count.

**Checked by.**  1: line 244.

**Tried.**  out/t1.c (powers of two, neighbours, 5000 random values, 32 and 64 bit): `same`, all 2 lines ran.

**Open.**  nothing.

## `__tcc_uabsu`

- hash: d16a13dc5f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Absolute value of int as unsigned; -(unsigned)x is well-defined for INT_MIN.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  out/t2.c reached no line (it is gcc that compiles the program in the coverage build, and tcc emits the helper only for its own abs lowering, string.c:362-368). out/t3.c (verifier-added) calls it directly with 0, +-1, INT_MAX, INT_MIN, -12345: 2 of 2 lines ran, same.

**Open.**  nothing.

## `__tcc_ulabsu`

- hash: fecbf68199
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Absolute value of long as unsigned; same, via unsigned long negation.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  out/t2.c reached no line (it is gcc that compiles the program in the coverage build, and tcc emits the helper only for its own abs lowering, string.c:362-368). out/t3.c (verifier-added) calls it directly with 0, +-1, INT_MAX, INT_MIN, -12345: 2 of 2 lines ran, same.

**Open.**  nothing.

## `isnan`

- hash: edd989ecaa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Classifies a double by exponent 0x7FF and nonzero mantissa.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  out/t3.c (verifier-added) calls it on +-0, +-1.5, +-inf, NaN and the smallest denormal: output equal at every tcc level, but no line count is possible: the body is under `#if defined(__TINYC__) && defined(__arm__)` (builtin.c:303) and the judge's runtime coverage build is arm-none-eabi-gcc, so it is not compiled there. Rework (claude-opus-5-5, 2026-12-10): it does run in the judged build. The QEMU harness links tests/ir_tests/qemu/mps2-an505/libtcc1-bm/<hash>/armv8m-libtcc1.a, whose builtin.o (built by armv8m-tcc with no -O flag, tests/ir_tests/qemu/mps2-an505/Makefile:164, so __TINYC__ is defined) has `W isnan`; t3.c linked as the judge links it (-O1, with -g to keep the symbol table) has `isnan` as a weak symbol of size 0x6a from that archive (newlib's libc/libm come later in the group and do not replace it), and a QEMU instruction trace (-d exec, one insn per TB, filtered to its address range) of that run executed 42 distinct instructions of it, with the printed results equal to the hosts'. The body is always that -O0 runtime object, whatever level the program is built at.

**Open.**  nothing.

## `isnanf`

- hash: 88c02dea0f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Same for float (exp 0xFF, mant != 0).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  out/t3.c (verifier-added) calls it on +-0, +-1.5, +-inf, NaN and the smallest denormal: output equal at every tcc level, but no line count is possible: the body is under `#if defined(__TINYC__) && defined(__arm__)` (builtin.c:303) and the judge's runtime coverage build is arm-none-eabi-gcc, so it is not compiled there. Rework (claude-opus-5-5, 2026-12-10): it does run in the judged build. The QEMU harness links tests/ir_tests/qemu/mps2-an505/libtcc1-bm/<hash>/armv8m-libtcc1.a, whose builtin.o (built by armv8m-tcc with no -O flag, tests/ir_tests/qemu/mps2-an505/Makefile:164, so __TINYC__ is defined) has `W isnanf`; t3.c linked as the judge links it (-O1, with -g to keep the symbol table) has `isnanf` as a weak symbol of size 0x38 from that archive (newlib's libc/libm come later in the group and do not replace it), and a QEMU instruction trace (-d exec, one insn per TB, filtered to its address range) of that run executed 25 distinct instructions of it, with the printed results equal to the hosts'. The body is always that -O0 runtime object, whatever level the program is built at.

**Open.**  nothing.

## `isinf`

- hash: 9d04bb379e
- status: draft
- report: isinf-sign-runtime-never-negative.md, vt-isinf-fold-by-name-returns-minus-one.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  exp 0x7FF and mant 0 -> returns 1 for both infinities (sign not applied; known report).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  out/t3.c (verifier-added) calls it on +-0, +-1.5, +-inf, NaN and the smallest denormal: output equal at every tcc level, but no line count is possible: the body is under `#if defined(__TINYC__) && defined(__arm__)` (builtin.c:303) and the judge's runtime coverage build is arm-none-eabi-gcc, so it is not compiled there. Rework (claude-opus-5-5, 2026-12-10): it does run in the judged build. The QEMU harness links tests/ir_tests/qemu/mps2-an505/libtcc1-bm/<hash>/armv8m-libtcc1.a, whose builtin.o (built by armv8m-tcc with no -O flag, tests/ir_tests/qemu/mps2-an505/Makefile:164, so __TINYC__ is defined) has `W isinf`; t3.c linked as the judge links it (-O1, with -g to keep the symbol table) has `isinf` as a weak symbol of size 0x6a from that archive (newlib's libc/libm come later in the group and do not replace it), and a QEMU instruction trace (-d exec, one insn per TB, filtered to its address range) of that run executed 42 distinct instructions of it, with the printed results equal to the hosts'. The body is always that -O0 runtime object, whatever level the program is built at.

**Open.**  isinf returning 1 for -inf is the known report.

## `isinff`

- hash: 4132ad2ccd
- status: draft
- report: isinff-fold-double-not-narrowed.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Float variant: exp 0xFF and mant 0.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  out/t3.c (verifier-added) calls it on +-0, +-1.5, +-inf, NaN and the smallest denormal: output equal at every tcc level, but no line count is possible: the body is under `#if defined(__TINYC__) && defined(__arm__)` (builtin.c:303) and the judge's runtime coverage build is arm-none-eabi-gcc, so it is not compiled there. Rework (claude-opus-5-5, 2026-12-10): it does run in the judged build. The QEMU harness links tests/ir_tests/qemu/mps2-an505/libtcc1-bm/<hash>/armv8m-libtcc1.a, whose builtin.o (built by armv8m-tcc with no -O flag, tests/ir_tests/qemu/mps2-an505/Makefile:164, so __TINYC__ is defined) has `W isinff`; t3.c linked as the judge links it (-O1, with -g to keep the symbol table) has `isinff` as a weak symbol of size 0x38 from that archive (newlib's libc/libm come later in the group and do not replace it), and a QEMU instruction trace (-d exec, one insn per TB, filtered to its address range) of that run executed 25 distinct instructions of it, with the printed results equal to the hosts'. The body is always that -O0 runtime object, whatever level the program is built at.

**Open.**  isinf returning 1 for -inf is the known report.

## `finite`

- hash: 2866a99538
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  exp != 0x7FF.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  out/t3.c (verifier-added) calls it on +-0, +-1.5, +-inf, NaN and the smallest denormal: output equal at every tcc level, but no line count is possible: the body is under `#if defined(__TINYC__) && defined(__arm__)` (builtin.c:303) and the judge's runtime coverage build is arm-none-eabi-gcc, so it is not compiled there. Rework (claude-opus-5-5, 2026-12-10): it does run in the judged build. The QEMU harness links tests/ir_tests/qemu/mps2-an505/libtcc1-bm/<hash>/armv8m-libtcc1.a, whose builtin.o (built by armv8m-tcc with no -O flag, tests/ir_tests/qemu/mps2-an505/Makefile:164, so __TINYC__ is defined) has `W finite`; t3.c linked as the judge links it (-O1, with -g to keep the symbol table) has `finite` as a weak symbol of size 0x34 from that archive (newlib's libc/libm come later in the group and do not replace it), and a QEMU instruction trace (-d exec, one insn per TB, filtered to its address range) of that run executed 22 distinct instructions of it, with the printed results equal to the hosts'. The body is always that -O0 runtime object, whatever level the program is built at.

**Open.**  nothing.

## `__tcc_strpbrk`

- hash: 7b85b7169a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  First byte of s1 that occurs in s2, or 0.
**Needs.**  1. both strings NUL-terminated (caller). 2. compare as same-signed chars.
**Checked by.**  1. caller. 2. line 874, both `char`.
**Tried.**  a2.c f2 (hit and empty s2): agrees.
**Open.**  nothing.

## `__tcc_strrchr`

- hash: 5314ced1f1
- status: draft
- report: strchr-char-conversion.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Last occurrence of (char)c in s, terminator included.
**Needs.**  1. c converted to char before comparing. 2. c==0 returns the terminator.
**Checked by.**  1. NOTHING. 2. line 888/890 (do-while tests terminator after compare).
**Tried.**  1. a2.c f1(s, 0x161): tcc -1, hosts 3 (o0 hit, known report covers strrchr by name). 2. f1(s,0): 6, agrees.
**Open.**  nothing.

## `__tcc_strstr`

- hash: 793eec3ced
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  First occurrence of needle in haystack, empty needle gives haystack.
**Needs.**  1. NUL-terminated inputs (caller). 2. no read past haystack end: inner loop stops at *h==0 since *n!=0 differs.
**Checked by.**  1. caller. 2. line 905.
**Tried.**  a2.c f4 overlapping prefix ("aaab","aab") and longer needle: agrees.
**Open.**  nothing.

## `__tcc_strcspn`

- hash: 34126dd9ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Length of the prefix of s1 containing no byte of s2.
**Needs.**  1. NUL-terminated inputs. 2. whole length returned when no match.
**Checked by.**  1. caller. 2. line 931.
**Tried.**  a2.c f3: agrees.
**Open.**  nothing.

## `__tcc_strncpy`

- hash: a3dc1f5f7a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies at most n bytes of src, zero-pads to n.
**Needs.**  1. never reads src past its NUL. 2. writes exactly n bytes. 3. no terminator added when strlen>=n.
**Checked by.**  1. `*src && n` line 938. 2. both loops decrement n. 3. no store after the loops.
**Tried.**  a2.c f5 (short source, n==12): agrees.
**Open.**  nothing.

## `__tcc_strncat`

- hash: a8c229310b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends at most n bytes of src to dst plus a NUL.
**Needs.**  1. dst scanned to its NUL. 2. stops at src NUL, not reading further. 3. NUL written when n bytes were copied.
**Checked by.**  1. 957. 2. 964. 3. 969.
**Tried.**  a1.c f2 with n=2 and n=10: agrees (through the chk path).
**Open.**  nothing.

## `__tcc_stpcpy`

- hash: db000a7b55
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies src including NUL, returns pointer to the written NUL.
**Needs.**  1. NUL copied. 2. return is dst end.
**Checked by.**  1. 1047. 2. 1048.
**Tried.**  out/s1.c g1 (stpcpy, calls __tcc_stpcpy): output equal to the hosts (Opus verification). Opus verification: the judge's line counts for lib/ come from an arm-none-eabi-gcc --coverage build, which never calls the __tcc_* helpers, so 'missed' here means the outputs agreed; objdump of the tcc build shows the calls.
**Open.**  nothing.

## `__tcc_stpncpy`

- hash: 30c5e789cb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies up to n bytes, pads with NULs, returns pointer past the copied text (first pad).
**Needs.**  1. return taken before padding. 2. n bytes written.
**Checked by.**  1. 1059. 2. 1061 loop.
**Tried.**  a2.c f6 (short and truncated): 2 and 3, agrees.
**Open.**  nothing.

## `__tcc_strcpy_chk`

- hash: 9371cee93f
- status: draft
- report: chk-size-minus-one-aborts.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Aborts if strlen(s) >= size, else strcpy.
**Needs.**  1. size==-1 (unknown) must skip the check. 2. the copy fits size. 3. no overflow of the length sum.
**Checked by.**  1. NOTHING (line 1069 aborts on -1). 2. the length test. 3. NOTHING (tiny sizes only reachable with huge strings).
**Tried.**  1. a1.c f1 with sz=-1 at run time: tcc aborts, hosts copy (o0, chk-size-minus-one-aborts.md). 3. not tried.
**Open.**  nothing.

## `__tcc_stpcpy_chk`

- hash: f2ac722128
- status: draft
- report: chk-size-minus-one-aborts.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Aborts if strlen(s) >= size, else stpcpy.
**Needs.**  1. size==-1 (unknown) must skip the check. 2. the copy fits size. 3. no overflow of the length sum.
**Checked by.**  1. NOTHING (line 1079 aborts on -1). 2. the length test. 3. NOTHING (tiny sizes only reachable with huge strings).
**Tried.**  1. -1 test read from the source (line 1079; no program passes -1 here). out/s1.c g2 (sz=16): output equal to the hosts (Opus verification). Opus verification: the judge's line counts for lib/ come from an arm-none-eabi-gcc --coverage build, which never calls the __tcc_* helpers, so 'missed' here means the outputs agreed; objdump of the tcc build shows the calls.
**Open.**  nothing.

## `__tcc_stpncpy_chk`

- hash: 7341ff2c91
- status: draft
- report: chk-size-minus-one-aborts.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Aborts if n > size, else stpncpy.
**Needs.**  1. size==-1 (unknown) must skip the check. 2. the copy fits size. 3. no overflow of the length sum.
**Checked by.**  1. NOTHING (line 1089 aborts on -1). 2. the length test. 3. NOTHING (tiny sizes only reachable with huge strings).
**Tried.**  1. -1 test read from the source (line 1089; no program passes -1 here). out/s1.c g3 (short and truncated source, sz=16): output equal to the hosts (Opus verification). Opus verification: the judge's line counts for lib/ come from an arm-none-eabi-gcc --coverage build, which never calls the __tcc_* helpers, so 'missed' here means the outputs agreed; objdump of the tcc build shows the calls.
**Open.**  nothing.

## `__tcc_strncpy_chk`

- hash: fe7688bb85
- status: draft
- report: chk-size-minus-one-aborts.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Aborts if n > size, else strncpy.
**Needs.**  1. size==-1 (unknown) must skip the check. 2. the copy fits size. 3. no overflow of the length sum.
**Checked by.**  1. NOTHING (line 1099 aborts on -1). 2. the length test. 3. NOTHING (tiny sizes only reachable with huge strings).
**Tried.**  1. -1 test read from the source (line 1099; no program passes -1 here). out/s1.c g4 (padding and truncation, sz=16): output equal to the hosts (Opus verification). Opus verification: the judge's line counts for lib/ come from an arm-none-eabi-gcc --coverage build, which never calls the __tcc_* helpers, so 'missed' here means the outputs agreed; objdump of the tcc build shows the calls.
**Open.**  nothing.

## `__tcc_strcat_chk`

- hash: 00fe539f3b
- status: draft
- report: chk-size-minus-one-aborts.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Aborts if strlen(d)+strlen(s) >= size, else strcat.
**Needs.**  1. size==-1 (unknown) must skip the check. 2. the copy fits size. 3. no overflow of the length sum.
**Checked by.**  1. NOTHING (line 1109 aborts on -1). 2. the length test. 3. NOTHING (tiny sizes only reachable with huge strings).
**Tried.**  1. -1 test read from the source (line 1109; no program passes -1 here). out/s1.c g5 (sz=16): output equal to the hosts (Opus verification). Opus verification: the judge's line counts for lib/ come from an arm-none-eabi-gcc --coverage build, which never calls the __tcc_* helpers, so 'missed' here means the outputs agreed; objdump of the tcc build shows the calls.
**Open.**  nothing.

## `__tcc_strncat_chk`

- hash: ccdf3c5cce
- status: draft
- report: chk-size-minus-one-aborts.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Aborts if the result would not fit size, else strncat.
**Needs.**  1. size==-1 (unknown) must skip the check. 2. the copy fits size. 3. no overflow of the length sum.
**Checked by.**  1. NOTHING (line 1123 aborts on -1). 2. the length test. 3. NOTHING (tiny sizes only reachable with huge strings).
**Tried.**  1. a1.c f2 with sz=16 agrees; its -1 test (line 1123) is the same as in strcpy_chk, read from the source (a1.c aborts in f1 first). 3. not tried.
**Open.**  nothing.

## `bswap16_impl`

- hash: e25b9c0ee6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Swaps the two bytes of x.
**Needs.**  none beyond the types.
**Checked by.**  n/a
**Tried.**  Opus verification: out/s1.c g6 uses __builtin_bswap16, but tcc expands it inline at -O0 and up (no call). Rework 2026-12-10: rw_bswap16.c calls the runtime wrapper by name (under tcc an asm label to `__builtin_bswap16`, in the gcc line-count build `__tcc_builtin_bswap16`; the hosts use their builtin) on 0000, 00ff, ff00, 1234, 8001, ffff, 7f80, a55a: same, 2 of 2 lines ran. rw_bswap16_hit.c, the same with the inputs in a `static const unsigned short` array: hit at -O1/-O2/-Os, the elements above 0x7fff print sign-extended in the caller's loop (LDRSH), not in this function: known bug flat-deref-indexed-scaled-load-drops-unsigned.md.
**Open.**  nothing.

## `bswap32_impl`

- hash: 6481c341c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reverses the four bytes of a 32-bit value.

**Needs.**  none beyond the types

**Checked by.**  1. types (every byte mask is shifted to its mirrored position).

**Tried.**  trivial; ran via __bswapsi2 in bs64b.c.

**Open.**  nothing

## `bswap64_impl`

- hash: 4d989ea8fe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reverses the eight bytes of a 64-bit value.

**Needs.**  none beyond the types

**Checked by.**  1. types (ULL masks, all 8 bytes mirrored).

**Tried.**  trivial; ran via __bswapdi3 in bs64b.c.

**Open.**  nothing

## `__bswapdi3`

- hash: 6fdce0d633
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runtime entry for a 64-bit byte swap; returns bswap64_impl(x).

**Needs.**  none beyond the types. Compile-time folds of calls to it must agree (value_tracking.c: vt_try_fold_bswap).

**Checked by.**  1. types. The fold's agreement: value_tracking.c:477 (vt_try_fold_bswap) computes the 64-bit swap right but tags the immediate IROP_BTYPE_INT32; the backend materializes it from the 64-bit destination, so the target code is right (0x04030201 / 0x08070605 loaded at -O1/-O2).

**Tried.**  bs64b.c: constant call: judge verdict `irexec` (the IR interpreter, which honours the INT32 tag, sees f return 0x4030201 after value_tracking), but on QEMU f returns 0x0807060504030201 at -O0, -O1, -O2, -Os (verifier, tcc_run). Verifier: the folded constant fed to + k, >> 32, ==, * and > also gives the right result at every level. So not a miscompile; bswap64-fold-int32.md rejected.

**Open.**  The INT32 tag on a 64-bit folded immediate (value_tracking.c:477) is an IR inconsistency the IR interpreter trips on; no target-visible effect found.

## `__bswapsi2`

- hash: c7529d95c3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runtime entry for a 32-bit byte swap; returns bswap32_impl(x).

**Needs.**  none beyond the types.

**Checked by.**  1. types.

**Tried.**  bs64b.c: constant bswapsi2 fold (0x80000001) matched -O0.

**Open.**  nothing

## `__tcc_strcmp`

- hash: 7ac3c8f420
- status: draft
- report: x86-64-tcc-strcmp-word-loop-reads-past-nul-across-page.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the difference of the first differing bytes (as unsigned char) of two NUL-terminated strings, 0 if equal; word-at-a-time when both pointers share alignment mod 4. Compiled only when `!__arm__` (lib/builtin.c:693); the ARM target uses lib/arm_string.S instead.

**Needs.**
1. Bytes are compared as unsigned char and the result is p1[i]-p2[i] at the first difference or NUL.
2. Nothing is read past the NUL in a way that can fault: a word load must lie in one aligned unit that holds the NUL.
3. Word loads are aligned for unsigned long (4 bytes on ARM, 8 on x86_64).
4. __TCC_HAS_NULL_BYTE masks match sizeof(unsigned long).
5. After a word-loop break the byte loop restarts at the word that differed or held the NUL (w1[1] case: w1++ done).
6. The shared-alignment test guarantees p2 is word aligned once p1 is.

**Checked by.**
1. 702, 713, 749, 755 (unsigned char pointers)
2. NOTHING -> x86-64-tcc-strcmp-word-loop-reads-past-nul-across-page.md (new): alignment is only mod 4; with 8-byte unsigned long a load at addr = 4 mod 8 spans 8 bytes and crosses a page that holds the NUL in its last 4 bytes (segfault, run on x86_64)
3. NOTHING (710 aligns to 4 only; same report)
4. 21-24 (constants derived from unsigned long)
5. 729-738, 743-744
6. 707, 710

**Tried.**
- NOTHING 2/3: a1.c (all alignments 0..3 x 0..3, lengths 0..19, difference at every position, bytes 1/0x80/0xff) and a2.c judged "missed": the judge targets ARM and the function is `#if !defined(__arm__)`, so no line of it ran; the judge did not switch to x86_64-tcc for it. Nothing was executed.

- Verifier (claude-opus-5-5): `repro_x86_64_strcmp.c` (pack root, not out/: the judge is ARM-only for lib/builtin.c) run with `review_pipeline.tcc_run_x86` at -O0 and -O1: SIGSEGV in the word load at line 726 (gdb), gcc host 0. The same function copied out and compiled by gcc also faults. out/a1.c and out/a2.c run the same way on x86_64-tcc -O0/-O1 agree with gcc (`14720 0`; `1 1 0 1 1 1 0 1`), so conditions 1, 4, 5, 6 held on those inputs (the x86_64 line counts were not read).

**Open.**  Confirmed by the verifier (report above): on an LP64 host (x86_64-tcc) the loop aligns to 4 but loads 8-byte words, so a string whose NUL sits in the last 4 bytes before an unmapped page, at address = 4 mod 8, faults (and the load is misaligned UB). The judge could not run it; the verifier did by hand. ARM equivalent lib/arm_string.S not reviewed.

## `BUILTIN`

- hash: 138b078faa
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Defines `__builtin_{ffs,clz,ctz,clrsb}{,l,ll}` (deciding) in `lib/builtin.c` using De Bruijn bit-isolate (`FFSI`/`FFSL`/`CTZI`/`CTZL`), bit-smear (`CLZI`/`CLZL`) lookup tables, and `long`-to-`int` aliases on ILP32.

**Needs.**
1. `FFSI(x)`/`FFSL(x)` isolate lowest set bit `x & -x`, index `table_1_{32,64}` via De Bruijn constants, and add `(x != 0)` so `0 -> 0` and `1..N` for bits `0..N-1` (including `INT_MIN`/`LLONG_MIN`).
2. `CTZI(x)`/`CTZL(x)` and `CLZI(x)`/`CLZL(x)` return exact 0-based trailing/leading zero counts for all nonzero 32/64-bit inputs (zero input is UB per contract).
3. `BUILTIN(clrsb)` and `BUILTIN(clrsbll)` invert negative inputs (`x = ~x`), shift left by 1 (`x <<= 1`), and pass to `CLZI`/`CLZL` so `0` and `-1` return `31`/`63` (`table_2_{32,64}[0]`), `0x40000000` / `1LL << 62` and `INT_MIN` / `LLONG_MIN` smear to all-ones (`0`), and all intermediate bit positions match GCC/Clang.
4. `ffsl`/`clzl`/`ctzl`/`clrsbl` aliases match `sizeof(long)` (`__SIZEOF_LONG__ == 4` on ARMv8-M aliases to 32-bit variants).
5. `CLZI`/`CLZL` right-shift smearing on `signed int`/`signed long long` in `clrsb`/`clrsbll` does not miscompile when `x <<= 1` sets the sign bit (e.g., `0x40000000` -> `0x80000000`).

**Checked by.**
1. `lib/builtin.c:52-53,84-96` (`x & -x`, unsigned multiply + shift, `+ (x != 0)`; verified for all 32/64 bit positions + `0` + `INT_MIN`/`LLONG_MIN`).
2. `lib/builtin.c:39-70,100-129` (`table_1_{32,64}`, `table_2_{32,64}`, bit-smear in `CLZI`/`CLZL`; Python-verified across all 32/64 bit positions).
3. `lib/builtin.c:134-152` (`if (x < 0) x = ~x; x <<= 1; CLZI/CLZL(x)`).
4. `lib/builtin.c:92-96,108-112,125-129,148-152` (`#if __SIZEOF_LONG__ == 4`).
5. `lib/builtin.c:56-70,138-139,145-146` (arithmetic right shift on `0x80000000` smears to `-1`, matching unsigned all-ones before unsigned multiply in `table_2_{32,64}`). NOTHING prevents signed shift UB in strict C for `x <<= 1` when `x >= (1 << 30)` (`libtcc1.a` is compiled without `-fsanitize=undefined`).

**Tried.**  `t03_builtin_bits.c`, `t07_builtin_clrsb_edge.c`, `t10_bounds_ubsan.c`, `t11_alloca_ubsan_ssp.c`, `t12_direct_builtin_syms.c`, `t14_ssp_omit_fp.c`, `t15_omit_fp_alloca.c`, `t16_builtin_side_effect.c`, `t17_nobuiltin.c`, `t19_builtin_clrsb_exhaustive.c` — all `same` (including direct `__asm__` calls to `__builtin_{ffs,clz,ctz}{,l,ll}` symbols in `armv8m-libtcc1.a`, all `clrsb`/`clrsbl`/`clrsbll` edge values, and constant vs runtime evaluation).

**Open.**  No line counts reported for `lib/builtin.c` by `judge`.

## `__tcc_strcpy`

- hash: 553991a2f7
- status: draft
- report: x86-64-tcc-strcmp-word-loop-reads-past-nul-across-page.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Copies the NUL-terminated string `s` into `d` (using a 2x-unrolled `unsigned long` word loop when `(d & 3) == (s & 3)`) and returns `d`.

**Needs.**
1. `d` and `s` point to valid, non-overlapping buffers and `s` is NUL-terminated.
2. When entering the `unsigned long` word loop (`ws[0]`, `ws[1]`, `wd[0]`, `wd[1]`), both `s` and `d` are aligned to `sizeof(unsigned long)` so word loads neither commit alignment UB nor cross a page boundary past NUL.
3. `unsigned long` has the width of a pointer (`(unsigned long)d`, `(unsigned long)s`).
4. `__TCC_HAS_NULL_BYTE(w)` returns non-zero iff `w` contains at least one zero byte, using constants sized to `sizeof(unsigned long)`.
5. Lookahead read `w1 = ws[1]` only executes after `!__TCC_HAS_NULL_BYTE(w0)`, so at least one byte at or after `ws[1]` belongs to `s`.

**Checked by.**
1. Caller (`strcpy` contract).
2. NOTHING on LP64: `lib/builtin.c:981,984` mask only `& 3` (4-byte alignment) while loading 8-byte `unsigned long` words at lines 1002-1013 (already filed as `x86-64-tcc-strcmp-word-loop-reads-past-nul-across-page.md`).
3. ABI (`lib/builtin.c:981,984`, valid for ILP32/LP64; not LLP64).
4. `lib/builtin.c:22-24` (`__TCC_WORD_ONES`, `__TCC_WORD_HIGHS`).
5. `lib/builtin.c:1002-1005` (`if (__TCC_HAS_NULL_BYTE(w0)) break;`).

**Tried.**  `out/p01_strcpy.c`, `out/p08_strcpy_edges.c` (verdict `same` under `DIR/judge`, which runs `armv8m-tcc` where `lib/builtin.c:__tcc_strcpy` is `#if !defined(__arm__)` and `lib/arm_string.S` provides `__tcc_strcpy`).

**Open.**  `DIR/judge` evaluates this mixed-file group on `armv8m-tcc`, where `lib/builtin.c:__tcc_strcpy` is compiled out (`#if !defined(__arm__)`); `x86-64-tcc-strcmp-word-loop-reads-past-nul-across-page.md` already records the LP64 `& 3` page-boundary crash in `__tcc_strcpy`.
