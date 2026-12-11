# lib/arm_copystub.S

## `__tcc_wcopy_16`

- hash: a77ca6f4a4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 16 words from [r1] to [r0] forwards: 5 LDM/STM pairs of three words (r2,r3,ip), then one word (ldr/str r2), then `bx lr`; entered by fall-through from wcopy_19.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 5 pairs before the tail of its chain (N = 3*5+1), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 5 identical ldmia/stmia pairs from this label to the tail (5*3+1=16); 3k+1 chain ends in one word (ldr/str r2).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_13`

- hash: 8938f16117
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 13 words from [r1] to [r0] forwards: 4 LDM/STM pairs of three words (r2,r3,ip), then one word (ldr/str r2), then `bx lr`; entered by fall-through from wcopy_16.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 4 pairs before the tail of its chain (N = 3*4+1), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 4 identical ldmia/stmia pairs from this label to the tail (4*3+1=13); 3k+1 chain ends in one word (ldr/str r2).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_10`

- hash: c82ee49a92
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 10 words from [r1] to [r0] forwards: 3 LDM/STM pairs of three words (r2,r3,ip), then one word (ldr/str r2), then `bx lr`; entered by fall-through from wcopy_13.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 3 pairs before the tail of its chain (N = 3*3+1), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 3 identical ldmia/stmia pairs from this label to the tail (3*3+1=10); 3k+1 chain ends in one word (ldr/str r2).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_7`

- hash: 74aee2371f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 7 words from [r1] to [r0] forwards: 2 LDM/STM pairs of three words (r2,r3,ip), then one word (ldr/str r2), then `bx lr`; entered by fall-through from wcopy_10.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 2 pairs before the tail of its chain (N = 3*2+1), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 2 identical ldmia/stmia pairs from this label to the tail (2*3+1=7); 3k+1 chain ends in one word (ldr/str r2).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_4`

- hash: 8ce35b792c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 4 words from [r1] to [r0] forwards: 1 LDM/STM pairs of three words (r2,r3,ip), then one word (ldr/str r2), then `bx lr`; entered by fall-through from wcopy_7.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 1 pairs before the tail of its chain (N = 3*1+1), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 1 identical ldmia/stmia pairs from this label to the tail (1*3+1=4); 3k+1 chain ends in one word (ldr/str r2).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_32`

- hash: 026610b4a0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 32 words from [r1] to [r0] forwards: 10 LDM/STM pairs of three words (r2,r3,ip), then two words (ldrd/strd r2,r3), then `bx lr`; chain head, entered only by call.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 10 pairs before the tail of its chain (N = 3*10+2), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 10 identical ldmia/stmia pairs from this label to the tail (10*3+2=32); 3k+2 chain ends in two words (ldrd/strd r2,r3).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_29`

- hash: da9aa4d9a6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 29 words from [r1] to [r0] forwards: 9 LDM/STM pairs of three words (r2,r3,ip), then two words (ldrd/strd r2,r3), then `bx lr`; entered by fall-through from wcopy_32.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 9 pairs before the tail of its chain (N = 3*9+2), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 9 identical ldmia/stmia pairs from this label to the tail (9*3+2=29); 3k+2 chain ends in two words (ldrd/strd r2,r3).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_26`

- hash: 2a9aacc034
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 26 words from [r1] to [r0] forwards: 8 LDM/STM pairs of three words (r2,r3,ip), then two words (ldrd/strd r2,r3), then `bx lr`; entered by fall-through from wcopy_29.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 8 pairs before the tail of its chain (N = 3*8+2), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 8 identical ldmia/stmia pairs from this label to the tail (8*3+2=26); 3k+2 chain ends in two words (ldrd/strd r2,r3).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_23`

- hash: 41be564c3d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 23 words from [r1] to [r0] forwards: 7 LDM/STM pairs of three words (r2,r3,ip), then two words (ldrd/strd r2,r3), then `bx lr`; entered by fall-through from wcopy_26.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 7 pairs before the tail of its chain (N = 3*7+2), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 7 identical ldmia/stmia pairs from this label to the tail (7*3+2=23); 3k+2 chain ends in two words (ldrd/strd r2,r3).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_20`

- hash: 51dc328979
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 20 words from [r1] to [r0] forwards: 6 LDM/STM pairs of three words (r2,r3,ip), then two words (ldrd/strd r2,r3), then `bx lr`; entered by fall-through from wcopy_23.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 6 pairs before the tail of its chain (N = 3*6+2), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 6 identical ldmia/stmia pairs from this label to the tail (6*3+2=20); 3k+2 chain ends in two words (ldrd/strd r2,r3).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_17`

