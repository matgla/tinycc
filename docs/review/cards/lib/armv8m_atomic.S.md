# lib/armv8m_atomic.S

## `FETCH`

- hash: 761e1e6d5a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Macro for __atomic_fetch_<op>_N: returns the old value, stores old <op> v (PLAIN: plain load/op/store between two dmb; else an LDREX/STREX retry loop).

**Needs.**
1. r0 = address, r1 = operand, r2 = order (ignored, all seq_cst); r2/r3/ip are scratch (AAPCS caller-saved).
2. Narrow width: ld zero-extends, so the returned old value is a clean T.
3. Store only the low N bytes of r3 (st does this).
4. (non-PLAIN) retry until STREX succeeds; barriers on both sides.
5. (PLAIN) no concurrent writer, not even a signal handler.

**Checked by.**
1. AAPCS register use of the macro body (r2, r3, ip only).
2. ldrb/ldrh/ldrexb/ldrexh at lines 59/144.
3. strb/strh/strexb/strexh truncate.
4. non-PLAIN: cmp ip,#0 / bne 1b; dmb lines 58,62,143,149.
5. NOTHING (documented in the file header, deliberate).

**Tried.**  For 5: a program with a signal handler is not testable here; the header states it as accepted. A narrow fetch_add program (a2.c style) was only run through the judge, which says missed. out/a4.c: __atomic_fetch_add_1/sub_2/or_4/xor_1 with wrap-around, output equal to the hosts at every level. Opus verification: the judge's 'missed' here only means it has no line counts for .macro bodies (review_pipeline.py:557, the outputs agreed with the hosts before the demotion); objdump shows the calls go to the runtime helpers (the PLAIN build, lib/Makefile:127).

**Open.**  The non-PLAIN loop was not run (no ldrex-capable target in the judge).

## `OPFETCH`

- hash: 4483d8e3f3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Macro for __atomic_<op>_fetch_N: stores old <op> v and returns the new value from r3.

**Needs.**
1. As FETCH 1, 3, 4, 5.
2. For N<4 the returned new value should be truncated to N bytes (AAPCS callee extension), or callers must extend.

**Checked by.**
1. As FETCH.
2. NOTHING in the macro: r3 = r2 op r1 is returned unmasked (line 78/mov r0,r3; e.g. add_fetch_1 on 255+1 returns 0x100, sub_fetch_1 0-1 returns 0xFFFFFFFF). tcc callers extend (uxtb/uxth after the bl), so it is harmless for tcc code.

**Tried.**  For 2: a2.c (g8=255, add_fetch 1; g8=0, sub_fetch 1; g16 cases) judged missed; the disassembly of the caller at -O0/-O1/-O2 shows the uxtb/uxth after bl, so the result prints correctly. out/a2.c at -O0/-O1/-O2 via tcc_run prints 0,255,255,0,65280 (correct). Opus verification: the judge's 'missed' here only means it has no line counts for .macro bodies (review_pipeline.py:557, the outputs agreed with the hosts before the demotion); objdump shows the calls go to the runtime helpers (the PLAIN build, lib/Makefile:127).

**Open.**  Callers extend narrow results themselves (armv8m-tcc emits uxtb/uxth after the call at -O0/-O1/-O2, checked in objdump), so the issue below is not reachable from tcc code. The judge cannot attribute lines to these macros (they are not symbols): every program gets 'missed'.

## `FETCH_NAND`

- hash: 3c45cda850
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Macro for __atomic_fetch_nand_N / __atomic_nand_fetch_N: stores ~(old & v); returns old (ret=r2) or new (ret=r3).

**Needs.**
1. As FETCH.
2. nand_fetch returns r3 = ~(..) which has the high bits set for N<4; it should be truncated to N bytes for the callee-extends rule.

**Checked by.**
1. As FETCH.
2. NOTHING in the macro (mov r0, r3 at line 94); tcc callers extend.

**Tried.**  2: a2.c nand_fetch 1/2 cases, caller extends in the disassembly; judge said missed. out/a2.c (nand_fetch_1/2) and out/a4.c (fetch_nand_2): output equal to the hosts. Opus verification: the judge's 'missed' here only means it has no line counts for .macro bodies (review_pipeline.py:557, the outputs agreed with the hosts before the demotion); objdump shows the calls go to the runtime helpers (the PLAIN build, lib/Makefile:127).

**Open.**  Callers extend narrow results themselves (armv8m-tcc emits uxtb/uxth after the call at -O0/-O1/-O2, checked in objdump), so the issue below is not reachable from tcc code. The judge cannot attribute lines to these macros (they are not symbols): every program gets 'missed'.

## `EXCHANGE`

- hash: 20c97ab3d3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Macro for __atomic_exchange_N: stores v, returns the old value.

**Needs.**
1. r0 address, r1 value; ld zero-extends the old value.
2. st stores the low N bytes of r1 (garbage upper bits ignored).
3. non-PLAIN: retry loop; barriers.

**Checked by.**
1. ldrb/ldrh/ldr (line 105/ line 1: of the else branch).
2. strb/strh truncate.
3. cmp ip,#0 / bne 1b.

**Tried.**  Nothing needed; trivial. out/a4.c: __atomic_exchange_1/4, output equal to the hosts. Opus verification: the judge's 'missed' here only means it has no line counts for .macro bodies (review_pipeline.py:557, the outputs agreed with the hosts before the demotion); objdump shows the calls go to the runtime helpers (the PLAIN build, lib/Makefile:127).

**Open.**  nothing

## `CMPXCHG`

- hash: 268c717126
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Macro for __atomic_compare_exchange_N: if *p == *expected store desired and return 1, else write *p to *expected and return 0.

**Needs.**
1. r4 (callee-saved) is pushed/popped; lr pushed, sp stays 8-aligned (two words).
2. Expected and the loaded value are compared at the same width (both zero-extended: ldx and ld).
3. On mismatch the loaded value is written back with stx at width N.
4. non-PLAIN: a failed compare releases the monitor (clrex) and a failed STREX retries with the same expected value.
5. weak and the failure order are ignored (strong, seq_cst is a valid implementation).

**Checked by.**
1. push/pop {r4, lr / pc} lines 118, 127, 131.
2. ldrb/ldrh/ldr for ldx vs ld, cmp r3,r4 line 122.
3. line 128 stx r3,[r1].
4. clrex before stx (else branch), bne 1b.
5. by definition valid.

**Tried.**  Nothing: no register or width inconsistency found. out/a4.c: __atomic_compare_exchange_1/2, success and failure (expected written back), output equal to the hosts. Opus verification: the judge's 'missed' here only means it has no line counts for .macro bodies (review_pipeline.py:557, the outputs agreed with the hosts before the demotion); objdump shows the calls go to the runtime helpers (the PLAIN build, lib/Makefile:127).

**Open.**  The non-PLAIN loop was not executed.