- hash: 5869551ad2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 17 words from [r1] to [r0] forwards: 5 LDM/STM pairs of three words (r2,r3,ip), then two words (ldrd/strd r2,r3), then `bx lr`; entered by fall-through from wcopy_20.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 5 pairs before the tail of its chain (N = 3*5+2), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 5 identical ldmia/stmia pairs from this label to the tail (5*3+2=17); 3k+2 chain ends in two words (ldrd/strd r2,r3).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_14`

- hash: 01e68323ee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 14 words from [r1] to [r0] forwards: 4 LDM/STM pairs of three words (r2,r3,ip), then two words (ldrd/strd r2,r3), then `bx lr`; entered by fall-through from wcopy_17.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 4 pairs before the tail of its chain (N = 3*4+2), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 4 identical ldmia/stmia pairs from this label to the tail (4*3+2=14); 3k+2 chain ends in two words (ldrd/strd r2,r3).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_11`

- hash: 65f03018e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 11 words from [r1] to [r0] forwards: 3 LDM/STM pairs of three words (r2,r3,ip), then two words (ldrd/strd r2,r3), then `bx lr`; entered by fall-through from wcopy_14.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 3 pairs before the tail of its chain (N = 3*3+2), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 3 identical ldmia/stmia pairs from this label to the tail (3*3+2=11); 3k+2 chain ends in two words (ldrd/strd r2,r3).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_8`

- hash: e1e6a55de5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 8 words from [r1] to [r0] forwards: 2 LDM/STM pairs of three words (r2,r3,ip), then two words (ldrd/strd r2,r3), then `bx lr`; entered by fall-through from wcopy_11.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 2 pairs before the tail of its chain (N = 3*2+2), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 2 identical ldmia/stmia pairs from this label to the tail (2*3+2=8); 3k+2 chain ends in two words (ldrd/strd r2,r3).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_5`

- hash: 6b55126b02
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies 5 words from [r1] to [r0] forwards: 1 LDM/STM pairs of three words (r2,r3,ip), then two words (ldrd/strd r2,r3), then `bx lr`; entered by fall-through from wcopy_8.

**Needs.**
1. r0 and r1 word aligned (LDM/STM/LDRD require it).
2. Source and destination the same object or disjoint (forward copy, no overlap handling).
3. The caller treats r0-r3, ip, lr as clobbered and nothing else (stack, r9, flags).
4. The entry sits exactly 1 pairs before the tail of its chain (N = 3*1+2), so the word count equals N.

**Checked by.**
1. arm-thumb-call.c: thumb_emit_word_copy_r0_r1 / its callers (copy sites are word-aligned by contract); not checked in the stub.
2. NOTHING in the stub; arm-thumb-call.c callers copy struct assignment / by-value args / initialiser images (comment at top of lib/arm_copystub.S).
3. arm-thumb-call.c: thumb_copy_stub_call emits BL via gcall_or_jump_mop (lr clobbered); the stub touches only r0-r3, ip.
4. Read by hand: chain of 1 identical ldmia/stmia pairs from this label to the tail (1*3+2=5); 3k+2 chain ends in two words (ldrd/strd r2,r3).

**Tried.**  Counted the pairs by hand for every entry. DIR/judge reports "missed" for wc.c, wc2.c, wc3.c (struct assignment, by-value args, memcpy, and the tree's own tests/ir_tests/549_copy_stub_calls.c): tcc does emit `bl __tcc_wcopy_N` for them, but the judge counts lib/ lines on a build of the program by arm-none-eabi-gcc (review_rtcov.py), which never calls the stubs. out/wc4.c (verifier, stated output) calls every stub by name on a guarded buffer: `same`, every line of every entry ran, no word outside the copy touched.

**Open.**  Need 2 (overlap, e.g. memmove-style struct copy within one array with dest > src) is left to the caller; not run. Runtime execution: out/wc4.c.

## `__tcc_wcopy_30`

- hash: 76eae6fa53
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+0 chain with 10 LDM/STM pairs to go: copies 30 words from [r1] to [r0] (10 three-word pairs, falls through to the next entry, returns right after the last pair) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 10 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 10 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing

## `__tcc_wcopy_27`

- hash: 67a9a86868
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+0 chain with 9 LDM/STM pairs to go: copies 27 words from [r1] to [r0] (9 three-word pairs, falls through to the next entry, returns right after the last pair) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 9 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 9 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing

## `__tcc_wcopy_24`

- hash: 39504f029d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+0 chain with 8 LDM/STM pairs to go: copies 24 words from [r1] to [r0] (8 three-word pairs, falls through to the next entry, returns right after the last pair) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 8 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 8 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing

## `__tcc_wcopy_21`

- hash: 2075ae5a65
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+0 chain with 7 LDM/STM pairs to go: copies 21 words from [r1] to [r0] (7 three-word pairs, falls through to the next entry, returns right after the last pair) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 7 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 7 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing

## `__tcc_wcopy_18`

- hash: 1478538157
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+0 chain with 6 LDM/STM pairs to go: copies 18 words from [r1] to [r0] (6 three-word pairs, falls through to the next entry, returns right after the last pair) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 6 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 6 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing

## `__tcc_wcopy_15`

- hash: 2da2608a72
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+0 chain with 5 LDM/STM pairs to go: copies 15 words from [r1] to [r0] (5 three-word pairs, falls through to the next entry, returns right after the last pair) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 5 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 5 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing

## `__tcc_wcopy_12`

- hash: 5b9cf1741a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+0 chain with 4 LDM/STM pairs to go: copies 12 words from [r1] to [r0] (4 three-word pairs, falls through to the next entry, returns right after the last pair) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 4 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 4 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing

## `__tcc_wcopy_9`

- hash: 7bd55cb973
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+0 chain with 3 LDM/STM pairs to go: copies 9 words from [r1] to [r0] (3 three-word pairs, falls through to the next entry, returns right after the last pair) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 3 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 3 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing

## `__tcc_wcopy_6`

- hash: 98a52072d6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+0 chain with 2 LDM/STM pairs to go: copies 6 words from [r1] to [r0] (2 three-word pairs, falls through to the next entry, returns right after the last pair) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 2 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 2 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing

## `__tcc_wcopy_3`

- hash: 4bede09a41
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+0 chain with 1 LDM/STM pairs to go: copies 3 words from [r1] to [r0] (1 three-word pairs, falls through to the next entry, returns right after the last pair) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 1 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 1 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing

## `__tcc_wcopy_31`

- hash: 94cf205837
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+1 chain with 10 LDM/STM pairs to go: copies 31 words from [r1] to [r0] (10 three-word pairs, falls through to the next entry, then copies one word with ldr/str) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 10 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 10 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing

## `__tcc_wcopy_28`

- hash: 3fdf47f63b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+1 chain with 9 LDM/STM pairs to go: copies 28 words from [r1] to [r0] (9 three-word pairs, falls through to the next entry, then copies one word with ldr/str) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 9 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 9 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing

## `__tcc_wcopy_25`

- hash: 0d9ed8c381
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+1 chain with 8 LDM/STM pairs to go: copies 25 words from [r1] to [r0] (8 three-word pairs, falls through to the next entry, then copies one word with ldr/str) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 8 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 8 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing

## `__tcc_wcopy_22`

- hash: 7c8112f564
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+1 chain with 7 LDM/STM pairs to go: copies 22 words from [r1] to [r0] (7 three-word pairs, falls through to the next entry, then copies one word with ldr/str) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 7 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 7 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing

## `__tcc_wcopy_19`

- hash: b9af81e12c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry of the N=3k+1 chain with 6 LDM/STM pairs to go: copies 19 words from [r1] to [r0] (6 three-word pairs, falls through to the next entry, then copies one word with ldr/str) and returns by bx lr.

**Needs.**  Trivial (straight-line fall-through label).
1. Entry label sits exactly 6 pairs before the chain's remainder/return.
2. r0, r1 word aligned; ranges identical or disjoint (forward copy, group loaded before stored).

**Checked by.**  1: the chain layout in lib/arm_copystub.S (counted: each label is followed by one pair, then the next label; 6 pairs to the tail). 2: caller contract (arm-thumb-call.c thumb_copy_stub_call), not read here beyond the header comment.

**Tried.**  out/w1.c (Opus verification): one noinline struct assignment per size 3..31 words; tcc emits a call to each __tcc_wcopy_N (relocations at -O0 and -O1) and the linked QEMU image holds the chain; output equals gcc -O2 at -O0/-O1/-O2/-Os. The judge says "missed" only because lib/*.S has no gcov line counts.

**Open.**  nothing
